#!/usr/bin/env bash
# Assembles the wiki: the pages of docs/wiki plus a generated page "Screens" with simulator screenshots.
#   tools/wiki.sh <output-dir>
set -euo pipefail
out="${1:?usage: tools/wiki.sh <output-dir>}"
root="$(cd "$(dirname "$0")/.." && pwd)"
mkdir -p "$out"
out="$(cd "$out" && pwd)"
cp "$root"/docs/wiki/*.md "$out/"
rm -rf "$out/screens"
"$root/tools/screenshots.sh" "$out/screens"
{
  echo "# Screens"
  echo
  echo "Rendered by the host simulator from the firmware sources, without weather data and without a battery."
  echo "Simulated date: Friday 2026-12-11, time zone UTC."
  for board in es3c28p c3; do
    echo
    if [ "$board" = es3c28p ]; then echo "## LCDWIKI ES3C28P, 320 x 240"; else echo "## ESP32-C3 SuperMini build, 160 x 128 (shown at 2x)"; fi
    echo
    for f in "$out/screens/$board"/*.png; do
      name="$(basename "$f" .png)"
      echo "![${name}](screens/$board/$name.png)"
    done
  done
} > "$out/Screens.md"
# every page the Home table links to must exist
for page in $(grep -o '\[\[[^]]*\]\]' "$out/Home.md" | tr -d '[]'); do
  [ -f "$out/$page.md" ] || { echo "Home.md links to a missing page: $page" >&2; exit 1; }
done
echo "wiki assembled in $out ($(ls "$out"/*.md | wc -l) pages)"
