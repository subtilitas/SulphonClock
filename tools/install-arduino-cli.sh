#!/usr/bin/env bash
# Installs arduino-cli into ~/.local/bin (Linux x86-64). Used by the workflows.
set -euo pipefail
ver="${ARDUINO_CLI_VERSION:-1.6.0}"
mkdir -p "$HOME/.local/bin"
curl -fsSL "https://downloads.arduino.cc/arduino-cli/arduino-cli_${ver}_Linux_64bit.tar.gz" | tar -xz -C "$HOME/.local/bin" arduino-cli
"$HOME/.local/bin/arduino-cli" version
