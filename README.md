# Radar Filter Firmware — Tuya ZY-M100-24G (`TS0601` / `_TZE204_ijxvkhd0`)

Self-contained project brief and working plan for this repository.

**Goal:** replace the firmware of the main MCU (GigaDevice GD32E230F8) inside a Tuya 24 GHz mmWave presence
sensor so it stops flooding the Zigbee network with ~1 report/s, while the device stays 100 % compatible with
the **stock Zigbee2MQTT converter** (no external converter, no Home Assistant changes).

Status (2026-11-29): **custom firmware running on the device**, paired in Z2M. Stock flash backed up in
`backup/` (`make restore` reverts). U1–U6, U9 answered from the stock dump (PID `ijxvkhd0` v1.1.24,
radar USART0 256000, Tuya USART1 115200, light ADC PA5, stock state/distance/lux/sensitivity logic).
369 host checks pass, 7.5 KB flash / 1.3 KB RAM. Stock LED / button / pairing behaviour added in `ui.c`
(built, host-tested, **not flashed yet**).

---

## 1. Problem (measured)

Device in Home Assistant: "bathroom presence sensor", IEEE `0x<redacted>`, Zigbee router,
Zigbee2MQTT (Z2M) with `ember` adapter.

Z2M logs 2026-11-08 16:19 → 2026-11-09 17:04 (~25 h):

| Metric | Value |
|---|---|
| MQTT publishes from this device | **70,350** (~1/s, 24/7) |
| Identical repeats (2 payloads) | ~60,000 |
| Share of all Zigbee traffic in the house | ~90 % |
| Typical repeated payload | `{"presence":false,"distance":0,"illuminance":1-2,"state":"none", ...settings}` |

Impact: wasted airtime; the device is the parent router of 3 battery devices (2 leak sensors + 1 button);
~10 MB of Z2M logs per 12 h.

Why Z2M options don't help: `debounce`/`throttle` act after the frame already crossed the radio.
`debounce: 30` broke presence entirely (1/s stream keeps resetting the timer).

---

## 2. Hardware (verified)

Main board `ZY-M100-V1.4-24G`, USB-C powered, three MCUs in a chain:

```
╔══════════════╗           ╔════════════╗               ╔═══════════════╗
║ X-RA2413MT   ║──10 Hz──▶ ║ GD32E230F8 ║──on change──▶ ║ ZT3L          ║
║ radar module ║ Tap B     ║ Tuya MCU   ║ Tap A         ║ Zigbee module ║
║ stock fw     ║           ║ NEW fw     ║               ║ stock fw      ║
╚══════════════╝           ╚════════════╝               ╚═══════════════╝
```

| Part | Marking | Role | Touched? |
|---|---|---|---|
| Radar module | `X-RA2413MT` (XinMiaoLink): radar SoC `S3KM111L` + MCU `GD32E230K8`, fw `XMCS01` | Presence detection, outputs 10 frames/s | No |
| Main MCU **U3** | `GD32E230F8P6TR`, TSSOP20, Cortex-M23, 64 KB flash | Tuya MCU logic: radar data → Tuya DPs | **Yes — new firmware** |
| Zigbee module | Tuya `ZT3L` (label `0000.00.00.ZT3L`, `YHLD-13300986`) | Zigbee stack, router, Tuya identity | No |

**Why path B (replace GD32, not ZT3L):** stock Zigbee stack/routing/identity stay untouched → Z2M matches the
device exactly as today; plain bare-metal MCU code, no Zigbee SDK; ZT3L chip is uncertain (Tuya docs say
Telink TLSR8258 in 2021, a different "Z2" Cortex-M33 chip in 2024).

### 2.1 SWD header P1 — confirmed by continuity test

P1 = 4 through-holes in a vertical column left of U3; square pad at the bottom is marked `3.3V`.
U3 pin 1 = dot at bottom-left of the chip (text readable).

