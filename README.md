# Sulphon OS v13 "Builder"

Firmware for a desk clock on an ESP32 with a colour display. The clock takes its time from a Network Time Protocol
(NTP) server over Wi-Fi. A pixel worker rebuilds the digits every minute on the Builder face.

Original firmware by Ishaan (Sulphon), MIT licensed. The ES3C28P port, the time-server setting, the host test suite and
the continuous integration (CI) setup are by Julian Wingert. See [Licence and credits](#licence-and-credits).

## Boards

| | ESP32-C3 SuperMini build | LCDWIKI ES3C28P |
|---|---|---|
| Processor | ESP32-C3, 160 MHz | ESP32-S3 (16 MB flash, 8 MB PSRAM), 240 MHz |
| Display | ST7735, 160 x 128, SPI 20 MHz | ILI9341V, 320 x 240, SPI 40 MHz |
| Input | one TTP223 touch pad | FT6336G touch screen (I2C 0x38) and the BOOT key |
| Sound | passive buzzer | ES8311 codec (I2C 0x18) and speaker amplifier |
| Light | RGB LED on three pins | one WS2812 LED |
| Backlight | on / off | pulse-width modulation, 5 levels |
| NTP sync interval | 6 h | 1 h |
| Status | original hardware of the firmware | compiles and passes the host tests; **not run on a real board** |

| ES3C28P, Neon face | ES3C28P, Builder face | ES3C28P, Alarms page |
|---|---|---|
| ![Neon face](docs/screens/es3c28p-neon.png) | ![Builder face](docs/screens/es3c28p-builder.png) | ![Alarms page](docs/screens/es3c28p-alarms.png) |

The images are rendered by the host simulator (see [Tests](#tests)), not photographed.

The board is selected in `Sulphon/s_config.h` (`SULPHON_BOARD`). Left undefined, it follows the chip the sketch is
compiled for: ESP32-S3 selects the ES3C28P, everything else the SuperMini build.

## Features

- Twelve clock faces: Neon, Analog, Orbit, Retro, Rings, Words, Matrix, Window, Sand, Life, Day, Builder.
- Sixteen pages: clock, weather and air quality, sun and moon, focus timer, countdown, stopwatch, four alarms with a
  wake-up light, world clocks, calendar, breathing guide, a game, battery gauge, system page, settings, about, Wi-Fi scope.
- Web panel at `http://sulphon.local`: settings, alarms, time server, live screen mirror, drawing on the clock.
- Serial console at 115200 baud.
- Light sleep after the "Screen off" time (10 s to 60 s, or never). Deep sleep is disabled by default and has no menu entry.

## Internet time

The clock has no battery-backed real-time clock. After power-on it shows `--:--` until the first sync.

- Protocol: SNTP version 4 over UDP port 123. A reply is accepted only if it is a server reply (mode 4) from a
  synchronised server (leap indicator not 3, stratum 1 to 15) and echoes the transmit timestamp of the request.
- Server order: the configured server, then `time.google.com`, `time.cloudflare.com`, `time.nist.gov`. Each gets 2.5 s.
- Default server: `pool.ntp.org` (`DEFAULT_NTP` in `s_config.h`).
- Change it at runtime: web panel > Internet time, or console `ntp <host>`. The name is stored in flash.
  Host names and IPv4 addresses are accepted, up to 47 characters. IPv6 literals are not supported.
- If no NTP server answers, the `Date` header of an HTTP reply from `api.open-meteo.com` sets the clock with 1 s resolution.
- Sync interval: 1 h (ES3C28P) or 6 h (SuperMini), `NTP_EVERY_S`. With Wi-Fi mode "Off" the clock never syncs.
- Between syncs the clock runs on the chip's timers. During sleep the firmware applies a drift correction that it
  learns from two consecutive NTP syncs with at least 30 minutes of sleep between them.
- Time zone: POSIX TZ string, for example `CET-1CEST,M3.5.0,M10.5.0/3`. Set by picking a city in the web panel.

## Hardware: ES3C28P

All pins are fixed by the board. Source: LCDWIKI schematic "2.8inch ESP32-S3 Display".

| Function | GPIO |
|---|---|
| Display SCK / MOSI / MISO / CS / DC | 12 / 11 / 13 / 10 / 46 |
| Display reset | tied to the chip's EN pin |
| Backlight (HIGH = on) | 45 |
| Touch SDA / SCL / RST / INT | 16 / 15 / 18 / 17 |
| Codec I2C | shared with touch (16 / 15) |
| Codec I2S MCLK / BCLK / LRCK / data to codec | 4 / 5 / 7 / 8 |
| Amplifier enable (LOW = on) | 1 |
| WS2812 LED | 42 |
| Battery voltage (2:1 divider) | 9 |
| BOOT key | 0 |

Not used by the firmware: microphone (I2S data in, GPIO 6) and the SD card slot.

## Hardware: ESP32-C3 SuperMini build

| Part | GPIO |
|---|---|
| TFT MOSI / SCLK / CS / DC / RST | 6 / 4 / 7 / 2 / 10 |
| TFT backlight | 20 |
| TTP223 touch output | 3 |
| Buzzer | 5 |
| RGB LED red / green / blue | 0 / 21 / 8 |
| Battery voltage (2:1 divider) | 1 |

![Wiring diagram](docs/wiring.svg)

The drawing is a schematic, not the board layout. The power path (charger, cell, regulator) and the LED resistor
values depend on the build and are drawn dashed. A single 900 mAh Li-ion cell powers it.

## Settings to change before flashing

In `Sulphon/s_config.h`:

- `OTA_PASSWORD`: the default is `change-me`. Anyone on the same Wi-Fi who knows it can upload firmware.
- `DEFAULT_LAT`, `DEFAULT_LON`, `DEFAULT_TZ`, `DEFAULT_CITY`: location and time zone. Also editable in the web panel.
- `DEFAULT_NTP`: time server. Also editable in the web panel.
- `BATT_DIVIDER`: battery voltage scale, default 2.000.
- ES3C28P only: `DISPLAY_ROTATION` (1 or 3, landscape), `TOUCH_FLIP_X`, `SPEAKER_VOLUME` (codec register 0x32, 0x00 to 0xFF).

The Wi-Fi name and password are not in the code. Settings > Wi-Fi setup opens a hotspot named `Sulphon-Setup` and shows
its QR code. The credentials are stored in the clock's flash.

## Build and flash

Requirements: `arduino-cli`, ESP32 Arduino core 2.0.12, TFT_eSPI 2.5.43, WiFiManager 2.0.17, ArduinoJson 7.4.3.
Core 3.x is not supported.

```bash
tools/setup-arduino.sh          # installs the core and the libraries
tools/build.sh c3               # or: tools/build.sh es3c28p
```

Output in `build/<board>/`: `Sulphon.ino.bin` (application) and `Sulphon-<board>-full.bin` (bootloader, partition table
and application). The build passes the display setup (`Sulphon/User_Setup.h` or `Sulphon/User_Setup_ES3C28P.h`) to
TFT_eSPI on the compiler command line. The installed library is not modified.

Flash an empty board (replace the port):

```bash
esptool.py --chip esp32s3 --port COM5 write_flash 0x0 build/es3c28p/Sulphon-es3c28p-full.bin
esptool.py --chip esp32c3 --port COM5 write_flash 0x0 build/c3/Sulphon-c3-full.bin
```

Update and keep settings and Wi-Fi credentials: `write_flash 0x10000 build/<board>/Sulphon.ino.bin`.
If the board does not appear as a serial port, hold BOOT while plugging in USB.

Arduino IDE instead of `arduino-cli`:

| | SuperMini | ES3C28P |
|---|---|---|
| Board | ESP32C3 Dev Module | ESP32S3 Dev Module |
| USB CDC On Boot | Enabled | Enabled |
| Flash Size | default | 16MB |
| PSRAM | n/a | OPI PSRAM (required; the build stops without it) |
| Partition Scheme | Huge APP (3MB No OTA) | 16M Flash (3MB APP/9.9MB FATFS) |
| TFT_eSPI setup | copy `Sulphon/User_Setup.h` over `TFT_eSPI/User_Setup.h` | copy `Sulphon/User_Setup_ES3C28P.h` over `TFT_eSPI/User_Setup.h` |

The sketch stops the build with an error if TFT_eSPI is not using the setup of the selected board.

## Using it

| Gesture | Action |
|---|---|
| Tap, double tap, triple tap | page-specific; the hint line under the page name lists them |
| Hold 0.45 s to 1.1 s | next page |
| Hold 1.1 s to 4.5 s | previous page |
| Hold 4.5 s or longer | re-initialise the display, go to the clock |
| ES3C28P: swipe left / right by 60 px or more within 0.8 s | next / previous page |

On the ES3C28P the whole screen is one pad; the touch position is not used apart from swipes. The BOOT key acts as a
second pad. Any touch wakes the clock from sleep; that touch triggers no action.

Web panel: Settings > Web panel shows a QR code. The panel closes after 10 minutes without use. It has no login.
Requests that change state need the header `X-Sulphon: 1`, which the panel's script sends; other web pages cannot
send it. Any device on the same network can still open the panel while it is open.

Serial console: type `help`. Commands include `status`, `ntp [host]`, `sync`, `alarm <1-4> <hh:mm> [on|off]`,
`wifi <ssid> <pass>`, `tz <posix>`, `loc <lat> <lon>`, `page <0-15>`, `face <0-11>`, `factory`.

## Tests

`sim/` compiles the unmodified sketch for Linux against a stand-in for the ESP32 platform. It uses the real TFT_eSPI
and ArduinoJson libraries, a model of the display controller, virtual time and scripted network replies.

```bash
tools/test.sh                   # both boards; SANITIZE=1 adds AddressSanitizer and UndefinedBehaviorSanitizer
tools/screenshots.sh out        # one PNG per page and face, both boards
tools/coverage.py --check       # fails if the table below differs from the measurement by more than 1 point
```

<!-- coverage:start -->

Line coverage of `Sulphon/` under the host test suite: **78 %** (18 files).

| File | Lines covered |
|---|---|
| `Sulphon.ino` | 89 % |
| `s_actions.h` | 80 % |
| `s_apps.h` | 80 % |
| `s_builder.h` | 80 % |
| `s_canvas.h` | 96 % |
| `s_compat.h` | 100 % |
| `s_console.h` | 76 % |
| `s_core.h` | 94 % |
| `s_faces.h` | 86 % |
| `s_gfx.h` | 82 % |
| `s_http.h` | 91 % |
| `s_hw.h` | 73 % |
| `s_net.h` | 65 % |
| `s_pages.h` | 77 % |
| `s_power.h` | 68 % |
| `s_qr.h` | 100 % |
| `s_radar.h` | 13 % |
| `s_touch.h` | 99 % |

<!-- coverage:end -->

The simulator does not cover: radio behaviour, the Wi-Fi task's timing, real sleep currents, audio output, and the
display and touch controllers' electrical behaviour.

## Documentation

`docs/wiki/` holds the documentation sources. The Docs workflow adds simulator screenshots of every page and face and
publishes the result to the repository's GitHub wiki and, as HTML, to its GitHub Pages site.

```bash
tools/wiki.sh out/wiki                  # assemble the pages and screenshots
tools/site.py out/wiki out/site         # render HTML; needs the Python package "markdown"
```

## Limits

- ES3C28P: not run on hardware. Untested on the real board: display colour inversion and rotation, touch axis
  orientation, codec register sequence and volume, backlight polarity, deep-sleep wake, battery reading.
- ES3C28P: light-sleep and deep-sleep currents are not measured. The battery estimate uses the currents measured on
  the SuperMini build (88 mA awake, 2.2 mA light sleep).
- The ILI9341V has no reset line of its own; the firmware uses the software reset command.
- Web panel: no authentication and no TLS.
- Opening the serial port can restart the board (USB serial behaviour of the ESP32-C3 and ESP32-S3).
- Phones may fail to reach `sulphon.local` when the router isolates clients or mobile data is active.

## Licence and credits

MIT, see `LICENSE`.

- Sulphon OS v13 "Builder": Ishaan (Sulphon). All clock faces, pages, the Builder worker, the web panel and the power
  management are their work.
- ES3C28P port, configurable time server, host simulator, tests, CI: Julian Wingert.

Libraries and the weather service keep their own licences, see `THIRD-PARTY-NOTICES.md`.
Weather data by [Open-Meteo.com](https://open-meteo.com/) (CC BY 4.0).
