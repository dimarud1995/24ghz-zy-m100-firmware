# CLAUDE.md

Custom firmware for the main MCU (GD32E230F8, U3) of the Tuya ZY-M100-24G mmWave presence sensor
(`TS0601` / `_TZE204_ijxvkhd0`). Full brief, protocols, pinouts and phases: **README.md** — read it first.

## Hard rules
- Path B only: replace the GD32E230F8 firmware. Never flash the ZT3L Zigbee module or the radar module.
- Stay compatible with the stock Zigbee2MQTT converter: same Tuya PID, DP IDs, DP types and scaling (README §3.3).
- Never write to the GD32 before a flash backup exists in `backup/` (or read protection is confirmed and the user agrees).
- Programmer wiring: only GND, SWDIO, SWCLK from the RP2040 debugprobe; never connect probe 3.3 V while the board is on USB-C.
- Sniffer taps are RX-only; never drive the board's UART lines.

## Layout
- `firmware/src` portable core · `firmware/board/gd32e23x` hardware layer · `tests/` host tests · `tools/probe` flasher
- `captures/` phase 1 logs · `backup/` stock flash dumps (tracked; repo must stay private) · `docs/` datasheets

## Current status
See README "Status" line and §5 (unknowns U1–U9). Code: `make test` (host), `make fw` (target). Next: `make probe-info` + `make backup` when the RP2040 arrives; phase 1 sniff fills config.h.
