# Build and flash

## Versions

| Component | Version |
|---|---|
| ESP32 Arduino core | 2.0.12 (3.x is not supported) |
| TFT_eSPI | 2.5.43 |
| WiFiManager | 2.0.17 |
| ArduinoJson | 7.4.3 |

## Commands

```bash
tools/setup-arduino.sh           # core and libraries, needs arduino-cli on PATH
tools/build.sh c3                # ESP32-C3 SuperMini build
tools/build.sh es3c28p           # LCDWIKI ES3C28P
WARNINGS=all tools/build.sh c3   # as CI builds it
```

| Board | Fully qualified board name |
|---|---|
| c3 | `esp32:esp32:esp32c3:CDCOnBoot=cdc,PartitionScheme=huge_app` |
| es3c28p | `esp32:esp32:esp32s3:CDCOnBoot=cdc,FlashSize=16M,PSRAM=opi,PartitionScheme=app3M_fat9M_16MB` |

Both partition schemes give the application 3 MB. The application image is about 1.35 MB. Over-the-air update
through ArduinoOTA is available on the ES3C28P partition scheme; the `huge_app` scheme of the C3 build has no second
application slot.

## Images

| File | Flash offset | Content |
|---|---|---|
| `Sulphon-<board>-full.bin` | 0x0 | bootloader, partition table, boot selector, application |
| `Sulphon.ino.bin` | 0x10000 | application only; settings and Wi-Fi credentials stay |

```bash
esptool.py --chip esp32s3 --port /dev/ttyACM0 write_flash 0x0 Sulphon-es3c28p-full.bin
```

Release images are built with `OTA_PASSWORD` = `change-me`.

## Display setup

TFT_eSPI reads its pin and driver configuration from a header. `tools/build.sh` passes
`-DUSER_SETUP_LOADED -include Sulphon/User_Setup*.h` to the compiler. In the Arduino IDE the header is copied over
`TFT_eSPI/User_Setup.h` by hand. A mismatch between board and setup stops the build with an `#error`.
