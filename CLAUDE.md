# CLAUDE.md

Custom firmware for the main MCU (GD32E230F8, U3) of the Tuya ZY-M100-24G mmWave presence sensor
(`TS0601` / `_TZE204_ijxvkhd0`). Protocols, pinouts, findings: **README.md** — read it first.

## Hard rules
- Replace only the GD32E230F8 firmware. Never flash the ZT3L Zigbee module or the radar module.
- Stay compatible with the stock Zigbee2MQTT converter: same Tuya PID, DP IDs, DP types and scaling (README "Datapoints").
- Never write to the GD32 before a flash backup exists in `backup/` (or read protection is confirmed and the user agrees).
- Programmer wiring: only GND, SWDIO, SWCLK from the RP2040 debugprobe; never connect probe 3.3 V while the board is on USB-C.
- Sniffer taps are RX-only; never drive the board's UART lines.
- The repo is **public**: never commit stock dumps (`backup/` is gitignored), third-party datasheets,
  copied vendor code, or personal data (device IEEE addresses, home/room names, emails, tokens).

## Layout
- `firmware/src` portable core · `firmware/board/gd32e23x` hardware layer · `tests/` host tests · `tools/probe` flasher
- `backup/` local stock dumps (gitignored) · `captures/` local logs (gitignored) · `docs/` local datasheets (gitignored)

## Commands
`make test` (host tests) · `make fw` (target build) · `make probe-info` / `backup` / `flash` / `restore` (README "Build and flash").
