#!/usr/bin/env bash
# GD32E230F8 (U3) programmer helper: RP2040 debugprobe + pyOCD.
#
# Wiring (README "Hardware"): probe GND→H2, GP2 SWCLK→H4, GP3 SWDIO→H3. H1 (3.3 V) unconnected,
# board powered from its own USB-C.
#
# Runs on macOS bash 3.2 (no ${x,,}, guarded empty arrays).
#
# Commands:
#   setup              create .venv, install pyocd + GD32E23x pack
#   list               show connected probes
#   info               IDCODE, flash size, option bytes, read-protection verdict (read-only)
#   backup             dump 64 KB flash + option bytes twice, compare, store in backup/ (read-only)
#   flash <file>       program .hex/.elf/.bin (refuses without a verified backup)
#   restore [file]     program a stock dump back (default: newest backup/stock_flash_*.bin)
#   reset              reset and run the target
#
# Option bytes are never written by this script.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
VENV="$ROOT/.venv"
PYOCD="$VENV/bin/pyocd"
BACKUP_DIR="$ROOT/backup"
TARGET="gd32e230f8"
FREQ="${PROBE_FREQ:-1000000}"

FLASH_BASE=0x08000000
FLASH_SIZE=0x10000          # 64 KB
OB_BASE=0x1FFFF800          # option bytes: SPC, USER, DATA0, DATA1, WP0, WP1 (+ complements)
OB_SIZE=16
FLASH_SIZE_REG=0x1FFFF7E0   # 16-bit, KB
FMC_OBSTAT=0x4002201C       # bit1 SPC (level 1), bit2 SPC_H (level 2)

die() { echo "error: $*" >&2; exit 1; }
need_pyocd() { [[ -x "$PYOCD" ]] || die "pyocd missing, run: $0 setup"; }

# Reads only need the generic Cortex-M target; flashing needs the pack's flash algorithm.
pcmd() { "$PYOCD" commander -t cortex_m -f "$FREQ" -O connect_mode=attach "$@"; }

cmd_setup() {
  command -v uv >/dev/null || die "uv not found (brew install uv)"
  [[ -d "$VENV" ]] || uv venv "$VENV"
  uv pip install --python "$VENV/bin/python" -r "$ROOT/tools/probe/requirements.txt"
  "$PYOCD" pack install "$TARGET"
  "$PYOCD" list --targets | grep -i "$TARGET" || die "target $TARGET not available after pack install"
}

cmd_list() { need_pyocd; "$PYOCD" list; }

read_hex() { # addr len → space-separated hex bytes
  local out
  out="$(pcmd -c "read8 $1 $2" 2>&1)" || { echo "$out" >&2; die "SWD read failed (wiring? power?)"; }
  echo "$out" | grep -E '^[0-9a-fA-F]{8}:' | cut -d: -f2 | awk '{for(i=1;i<=NF;i++) if ($i ~ /^[0-9a-fA-F][0-9a-fA-F]$/) printf "%s ", $i}'
}

cmd_info() {
  need_pyocd
  echo "== probe"; "$PYOCD" list
  echo "== target (attach, no halt)"
  pcmd -c "status" -c "read32 $FMC_OBSTAT 4" -c "read16 $FLASH_SIZE_REG 2" -c "read8 $OB_BASE $OB_SIZE" -c "read32 $FLASH_BASE 8"
  local ob spc obstat
  ob=($(read_hex $OB_BASE $OB_SIZE))
  spc="${ob[0]:-??}"
  obstat="$(pcmd -c "read32 $FMC_OBSTAT 4" 2>/dev/null | grep -E '^[0-9a-fA-F]{8}:' | awk '{print $2}')"
  echo "== verdict"
  echo "option byte SPC = 0x$spc, FMC_OBSTAT = 0x$obstat"
  spc="$(echo "$spc" | tr 'A-F' 'a-f')"
  case "$spc" in
    a5) echo "read protection: NONE (level 0) → backup possible" ;;
    cc) echo "read protection: LEVEL 2 (permanent, SWD disabled) → NO backup, NO reflash. STOP." ;;
    *)  echo "read protection: LEVEL 1 → flash not readable; unlocking mass-erases stock fw. STOP and get a spare." ;;
  esac
}

sha() { shasum -a 256 "$1" | awk '{print $1}'; }

