#!/bin/bash
# flash_p4lcd35.sh - flash the Chinese P4 3.5 firmware (TANK_P4_LCD35, ST7796 SPI)
# to the Waveshare ESP32-P4-WIFI6-Touch-LCD-3.5 (16 MB flash, 3.5in 480x320 landscape).
#
# This board needs ESP-IDF 5.5 (riscv32 P4). This script does NOT rebuild: it flashes
# the already-built Chinese image in /tmp/p4lcd35-build. Use --build to rebuild first.
#
#   tools/flash_p4lcd35.sh                 # flash app + otadata (KEEPS the tank/NVS save)
#   tools/flash_p4lcd35.sh --port /dev/cu.usbmodem1101
#   tools/flash_p4lcd35.sh --build         # rebuild with -DPT_ZH=1, then flash
#   tools/flash_p4lcd35.sh --full          # blank board: also write model + trailer + bootloader + table
#   tools/flash_p4lcd35.sh --chip-check    # only read chip id/revision, no flashing
#
# The save lives in NVS at 0x9000..0xF000 and is never touched by a normal flash.
# --full is only for a board that has never run the tank (it writes the model too).
# NOTE: confirm the silicon revision before flashing. rev1.x needs a rev1 bootloader;
# this build is configured for rev3_x. Use --chip-check to read the actual revision.
set -euo pipefail
cd "$(dirname "$0")/.."
B=${P4LCD35_BUILD:-/tmp/p4lcd35-build}
IDF=${IDF_5_5:-$HOME/esp/esp-idf-5.5.7}
[ -f "$IDF/export.sh" ] || { echo "flash_p4lcd35: no ESP-IDF 5.5 at $IDF (set IDF_5_5=...)"; exit 1; }
. "$IDF/export.sh" > /dev/null 2>&1

PORT=""
BUILD=0
FULL=0
CHIPCHECK=0
while [ $# -gt 0 ]; do
  case "$1" in
    --port) PORT=${2:-}; shift 2;;
    --build) BUILD=1; shift;;
    --full) FULL=1; shift;;
    --chip-check) CHIPCHECK=1; shift;;
    *) echo "flash_p4lcd35: unknown arg $1"; exit 1;;
  esac
done

if [ "$BUILD" = 1 ]; then
  echo "flash_p4lcd35: rebuilding the Chinese image..."
  ( cd firmware && idf.py -B "$B" -DPT_ZH=1 build ) || { echo "flash_p4lcd35: build FAILED"; exit 1; }
fi
[ -f "$B/pocket_tank.bin" ] || { echo "flash_p4lcd35: no $B/pocket_tank.bin (run with --build)"; exit 1; }
grep -q 'CONFIG_POCKET_TANK_P4_LCD35=y' "$B/sdkconfig" || { echo "flash_p4lcd35: $B is not a P4 3.5 build"; exit 1; }

if [ -z "$PORT" ]; then
  PORT=$(python - <<'PY'
import sys
try:
    from serial.tools import list_ports
except ImportError:
    sys.exit(0)
# the P4 3.5 enumerates as a JTAG/UART bridge; pick the first likely port
for p in list_ports.comports():
    d = p.device.replace("/dev/tty.", "/dev/cu.")
    if "usbmodem" in d or "usbserial" in d:
        print(d); sys.exit(0)
sys.exit(1)
PY
) || { echo "flash_p4lcd35: no board found; pass --port /dev/cu.usbmodemXXXX"; echo "  ports:"; ls /dev/cu.usb* 2>/dev/null || true; exit 1; }
fi
echo "flash_p4lcd35: port $PORT"

ESPTOOL="python -m esptool --chip esp32p4 -p $PORT -b 460800 --before default_reset --after hard_reset"

if [ "$CHIPCHECK" = 1 ]; then
  $ESPTOOL chip_id
  echo "flash_p4lcd35: read the rev above; rev1.x needs a rev1 bootloader build, rev3.x is what this image targets"
  exit 0
fi

if [ "$FULL" = 1 ]; then
  echo "flash_p4lcd35: FULL - writing bootloader, table, model, trailer and app (blank board)"
  ( cd "$B" && $ESPTOOL write_flash @flash_args ) || exit 1
  $ESPTOOL --after no_reset write_flash 0x290000 model/out/model_q4.bin || exit 1
  $ESPTOOL --after no_reset write_flash 0xA8F000 "$B/model_trailer.bin" || exit 1
else
  echo "flash_p4lcd35: app + otadata only - the NVS save at 0x9000 is preserved"
  $ESPTOOL write_flash 0xA90000 "$B/ota_data_initial.bin" 0x10000 "$B/pocket_tank.bin" || exit 1
fi
echo "flash_p4lcd35: done"