| P1 hole (bottom → top) | U3 leg | Signal |
|---|---|---|
| H1 (square) | pin 16 | 3.3 V (VDD) |
| H2 | pin 15 | GND |
| H3 | pin 19 (PA13) | SWDIO |
| H4 (top) | pin 20 (PA14) | SWCLK |

### 2.2 Other pads

| Location | Pins | Use |
|---|---|---|
| Radar module edge J1 | 1 `3V3` · 2 `GND` · 3 `O_T1` (GPIO by default) · 4 `RX` (UART RX) · 5 `O_T2` (**UART TX** by default) | Tap B |
| Radar module back J2 | GND, DIO, CLK, 3V3 — SWD of radar's own GD32 | Never touch |
| ZT3L | pin 15 RXD · 16 TXD · 17 SWS · 1 RST (Tuya datasheet) | Tap A |
| U3 pin 1 / pin 4 | BOOT0 / NRST | Only if needed |

---

## 3. Interface contracts the new firmware must implement

### 3.1 Radar → GD32 (X-RA2413MT protocol) — source: `docs/X-RA2413MT_Rev2.0_datasheet_CN.pdf`

- UART **256000 baud, 8N1**, little-endian, 3.3 V. Radar reports every **100 ms**.
- Range 4.5 m, gates of 0.75 m, max gate 2–6; targets < 1.5 m reported as 1.5 m.
- Defaults: max gate 6, no-one duration 5 s (0–65535), motion sensitivity 20, static 25 (1–100).
- Startup: moving target < 200 ms, static after 3 s.

Data frame:
```
F4 F3 F2 F1 | len(2 LE) | type(1) AA | target data | 55 00 | F8 F7 F6 F5
type 0x02 = basic, 0x01 = engineering (adds per-gate energies)
basic target data: state(1) move_dist_cm(2) move_energy(1) static_dist_cm(2) static_energy(1)
state: 0x01 none, 0x02 moving, 0x03 static, 0x04 moving+static
```

Command frame: `FD FC FB FA | len(2 LE) | cmd(2 LE) value(N) | 04 03 02 01`.
ACK = cmd | 0x0100, first 2 bytes = status (0 ok).

| Cmd | Meaning |
|---|---|
| 0x00FF value 0x0001 | Enter config mode (required first; 3 s timeout, no data output meanwhile) |
| 0x00FE | Exit config mode |
| 0x0000 | Read firmware version |
| 0x0060 | Params: 0x0000 max move gate, 0x0001 max static gate, 0x0002 no-one duration (each 2-byte id + 4-byte value) |
| 0x0061 | Read params |
| 0x0062 / 0x0063 | Engineering mode on / off |
| 0x0064 | Gate sensitivity: 0x0000 gate (0xFFFF = all), 0x0001 motion, 0x0002 static |

Same family as HLK-LD2410, but state codes differ (LD2410 uses 0x00–0x03).

### 3.2 GD32 ↔ ZT3L (Tuya Zigbee MCU serial protocol)

Source: https://developer.tuya.com/en/docs/iot/tuya-zigbee-module-uart-communication-protocol?id=K9ear5khsqoty

- 8N1, 3.3 V. Module auto-detects baud: queries at **9600**, then 115200; fixed after first success.
  ZT3L module pins: TX = PB1, RX = PB7.
- Frame: `55 AA | ver 02 | seq(2 BE) | cmd(1) | len(2 BE) | data | checksum = sum of all bytes mod 256`.
  Max packet 62 bytes. Each side keeps its own seq; replies echo the request seq.
- DP unit: `dpid(1) type(1) len(2 BE) value` — types: 0x00 raw, 0x01 bool, 0x02 value (4 B BE int),
  0x03 string, 0x04 enum (1 B), 0x05 bitmap.

