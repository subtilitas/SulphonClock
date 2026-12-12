#!/usr/bin/env bash
# Builds the host simulator for both boards and runs the test suite.
#   tools/test.sh [part of a test name]
# SANITIZE=1 builds with AddressSanitizer and UndefinedBehaviorSanitizer.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
cd "$root/sim"
for board in c3 es3c28p; do
  build="build/$board${SANITIZE:+-san}"
  make -s -j"$(nproc)" BOARD="$board" BUILD="$build" ${SANITIZE:+SANITIZE=1}
  ASAN_OPTIONS=detect_leaks=0 "$build/sulphon-sim" test "$@"
done
