# Third-party notices

Sulphon's own code is MIT licensed (see `LICENSE`). It is built with these projects, which keep their own licences.
None of their source is copied into this repository; you install them yourself (see README).

| Project | Used for | Licence |
|---|---|---|
| [Arduino core for ESP32](https://github.com/espressif/arduino-esp32) 2.0.12 (WiFi, WebServer, HTTPClient, Preferences, ArduinoOTA, ESPmDNS) | board support, Wi-Fi, web panel | LGPL-2.1 (core), Apache-2.0 (ESP-IDF) |
| [TFT_eSPI](https://github.com/Bodmer/TFT_eSPI) by Bodmer | display driver and built-in fonts | FreeBSD / MIT (see its `license.txt`) |
| [WiFiManager](https://github.com/tzapu/WiFiManager) by tzapu | Wi-Fi setup hotspot | MIT |
| [ArduinoJson](https://arduinojson.org) by Benoit Blanchon | weather JSON | MIT |

The ready-made images in `firmware/` include compiled code from the projects above. The ESP32 Arduino core is LGPL-2.1:
the full source of this firmware and the build steps in the README let you rebuild and relink it with a changed core.

## Weather data

Weather and air quality come from [Open-Meteo.com](https://open-meteo.com/), licensed
[CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). Free for non-commercial use without an API key.
