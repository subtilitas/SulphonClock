#!/usr/bin/env bash
# Renders every page and clock face of both boards with the host simulator.
#   tools/screenshots.sh <output-dir>      writes <output-dir>/c3/*.png and <output-dir>/es3c28p/*.png
set -euo pipefail
out="${1:?usage: tools/screenshots.sh <output-dir>}"
root="$(cd "$(dirname "$0")/.." && pwd)"
mkdir -p "$out/c3" "$out/es3c28p"
out="$(cd "$out" && pwd)"
cd "$root/sim"
for board in c3 es3c28p; do
  make -s -j"$(nproc)" BOARD="$board"
  "build/$board/sulphon-sim" shots "$out/$board"
done