| Cmd | Direction | Must implement |
|---|---|---|
| 0x01 | module → MCU: product info query | Reply JSON `{"p":"<PID>","v":"x.y.z"}` — **PID must equal stock** (capture in phase 1) |
| 0x02 | module → MCU: network status (0 unpaired, 1 paired, 2 error, 3 pairing) | Reply len 0 |
| 0x03 | MCU → module: 0x00 reset, 0x01 leave + pair | Only if a pairing button exists |
| 0x04 | module → MCU: DP command (settings from HA) | Apply, reply with 0x05 echoing seq |
| 0x05 | MCU → module: passive DP report | Answer to 0x04 / 0x28 |
| 0x06 | MCU → module: proactive DP report | **All filtered reports go here** |
| 0x0B | module → MCU: MCU version query | Reply version |
| 0x0C–0x0E | MCU OTA | Optional (later) |
| 0x24 | MCU → module: time sync | Only if stock does |
| 0x28 | gateway reads DP status | Reply all DPs |

Wait 5 s after pairing before first proactive report (Tuya recommendation).
Mains heartbeat is handled by the module (~150 s), not the MCU.

### 3.3 Z2M datapoint contract (stock converter, `zigbee-herdsman-converters` `src/devices/tuya.ts`, model `ZY-M100-24G`)

| DP | Z2M name | Z2M conversion | Direction | Notes |
|---|---|---|---|---|
| 112 | `presence` | `trueFalse1` (1 = true) | report | Z2M checks `v === 1` on a number → must be **enum/value**, a bool DP never reads true |
| 105 | `state` | enum none=0, presence=1, move=2 | report | |
| 109 | `distance` | value ÷ 100 → m | report | cm |
| 104 | `illuminance` | raw | report | lx, from on-board light sensor (ADC) |
| 106 | `motion_sensitivity` | ÷ 10 from device only | set + report | HA writes 1–10 raw, device reports ×10 |
| 111 | `presence_sensitivity` | ÷ 10 from device only | set + report | HA writes 1–10 raw, device reports ×10 |
| 107 | `max_range` | ÷ 100 → m | set + report | HA range 1.5–5.5 m |
| 110 | `presence_timeout` | raw | set + report | s, 1–1500 |
| 102 / 103 | `illuminance_treshold_max/min` | raw | report | not exposed in HA |

DP **types** (bool / value / enum) and the exact value scaling sent by stock firmware must be confirmed in phase 1.

---

## 4. Firmware requirements

1. **Identity:** answer 0x01 with the stock PID and a version string; never change DP IDs or types.
2. **Radar input:** parse 10 Hz basic frames at 256000 baud, robust to partial/garbled frames.
3. **Settings (0x04 from HA):** translate to radar commands inside one config-mode session
   (enter 0x00FF → command → exit 0x00FE), then confirm with a 0x05 report:
   - `max_range` (m×100) → max move/static gate = round(range / 0.75), clamp 2–6 → cmd 0x0060
   - `presence_timeout` → no-one duration → cmd 0x0060 param 0x0002
   - `motion_sensitivity` / `presence_sensitivity` → gate sensitivities → cmd 0x0064 (gate 0xFFFF);
     mapping HA 1–10 → radar 1–100 to be derived from phase 1 capture
   - Persist settings in GD32 flash; re-apply to radar at boot.
4. **Illuminance:** PA5 / ADC_IN5, stock formula `lx = (4095 − raw) × 660 / 1024`, EMA ¼, max 2000 (inverted: light → lower ADC).
5. **Report filter (proactive 0x06):**

| DP | Rule |
|---|---|
| presence (112), state (105) | Debounced in `track.c`: anyone ↔ nobody after 0.5 s stable, move ↔ still after 5 s stable; then sent at once |
| distance (109) | Still-target distance (energy ≥ 50), mode of 5 samples (stock method); sent if changed ≥ 0.3 m **and** ≥ 5 s since last send; first fix and 0 on leave sent at once |
| illuminance (104) | Only if changed ≥ max(5 lx, 20 %) **and** ≥ 10 s since last send |
| settings (106, 107, 110, 111) | Only after a change / on 0x28 request |
| full-state refresh | All DPs every 10 min (keeps HA state correct after Z2M restarts) |

   All thresholds are compile-time constants in one header.
