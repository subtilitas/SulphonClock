#!/usr/bin/env bash
# Installs the pinned build dependencies with arduino-cli (must be on PATH):
# ESP32 Arduino core 2.0.12, TFT_eSPI 2.5.43, WiFiManager 2.0.17, ArduinoJson 7.4.3.
set -euo pipefail
url="https://raw.githubusercontent.com/espressif/arduino-esp32/gh-pages/package_esp32_index.json"
arduino-cli config init --overwrite >/dev/null
arduino-cli config set board_manager.additional_urls "$url"
arduino-cli core update-index
arduino-cli core install esp32:esp32@2.0.12
arduino-cli lib install "TFT_eSPI@2.5.43" "WiFiManager@2.0.17" "ArduinoJson@7.4.3"
# esptool of core 2.0.12 needs pyserial
python3 -c "import serial" 2>/dev/null || python3 -m pip install --quiet --user pyserial 2>/dev/null \
  || python3 -m pip install --quiet --user --break-system-packages pyserial