cmd_backup() {
  need_pyocd
  mkdir -p "$BACKUP_DIR"
  local ts; ts="$(date +%Y%m%d-%H%M%S)"
  local f1="$BACKUP_DIR/stock_flash_$ts.bin" f2="$BACKUP_DIR/.verify_$ts.bin" ob="$BACKUP_DIR/stock_ob_$ts.bin"
  echo "== reading flash (pass 1)"; pcmd -c "savemem $FLASH_BASE $FLASH_SIZE $f1"
  echo "== reading flash (pass 2)"; pcmd -c "savemem $FLASH_BASE $FLASH_SIZE $f2"
  echo "== reading option bytes";   pcmd -c "savemem $OB_BASE $OB_SIZE $ob"
  [[ "$(stat -f%z "$f1")" -eq $((FLASH_SIZE)) ]] || die "dump size mismatch"
  [[ "$(sha "$f1")" == "$(sha "$f2")" ]] || { rm -f "$f1" "$f2"; die "two reads differ, unstable SWD link; lower PROBE_FREQ and retry"; }
  rm -f "$f2"
  # A protected chip reads back as all 0x00 or all 0xFF.
  local uniq; uniq="$(xxd -p -c1 "$f1" | sort -u | wc -l | tr -d ' ')"
  [[ "$uniq" -gt 2 ]] || { mv "$f1" "$f1.suspect"; die "dump is blank/uniform → read protection likely active; see '$0 info'"; }
  # Stack pointer must point into 8 KB SRAM, reset vector into flash (thumb bit set).
  local sp pc
  sp="$(xxd -s 0 -l 4 -e "$f1" | awk '{print $2}')"; pc="$(xxd -s 4 -l 4 -e "$f1" | awk '{print $2}')"
  echo "vector table: SP=0x$sp reset=0x$pc"
  [[ "$sp" == 2000* ]] || echo "warning: SP not in SRAM, check dump"
  [[ "$pc" == 0800* ]] || echo "warning: reset vector not in flash, check dump"
  sha "$f1" > "$f1.sha256"
  echo "== backup OK"
  ls -l "$f1" "$f1.sha256" "$ob"
}

latest_backup() { ls -1t "$BACKUP_DIR"/stock_flash_*.bin 2>/dev/null | head -1 || true; }

require_backup() {
  local b; b="$(latest_backup)"
  [[ -n "$b" ]] || die "no backup/stock_flash_*.bin found; run '$0 backup' first (never flash without a backup)"
  [[ -f "$b.sha256" && "$(sha "$b")" == "$(cat "$b.sha256")" ]] || die "backup $b has no matching .sha256; re-run backup"
  echo "backup present: $b"
}

DBG_CTL0=0x40015804         # bit 8 FWDGT_HOLD: watchdog frozen while the core is halted

program() { # file
  local f="$1" addr="" bin="" rb
  [[ -f "$f" ]] || die "file not found: $f"
  [[ "$f" == *.bin ]] && addr="$FLASH_BASE"
  # One SWD session: freeze watchdog → reset-halt (clean clocks; halting a running stock fw made the
  # flash algorithm fault with PGAERR) → sector-erase + program → verify → reset.
  # The stock firmware runs the FWDGT; without the hold it could reset the chip mid-flash.
  # Sector erase only: option bytes and untouched pages are never erased.
  "$PYOCD" commander -t "$TARGET" -f "$FREQ" -O connect_mode=attach -O chip_erase=sector \
    -c "write32 $DBG_CTL0 0x00000100" -c "reset halt" -c "load $f $addr" -c "reset halt"
  # Read back and compare byte-for-byte before letting the chip run.
  if [[ "$f" == *.bin ]]; then bin="$f"; elif [[ -f "${f%.*}.bin" ]]; then bin="${f%.*}.bin"; fi
  if [[ -n "$bin" ]]; then
    rb="$(mktemp -t zy_readback)"
    pcmd -c "savemem $FLASH_BASE $(stat -f%z "$bin") $rb" >/dev/null
    cmp -s "$bin" "$rb" || { rm -f "$rb"; die "VERIFY FAILED: flash differs from $bin (chip left halted; SWD still works, retry or restore)"; }
    rm -f "$rb"; echo "verify OK ($(stat -f%z "$bin") bytes match $bin)"
  else
    echo "warning: no .bin next to $f, skipped read-back verify"
  fi
  pcmd -c "reset"
}

cmd_flash() {
  need_pyocd; [[ $# -ge 1 ]] || die "usage: $0 flash <firmware.hex|elf|bin>"
  require_backup
  program "$1"
}

cmd_restore() {
  need_pyocd
  local f="${1:-$(latest_backup)}"
  [[ -n "$f" ]] || die "no backup to restore"
  echo "restoring $f"; program "$f"
}

cmd_reset() { need_pyocd; "$PYOCD" reset -t cortex_m -f "$FREQ"; }

case "${1:-}" in
  setup)   cmd_setup ;;
  list)    cmd_list ;;
  info)    cmd_info ;;
  backup)  cmd_backup ;;
  flash)   shift; cmd_flash "$@" ;;
  restore) shift; cmd_restore "$@" ;;
  reset)   cmd_reset ;;
  *) sed -n '2,/^# Option bytes/p' "$0"; exit 1 ;;
esac