6. **Boot:** respond to the module's 9600-baud product query within its retry window; handle module resets.
7. **Watchdog** enabled; never block on UART.
8. **Target:** ~1 msg/s → a few messages per minute while presence latency stays < 200 ms (moving) / 3 s (static).

---

## 5. Unknowns to resolve in phase 1 (before writing code)

| # | Unknown | How |
|---|---|---|
| U1 | 🟢 Stock PID + version (0x01 reply) | Dump: `{"p":"ijxvkhd0","v":"1.1.24"}`, 0x0B byte 0x58 |
| U2 | 🟢 Tap A baud (9600 or 115200) | Dump: USART1 = 115200 (0x08002630), radar 256000 |
| U3 | 🟠 DP types and exact scaling of every DP | Types from dump table 0x08005ED0 (presence/state enum); scaling still by capture |
| U4 | 🟢 HA sensitivity 1–10 → radar 1–100 mapping, range → gates | Dump: radar = v × 10, cmd 0x0064 per gate 1..max_gate (0x08004350, 0x080042B4) |
| U5 | 🟢 Which U3 legs connect to ZT3L TX/RX and radar O_T2/RX/O_T1 | Dump: radar USART0 PA9/PA10, Tuya USART1 PA2/PA3 (AF1) |
| U6 | 🟢 Light sensor part + U3 ADC pin | Dump: PA5 = ADC_IN5, lx = (4095 − raw) × 660 / 1024 (0x08002994) |
| U7 | 🟢 Any button / LED on GD32 pins | Dump: status LED PA0, buttons PA1 / PB1 (pull-down), PWM LEDs PA4 (TIMER13) / PA6 (TIMER2); see `ui.c` |
| U8 | 🟢 Does stock send 0x24 time sync / other commands | Dump: no 0x24; sends 0x02 query every 1 s until joined, 0x03 `01` to pair. MCU OTA (0x0C–0x0E) not implemented |
| U9 | 🟢 GD32 read protection | SPC 0xA5 = none; backup done |

---

## 6. Phases

| # | Phase | Done when |
|---|---|---|
| 1 | **Sniff** Tap A (GD32↔ZT3L, both directions) and Tap B (radar→GD32) with the ESP32 devkit; change every setting from HA during capture | U1–U4, U8 answered, logs saved in `captures/` |
| 2 | **Map pins** by continuity | U5–U7 answered |
| 3 | **Back up** GD32 with RP2040 debugprobe + pyOCD | Full 64 KB flash + option bytes in `backup/`, or confirmed read-protected (→ buy spare first) |
| 4 | **Write firmware** (GCC + GD32E23x firmware library) with host-side unit tests for both parsers and the filter | Tests pass; replay of captured Tap B data produces expected Tap A output |
| 5 | **Bench test**: flash, ZT3L still paired, verify in Z2M | Stock converter matches, all exposes work, settings round-trip |
| 6 | **24 h soak** in place | Z2M log shows target rate; presence instant; leak sensors still routed |
| 7 | Optional: MCU OTA via Tuya 0x0C–0x0E | Update without opening the case |

---

## 7. Tooling

