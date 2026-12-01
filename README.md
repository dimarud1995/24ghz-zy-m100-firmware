# ZY-M100-24G quiet firmware

Open-source replacement firmware for the main MCU (GigaDevice **GD32E230F8**) inside the Tuya
**ZY-M100-24G** 24 GHz mmWave presence sensor (Zigbee `TS0601`, manufacturer `_TZE204_ijxvkhd0`).

The stock firmware sends a Zigbee report about **once per second, 24/7**, even when nothing changes.
This firmware sends a report only when presence, distance or illuminance actually changes, and keeps
presence detection fast. It is a drop-in replacement: the device keeps its Tuya identity and datapoints,
so the **stock Zigbee2MQTT converter works unchanged**, with no external converter and no Home Assistant changes.

> **Status: experimental.** The core firmware (radar, filtering, settings, light sensor) runs on the
> author's device and is paired in Zigbee2MQTT. Status LED / buttons / pairing (`ui.c`) are host-tested
> but not yet verified on hardware. A 24 h soak test is pending. Flashing needs opening the case and an
> SWD programmer, and you do it at your own risk (see [Disclaimer](#disclaimer)).

---

## Why

Measured with the stock firmware over ~25 h in Zigbee2MQTT (Z2M):

| Metric | Stock firmware |
|---|---|
| MQTT publishes from one sensor | **70,350** (~1/s, around the clock) |
| Identical repeats | ~60,000 |
| Share of all Zigbee traffic in the house | ~90 % |
| Typical repeated payload | `{"presence":false,"distance":0,"illuminance":1, ...}` |

The device is a mains-powered Zigbee router, so this traffic competes with the battery devices routed
through it. Z2M's `debounce` / `throttle` options cannot help: they act after the frame has already crossed
the radio, and a long `debounce` breaks presence entirely (the 1/s stream keeps resetting the timer).

## How it works

The board has three microcontrollers in a chain. Only the middle one gets new firmware:

```
╔══════════════╗           ╔════════════╗               ╔═══════════════╗
║ X-RA2413MT   ║──10 Hz──▶ ║ GD32E230F8 ║──on change──▶ ║ ZT3L          ║
║ radar module ║  UART     ║ Tuya MCU   ║  UART         ║ Zigbee module ║
║ stock fw     ║           ║ THIS fw    ║               ║ stock fw      ║
╚══════════════╝           ╚════════════╝               ╚═══════════════╝
```

| Part | Role | Touched? |
|---|---|---|
| Radar module `X-RA2413MT` (XinMiaoLink; S3KM111L radar SoC + GD32E230K8) | Presence detection, 10 frames/s at 256000 baud | No |
| Main MCU **U3** `GD32E230F8P6` (Cortex-M23, 64 KB flash, TSSOP20) | Radar data → Tuya datapoints | **Yes** |
| Zigbee module Tuya `ZT3L` | Zigbee stack, routing, Tuya identity | No |

Because the Zigbee module keeps its stock firmware, pairing, routing and the device identity stay
exactly as they are, and Z2M matches the device as before.

The firmware is bare-metal C with no vendor library and no libc: **7.6 KB flash / 1.4 KB RAM**.
All protocol and policy logic is portable and covered by **369 host unit-test checks** (ASan + UBSan).

## Report policy

All thresholds are compile-time constants in [`firmware/src/config.h`](firmware/src/config.h).

| Datapoint | When it is sent |
|---|---|
| `presence`, `state` | Debounced: anyone ↔ nobody after 0.5 s stable, moving ↔ still after 5 s stable; then sent at once |
| `distance` | Still-target distance (energy ≥ 50), mode of 5 samples (same method as stock). Sent if changed ≥ 0.3 m **and** ≥ 5 s since the last send; first fix and 0 on leave are sent at once |
| `illuminance` | Changed ≥ max(5 lx, 20 %) **and** ≥ 10 s since the last send |
| settings | After a change from Home Assistant, or when the gateway asks for all datapoints |
| everything | Full refresh every 10 min, so Home Assistant recovers after a Z2M restart |

Settings written from Home Assistant are applied to the radar in one config session, stored in the
last flash page of the GD32 (CRC-protected) and re-applied at boot. A hardware watchdog is enabled and
no code path blocks on a UART.

## Datapoints

Identical to the stock firmware, so the stock converter in
[zigbee-herdsman-converters](https://github.com/Koenkk/zigbee-herdsman-converters) (model `ZY-M100-24G`)
keeps working.

| DP | Z2M name | Type | Encoding |
|---|---|---|---|
| 112 | `presence` | enum | 1 = present (must be enum: Z2M `trueFalse1` checks `v === 1`, so a bool DP never reads true) |
| 105 | `state` | enum | none = 0, presence = 1, move = 2 |
| 109 | `distance` | value | cm |
| 104 | `illuminance` | value | lx |
| 106 | `motion_sensitivity` | value | HA writes 1–10, device reports ×10 |
| 111 | `presence_sensitivity` | value | HA writes 1–10, device reports ×10 |
| 107 | `max_range` | value | cm (HA 1.5–5.5 m) |
| 110 | `presence_timeout` | value | s |
| 102 / 103 | `illuminance_treshold_max/min` | value | also drive the two PWM LEDs, like stock |
| 1, 2, 7, 8, 101 | (not exposed by Z2M) | — | answered like stock |

Product info reply: `{"p":"ijxvkhd0","v":"1.1.24"}`, MCU version byte `0x58`.

## Hardware

Board marking `ZY-M100-V1.4-24G`, USB-C powered.

### SWD header P1

Four through-holes in a column left of U3. The square pad at the bottom is 3.3 V.

| P1 hole (bottom → top) | U3 pin | Signal | RP2040 debugprobe |
|---|---|---|---|
| H1 (square) | 16 | 3.3 V | **leave unconnected**, the board powers itself from USB-C |
| H2 | 15 | GND | GND (pin 3) |
| H3 | 19 (PA13) | SWDIO | GP3 (pin 5) |
| H4 (top) | 20 (PA14) | SWCLK | GP2 (pin 4) |

### GD32 pin map

| Pin | Function |
|---|---|
| PA9 / PA10 | USART0 → radar, 256000 8N1 |
| PA2 / PA3 | USART1 → ZT3L, 115200 8N1 |
| PA5 | ADC_IN5, light sensor (inverted: more light → lower reading) |
| PA7 | Driven high ~100 ms after boot (as stock; likely radar enable) |
| PA0 | Status LED, active high |
| PA1 / PB1 | Buttons, active high, pull-down |
| PA4 / PA6 | PWM LEDs (TIMER13 CH0 / TIMER2 CH0) |

Do not touch the radar module's own SWD pads (J2 on its back) or the ZT3L.

## Build and flash

Tested on macOS. `tools/probe/probe.sh` uses BSD `stat`, so Linux needs small changes.

**Requirements**

- Toolchain: `brew install arm-none-eabi-gcc arm-none-eabi-binutils uv`
- Programmer: Raspberry Pi Pico flashed with the official
  [debugprobe](https://github.com/raspberrypi/debugprobe/releases) firmware (`debugprobe_on_pico.uf2`)
- `make probe-setup` creates `.venv` with a pinned pyOCD and the `GigaDevice.GD32E23x_DFP` pack

**Build and test**

```bash
make test   # host unit tests (ASan + UBSan)
make fw     # firmware/build/zy-m100-fw.{elf,hex,bin}
```

**Flash** (board on its own USB-C power, probe wired as above)

| Step | Command | Writes the chip? |
|---|---|---|
| 1 | `make probe-list`: probe visible | no |
| 2 | `make probe-info`: read protection check. SPC `A5` = unprotected, anything else: **stop** | no |
| 3 | `make backup`: 64 KB read twice and compared, sha256, option bytes → `backup/` | no |
| 4 | `make flash`: refuses unless a verified backup exists; sector erase, read-back verify | yes |
| ↩ | `make restore`: writes your newest stock backup back | yes |

**Always keep your own backup.** It is the only way back to stock firmware. This repository does
not and will not ship the stock image. `backup/` is gitignored on purpose. Option bytes are never written.

The Zigbee module stays paired across a GD32 reflash. If it ever needs re-pairing, hold a button for 6 s.

## Findings

Reverse-engineering notes for anyone working with this device or radar.

**Radar protocol (X-RA2413MT).** It is in the same family as the HLK-LD2410, but differs from both
the LD2410 and its own datasheet in places.

- UART 256000 8N1, little-endian. Data frame: `F4 F3 F2 F1 | len(2) | type AA | payload | 55 00 | F8 F7 F6 F5`.
  Basic payload: `state(1) move_cm(2) move_energy(1) static_cm(2) static_energy(1)`.
- **Target state is `0` none, `1` moving, `2` static, `3` both**, contrary to the datasheet's `0x01–0x04`
  (confirmed from the stock firmware and from live radar frames).
- Command frame `FD FC FB FA | len(2) | cmd(2) value | 04 03 02 01`; ACK is `cmd | 0x0100`.
  `0x00FF` enter config, `0x00FE` exit, `0x0060` max gates / no-one duration, `0x0064` gate sensitivity.
- Gates are 0.75 m, max gate 2–6.
- Stock sensitivity mapping: radar value = HA value × 10, written **per gate 1..max_gate** with
  `0x0064`, same value for motion and still.

**Tuya serial protocol.** Uses the standard
[Tuya Zigbee MCU protocol](https://developer.tuya.com/en/docs/iot/tuya-zigbee-module-uart-communication-protocol?id=K9ear5khsqoty)
at a fixed 115200 baud.

- Stock never sends time sync (`0x24`) and has no MCU OTA.
- It polls network status (`0x02`) every 1 s until joined, and requests pairing with `0x03 01`.

**Light sensor.** `lx = (4095 − raw) × 660 / 1024`, EMA ¼, capped at 2000 lx (stock formula).

**Flashing.** Halting the running stock firmware and then flashing made the GD32 flash algorithm fault
(`PGAERR`, core lockup). Reset-halt first, with the watchdog frozen via `DBG_CTL0.FWDGT_HOLD`, works reliably.

## Project layout

```
Makefile               make test | fw | probe-setup | probe-info | backup | flash | restore
firmware/
  src/                 portable core, no hardware access (host-testable)
    config.h           all tunables: identity, DP ids/types, filter thresholds, timings
    radar.c/h          X-RA2413MT stream parser + command builders
    tuya.c/h           Tuya MCU frame parser/builder, DP encode/decode
    track.c/h          radar state debounce + distance (mode of 5)
    filter.c/h         report policy
    settings.c/h       HA settings, range→gate / sensitivity mapping, flash blob (magic + CRC16)
    ui.c/h             status LED, buttons, pairing blink, PWM LED fade
    app.c/h            glue: handshake, settings → radar config session, filtered reports
    hal.h              hardware boundary
  board/gd32e23x/      register-level GD32E230F8 layer: clocks, UART IRQ rings, ADC, flash, watchdog
tests/                 host unit tests + fake HAL
tools/probe/           pyOCD flasher helper (backup-before-flash enforced)
backup/                your local stock dumps (gitignored)
```

## Related projects

[Andrik45719/ZY-M100](https://github.com/Andrik45719/ZY-M100) solves the same problem differently.
The two projects are **independent**: this firmware shares no code, binaries or patches with it, and
was written from the radar and Tuya protocol documentation and analysis of the author's own device.
It is listed here only so you can pick the approach that suits you.

| | Andrik45719/ZY-M100 | This project |
|---|---|---|
| Approach | Binary-patched stock firmware images | Open-source rewrite (MIT), built from source |
| Distance | Reporting disabled | Kept, sent on meaningful change |
| Tuning | Fixed in the image | All thresholds in `config.h` |
| Variants | Several ZY-M100 models | `_TZE204_ijxvkhd0` (ZY-M100-24G) only |

## Disclaimer

- **Use at your own risk.** Opening and reflashing the device voids any warranty and can brick it.
  Make and keep your own backup before writing anything.
- Not affiliated with or endorsed by Tuya, GigaDevice, XinMiaoLink or the Zigbee2MQTT project.
  Product names are used only to identify compatible hardware.
- This repository contains no vendor firmware, code or datasheets. Behaviour that had to match the
  stock firmware was reimplemented from scratch for interoperability, from protocol documentation and
  from analysing the author's own device.

## References

- X-RA2413MT datasheet and an ESPHome component for the same radar:
  [liwei19920307/ESPMMW](https://github.com/liwei19920307/ESPMMW/tree/X-RA2413MT)
- [Tuya Zigbee MCU serial protocol](https://developer.tuya.com/en/docs/iot/tuya-zigbee-module-uart-communication-protocol?id=K9ear5khsqoty)
- [ZT3L module datasheet](https://developer.tuya.com/en/docs/iot/zt3l-module-datasheet?id=Ka438n1j8nuvu)
- [Zigbee2MQTT converter](https://github.com/Koenkk/zigbee-herdsman-converters/blob/master/src/devices/tuya.ts) (search `_TZE204_ijxvkhd0`)
- [GD32E230xx datasheet](https://download.gigadevice.com/Datasheet/GD32E230xx%20Datasheet_Rev3.1.pdf)

## License

[MIT](LICENSE)
