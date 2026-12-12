# Sulphon OS v13 "Builder"

Firmware for a small desk clock built around the ESP32-C3 SuperMini and a 1.8" TFT.
A tiny pixel worker lives inside the clock and rebuilds the time by hand, every minute.

Made by Ishaan (Sulphon). MIT licensed.

## What's new in v13

- **Builder clock face** (Settings > Clock face > Builder). The digits are loose bars. Every minute the worker pulls
  out the bars that have to change, carries them across, fetches spares from his crate and throws leftovers back.
  Between minutes he wanders, sits on a digit, leans, polishes, flies a kite. He sleeps at night and waves when you tap.
  - Real sun or moon (with its phase) on an arc above the digits.
  - Real weather lands on the bars: rain splashes, snow piles up, storms flash. He holds an umbrella in the rain and
    shivers in the cold.
  - Birds perch on the digits and on his hat, plus clouds, stars, a paper plane, confetti and fireworks on the hour.
  - After the screen sleeps he rebuilds from the old time instead of snapping to the new one.
- **Buddy** (Settings > Buddy, on by default): a half-size worker stands on the page dots of every page and hops along
  when you change page. He jogs while the stopwatch runs and checks his watch during a timer.
- **Errands**: when you change something, Buddy leaps off his dot and punches or stomps the control, and the change
  happens on impact (settings, alarms, timer, stopwatch, focus, power, weather).
- **Settings > Demo**: nine scenes in a loop, keeps the clock awake. Handy for filming or showing it off.
- Frame cap raised to 10 ms: the Builder face runs at about 80-90 fps.

Everything from v12 is still here: twelve clock faces (Neon, Analog, Orbit, Retro, Rings, Words, Matrix, Window, Sand,
Life, Day, Builder), four alarms with a wake-up light, focus timer, countdown, stopwatch, weather and air quality,
sun and moon, world clocks, calendar, breathing guide, a small game, battery gauge with a usage-based estimate, the Wi-Fi
scope page and the phone web panel (live screen mirror, draw on your clock).

## Hardware

| Part | Pin |
|---|---|
| TFT MOSI / SCLK / CS / DC / RST | GPIO 6 / 4 / 7 / 2 / 10 |
| TFT backlight | GPIO 20 |
| TTP223 touch output | GPIO 3 |
| Buzzer | GPIO 5 |
| RGB LED red / green / blue | GPIO 0 / 21 / 8 |
| Battery voltage (2:1 divider) | GPIO 1 |

![Wiring diagram](docs/wiring.svg)

The picture is a schematic-style drawing, not the board layout. The power path (charger, cell, regulator) and the LED
resistor values depend on your build, so those parts are dashed: check them against your own build.
A single Li-ion cell (900 mAh) powers it.

## Before you flash: settings to change

Open `Sulphon/s_config.h`:

- **`OTA_PASSWORD`**: set your own. Anyone on your Wi-Fi who knows it can upload firmware to the clock.
- `DEFAULT_LAT` / `DEFAULT_LON` / `DEFAULT_TZ` / `DEFAULT_CITY`: your city (you can also change it later in the web panel).
- `LED_GREEN_ONLY`: set to `1` if only the green channel of your RGB LED works.
- `BATT_DIVIDER`: fine-tune with a multimeter if the battery reading is off.

Your Wi-Fi name and password are **not** in the code. You enter them on the clock (Settings > Wi-Fi setup shows a QR
code for its own hotspot) and they are saved only in the clock's flash.

## Build and flash

You need the ESP32 Arduino core **2.0.12** and these libraries: TFT_eSPI, WiFiManager, ArduinoJson.
(Core 3.x changes the display timing; stay on 2.0.12.)

1. Copy `Sulphon/User_Setup.h` over `Arduino/libraries/TFT_eSPI/User_Setup.h`.
2. Open `Sulphon/Sulphon.ino`. Board: ESP32C3 Dev Module, USB CDC On Boot: Enabled,
   **Partition Scheme: Huge APP (3MB No OTA)**. The default partition scheme is too small and the clock will not boot.
3. Upload.

Command line:

```
arduino-cli compile --fqbn "esp32:esp32:esp32c3:CDCOnBoot=cdc,PartitionScheme=huge_app" Sulphon
```

### Flash a ready-made image

`firmware/Sulphon_v13_full.bin` holds the bootloader, partition table and app (built with `OTA_PASSWORD` = `change-me`,
so build it yourself if you use OTA). With esptool:

```
esptool.py --chip esp32c3 --port COM5 write_flash 0x0 firmware/Sulphon_v13_full.bin
```

Use your own port. If the board does not show up, hold BOOT while plugging in USB.
To update without touching saved settings and Wi-Fi, flash only the app: `write_flash 0x10000 firmware/Sulphon_v13_app.bin`.

## Using it

- One touch pad. Taps and a long press do different things on every page; the hint under the page name tells you.
  A long press moves to the next page. Hold 5 s to repair the display and go home.
- Wake the clock by touching the pad. It sleeps again after the "Screen off" time (light sleep, about 2 mA).
- Web panel: Settings > Web panel shows a QR code. Open it on a phone on the same Wi-Fi. It closes by itself after
  10 minutes. It has no login, so only open it on a network you trust.
- Serial console at 115200 baud: type `help`. Builder extras: `bd rain|snow|storm|clear|auto`, `bd fire`, `bd kite`,
  `bd time 19:59:40` / `bd time off`, `bd demo on|off`, `buddy on|off`, `slowmo <n>`.

## Notes and limits

- Phones sometimes refuse to open the panel when the router isolates clients or mobile data takes over.
  Turn mobile data off and make sure the phone is on the same Wi-Fi.
- The battery estimate gets better after a day of normal use.
- Opening the serial port can restart the board (ESP32-C3 USB behaviour).

## Licence and credits

MIT, see `LICENSE`. Libraries and the weather service keep their own licences, see `THIRD-PARTY-NOTICES.md`.
Weather data by [Open-Meteo.com](https://open-meteo.com/) (CC BY 4.0).