**Programmer:** RP2040 (Raspberry Pi Pico) + official debugprobe firmware.
Flash it: hold BOOTSEL, plug in, copy `debugprobe_on_pico.uf2`
(https://github.com/raspberrypi/debugprobe/releases).

| Pico pin | → P1 |
|---|---|
| GND (pin 3) | H2 |
| GP2 (pin 4) = SWCLK | H4 |
| GP3 (pin 5) = SWDIO | H3 |
| — | H1 (3.3 V) **leave unconnected** — board is powered by its own USB-C |

**Host software (macOS):** `brew install arm-none-eabi-gcc arm-none-eabi-binutils uv`, then
`make probe-setup` (creates `.venv` with pinned pyocd + pack `GigaDevice.GD32E23x_DFP`). No vendor
firmware library: the board layer is register-level (`firmware/board/gd32e23x/regs.h`).

**Flashing workflow** (`tools/probe/probe.sh`, never writes option bytes):

| Step | Command | Writes chip? |
|---|---|---|
| 1 | `make probe-list` — probe visible | no |
| 2 | `make probe-info` — option byte SPC: `A5` = unprotected, else STOP | no |
| 3 | `make backup` — 64 KB read twice + compared, sha256, option bytes → `backup/` | no |
| 4 | `make flash` — refuses unless a backup with matching sha256 exists | yes (sector erase) |
| ↩ | `make restore` — writes newest stock dump back | yes |

**Sniffer:** ESP32 devkit, RX-only taps + common GND (never drive the lines):
- Tap A: two UART RX inputs on ZT3L TXD and RXD (9600 or 115200).
- Tap B: one UART RX on radar `O_T2` (256000). ESP32 has 3 UARTs; UART0 is USB logging, so use
  UART1 + UART2 for the two Tap A directions and capture Tap B in a second session.
- Log with timestamps and direction tags to serial → Mac → `captures/*.log`.

---

## 8. Risks

| | Risk | Mitigation |
|---|---|---|
| 🔴 | GD32 read-protected → no backup, no way back | Check first; buy a spare sensor before mass erase |
| 🟠 | Stock PID/handshake details missed | Capture full power-on sequence and a re-pair |
| 🟠 | Sensitivity/range mapping differs from guess | Derive from Tap B capture, not from Z2M ranges |
| 🟠 | Light sensor scaling unknown | Calibrate against stock values captured in phase 1 |
| 🟢 | Routing quality | Unchanged — stock ZT3L firmware keeps the Zigbee stack |

---

## 9. Repo layout

```
Makefile               make test | fw | probe-info | backup | flash | restore
firmware/
  src/                 portable core, no hardware access (host-testable)
    config.h           all tunables + Ux placeholders (PID, DP types, sens map, lux scale)
    radar.c/h          X-RA2413MT stream parser + command builders
    tuya.c/h           Tuya MCU frame parser/builder, DP encode/decode
    filter.c/h         report policy (§4.5)
    track.c/h          radar state debounce + distance (mode of 5)
    ui.c/h             status LED, buttons, pairing blink, PWM LED fade (stock behaviour)
    settings.c/h       HA settings, range→gate / sens mapping, flash blob (magic + CRC16)
    app.c/h            glue: handshake, 0x04→radar config session, filtered 0x06 reports
    hal.h              hardware boundary
  board/gd32e23x/      GD32E230F8 layer: regs, clocks 48 MHz, UART IRQ rings, ADC, flash, FWDGT
    board.h            pin map (U5/U6 from stock dump), settings page 0x0800FC00
tests/                 host unit tests + fake HAL (cc, ASan/UBSan)
tools/probe/           pyOCD flasher helper + pinned requirements
captures/  backup/  docs/
```

---

## 10. Sources

- Radar datasheet: `docs/X-RA2413MT_Rev2.0_datasheet_CN.pdf` (mirror: https://github.com/liwei19920307/ESPMMW/tree/X-RA2413MT/doc)
- ESPHome component for the same radar: https://github.com/liwei19920307/ESPMMW (branch `X-RA2413MT`)
- Tuya Zigbee MCU protocol: https://developer.tuya.com/en/docs/iot/tuya-zigbee-module-uart-communication-protocol?id=K9ear5khsqoty
- ZT3L datasheet: https://developer.tuya.com/en/docs/iot/zt3l-module-datasheet?id=Ka438n1j8nuvu
- Z2M converter: https://github.com/Koenkk/zigbee-herdsman-converters/blob/master/src/devices/tuya.ts (search `_TZE204_ijxvkhd0`)
- GD32E230xx datasheet (TSSOP20 pin table): https://download.gigadevice.com/Datasheet/GD32E230xx%20Datasheet_Rev3.1.pdf
- RP2040 debugprobe: https://github.com/raspberrypi/debugprobe
