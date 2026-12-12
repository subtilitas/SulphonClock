# Simulator and tests

`sim/` builds the sketch as a Linux program. The firmware sources are compiled unchanged.

| Real | In the simulator |
|---|---|
| TFT_eSPI, ArduinoJson, Arduino `String` / `Print` / `Stream` | the real sources |
| SPI bus | bytes feed a display controller model (column, row, memory write) with a frame buffer |
| Time | virtual; advances by delays, bus traffic and 10 ms per display update |
| Touch pad, FT6336G, BOOT key | scripted pin levels and I2C register model |
| ES8311, I2S | register log, frame counter |
| Wi-Fi, DNS, UDP, TCP, HTTP | scripted replies; the Wi-Fi task function is recorded and not run |
| Flash storage | in-memory map |
| Light sleep | advances virtual time; optional pin wake |

Each test runs in its own process. `sim/tests.h` holds the tests, `sim/main.cpp` the helpers.

```bash
tools/test.sh                  # all tests, both boards
tools/test.sh "ntp"            # tests whose name contains "ntp"
SANITIZE=1 tools/test.sh       # AddressSanitizer + UndefinedBehaviorSanitizer
tools/coverage.py              # line coverage table
tools/coverage.py --write      # update the block in README.md
tools/coverage.py --check      # exit 1 on drift above 1 percentage point per row
tools/wiki.sh out/wiki         # wiki pages plus screenshots
tools/site.py out/wiki out/site  # the same as an HTML site
```

Requirements: `make`, `g++` with C++17, `gcov`, the Arduino core and libraries from `tools/setup-arduino.sh`.
The build uses `-no-pie`: TFT_eSPI stores font table addresses in 32-bit words.

Covered: time zone offsets (cross-checked against the C library), ISO week numbers, NTP validation and server order,
HTTP time fallback, web request guard and parameter handling, alarms, timer, scheduler, gestures, swipes, sleep and
wake, settings storage, console commands, QR matrix, rendering of every page, face and theme.

Not covered: the Wi-Fi task loop, weather parsing, the Wi-Fi scope, over-the-air update, deep sleep, real timing.
