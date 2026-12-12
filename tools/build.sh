#!/usr/bin/env bash
# Builds the firmware with arduino-cli.
#   tools/build.sh c3|es3c28p [output-dir]
# Needs: arduino-cli, core esp32:esp32@2.0.12, libraries TFT_eSPI 2.5.43, WiFiManager 2.0.17, ArduinoJson 7.4.3.
# The TFT_eSPI setup header is passed on the compiler command line, so the installed library stays unmodified.
# Output: Sulphon.ino.bin (application, flash offset 0x10000) and Sulphon-<board>-full.bin (bootloader, partition
# table, boot selector and application in one image, flash offset 0x0).
set -euo pipefail
board="${1:?usage: tools/build.sh c3|es3c28p [output-dir]}"
root="$(cd "$(dirname "$0")/.." && pwd)"
out="${2:-$root/build/$board}"
case "$board" in
  c3)      chip=esp32c3
           fqbn="esp32:esp32:esp32c3:CDCOnBoot=cdc,PartitionScheme=huge_app"
           setup="$root/Sulphon/User_Setup.h" ;;
  es3c28p) chip=esp32s3
           fqbn="esp32:esp32:esp32s3:CDCOnBoot=cdc,FlashSize=16M,PSRAM=opi,PartitionScheme=app3M_fat9M_16MB"
           setup="$root/Sulphon/User_Setup_ES3C28P.h" ;;
  *) echo "unknown board: $board" >&2; exit 2 ;;
esac
flags="-DUSER_SETUP_LOADED -include $setup"
arduino-cli compile --fqbn "$fqbn" --warnings "${WARNINGS:-default}" \
  --build-property "compiler.cpp.extra_flags=$flags" \
  --build-property "compiler.c.extra_flags=$flags" \
  --build-path "$out/work" --output-dir "$out" "$root/Sulphon"

# One image for an empty board: bootloader 0x0, partition table 0x8000, boot selector 0xe000, application 0x10000.
data="$(arduino-cli config get directories.data)"
core="$data/packages/esp32/hardware/esp32/2.0.12"
esptool="$(ls "$data"/packages/esp32/tools/esptool_py/*/esptool.py | head -n 1)"
python3 "$esptool" --chip "$chip" merge_bin -o "$out/Sulphon-$board-full.bin" \
  --flash_mode keep --flash_freq keep --flash_size keep \
  0x0 "$out/Sulphon.ino.bootloader.bin" 0x8000 "$out/Sulphon.ino.partitions.bin" \
  0xe000 "$core/tools/partitions/boot_app0.bin" 0x10000 "$out/Sulphon.ino.bin" >/dev/null
echo "built $out/Sulphon-$board-full.bin ($(wc -c < "$out/Sulphon-$board-full.bin") bytes)"
