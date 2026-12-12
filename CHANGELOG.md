# Changelog

This file is the running record of the project. Dates are ISO 8601.

## Unreleased

## 13.1.0 - 2026-12-12

Based on Sulphon OS 13.0 by Ishaan. `FW_VERSION` is `13.1`.

State of verification:

- Firmware builds for both boards with `arduino-cli`, core 2.0.12, `--warnings all`.
- Host test suite: 40 tests (ESP32-C3 build) and 42 tests (ES3C28P build) pass, also under AddressSanitizer and
  UndefinedBehaviorSanitizer. Line coverage of `Sulphon/`: 78 %.
- ES3C28P: not run on hardware. See "Limits" in `README.md`.
- ESP32-C3 SuperMini build: not re-tested on hardware after the changes below.

### Added

- Board LCDWIKI ES3C28P (ESP32-S3, ILI9341V 320 x 240, FT6336G touch screen, ES8311 codec, WS2812 LED).
  `SULPHON_BOARD` in `s_config.h` selects the board; the default follows the chip.
- `s_canvas.h`: draws the 160 x 128 layout at 320 x 240 with native fonts and shapes.
- Touch screen gestures: the screen is one pad, swipes change the page, the BOOT key is a second pad.
- Time server setting: web panel card "Internet time", console command `ntp [host]`, stored in flash key `ntp`.
- Web panel: "Sync now" button, last sync time and source.
- Host simulator `sim/`, test suite, `tools/test.sh`, `tools/coverage.py`, `tools/screenshots.sh`.
- `tools/setup-arduino.sh`, `tools/build.sh` (application image and merged image per board).
- GitHub Actions: CI, wiki publishing, release on tags.
- `tools/site.py` and a GitHub Pages deployment in the Docs workflow: the wiki pages rendered as HTML.

### Changed

- NTP replies are validated: mode 4, leap indicator not 3, stratum 1 to 15, origin timestamp equals the request's
  transmit timestamp. NTP era 1 (after 2036-02-07) is decoded.
- NTP sync interval is per board: 1 h on the ES3C28P, 6 h on the SuperMini build.
- Clock drift is learned only between two NTP syncs, not from HTTP or phone time.
- Alarms ring up to 600 s late (was 120 s) when the CPU was busy or asleep at the alarm time.
- State-changing web requests need the header `X-Sulphon: 1`. Methods other than GET get status 405.
- The web server accepts 64 query parameters (was 40) and answers 400 above that.
- Console `pin` drives only the board's output pins. Console `factory` also erases Wi-Fi credentials and diagnostics.
- The calendar shows the ISO 8601 week number.
- A critical battery level shortens the screen timeout without overwriting the saved setting.
- The TFT_eSPI setup is passed by the build script; the library folder is not modified.
- Runtime state layout changed (`RT_MAGIC`): state kept across a reset by an older build is discarded once.

### Fixed

- HTTP `Date` fallback: the header was never parsed, and the result was treated as NTP seconds (1900 epoch).
- Only the earliest alarm was checked: a second alarm within 2 minutes of the first was delayed or lost.
- Saving the alarm form in the web panel made an alarm that had rung in the last 2 minutes ring again.
- The alarm form's last fields were dropped (47 parameters sent, 40 accepted).
- Stopping a timer tone cleared a snoozed alarm. A timer ending during an alarm was dropped.
- The hourly chime during sleep stopped an alarm tone that started in the same wake-up.
- A skipped wake light made the sleep loop wake every second until the alarm.
- "Find my clock" restarted by itself 24.8 days after use; other one-shot deadlines repeated after 49.7 days.
- Time zone offsets were computed by changing the process `TZ` variable while the network task read local time.
  A changed time zone took up to 300 s to reach sunrise and chime calculations.
- Sky page and Day face: wrong sun position when sunset falls after local midnight; `00:-1` on days without sunset.
- `/settime` accepted negative and out-of-range values. Partial location input set longitude to 0.
- `WiFi.BSSID()` returning null crashed the reconnect cache and the Wi-Fi scope.
- Power page: integer overflow in the awake/sleep bar after 578 days of counted time.
- Settings: out-of-range `timeoutIdx` and zero focus lengths from flash were used unchecked.
- A setting changed while settings were being written to flash was not saved.
- Builder face: float precision loss in star twinkle and bird wing phase after days of uptime.
- Unused variable and unused functions that failed the build with `--warnings all`.

### ES3C28P, found by desk review of the hardware code (not verified on a board)

- `USE_FSPI_PORT` is not defined: with core 2.0.12 it made TFT_eSPI write to SPI3 while the pins are on SPI2.
- The WS2812 pin stays with the RMT driver across sleep.
- Deep-sleep wake pins get RTC pull-ups; the touch controller is not reset on a wake from deep sleep and is put in
  level-interrupt mode before sleep.
- ES8311: analog bias and reference registers (0x10, 0x11, 0x45) are written; the codec is powered down when idle.
- The amplifier enable pin is driven HIGH (off) from boot.
- The build stops if PSRAM is not enabled.

## v13 "Builder" (import)

- Source of Sulphon OS v13 "Builder" by Ishaan (Sulphon), imported unchanged from the release archive
  `Sulphon_v13_release.zip`. The prebuilt firmware images of the archive are not part of the repository.
- The original firmware already synchronises with NTP servers (`pool.ntp.org`, `time.google.com`,
  `time.cloudflare.com`, `time.nist.gov`) every 6 h.
