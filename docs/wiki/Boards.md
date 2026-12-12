# Boards

`SULPHON_BOARD` in `Sulphon/s_config.h` selects the board. Undefined, it follows the chip: ESP32-S3 selects
`BOARD_ES3C28P` (2), every other chip `BOARD_C3_SUPERMINI` (1).

## LCDWIKI ES3C28P

ESP32-S3 with 16 MB flash and 8 MB PSRAM, 2.8 inch ILI9341V panel (240 x 320, used in landscape as 320 x 240).

| Function | GPIO | Note |
|---|---|---|
| Display SCK / MOSI / MISO | 12 / 11 / 13 | SPI, 40 MHz write clock |
| Display CS / DC | 10 / 46 | |
| Display reset | none | wired to the chip's EN pin; the firmware sends the software reset command |
| Backlight | 45 | HIGH = on, 5 kHz pulse-width modulation, 5 brightness levels |
| Touch SDA / SCL | 16 / 15 | I2C, FT6336G at 0x38, polled every 8 ms |
| Touch RST / INT | 18 / 17 | INT is LOW while a finger is down; wake source for sleep |
| Codec | 16 / 15 | ES8311 at 0x18 on the same I2C bus |
| I2S MCLK / BCLK / LRCK / DOUT | 4 / 5 / 7 / 8 | 32 kHz, 16 bit, MCLK 8.192 MHz |
| Amplifier enable | 1 | LOW = on; switched off 3 s after the last tone |
| WS2812 LED | 42 | |
| Battery voltage | 9 | 2:1 divider |
| BOOT key | 0 | second pad; LOW = pressed |

Unused: microphone data (GPIO 6), SD card (GPIO 38 to 41, 47, 48).

Rendering: the pages are laid out for 160 x 128. `s_canvas.h` maps that layout to the panel: x positions times 2,
y positions times 1.875, round shapes and line widths times 1.875. Text uses the next larger font: 8 px to 16 px,
16 px to 26 px, 26 px to FreeSans 24 pt, 48 px to 75 px. Code that writes pixels directly (Builder face, Life face,
glow effects, screen mirror) works at 320 x 240.

Tones: a task writes a square wave to the codec. Frequency and volume follow the same tone tables as the buzzer build.

## ESP32-C3 SuperMini build

| Part | GPIO |
|---|---|
| ST7735 MOSI / SCLK / CS / DC / RST | 6 / 4 / 7 / 2 / 10 |
| Backlight | 20 (on / off) |
| TTP223 touch pad | 3 |
| Passive buzzer | 5 |
| RGB LED red / green / blue | 0 / 21 / 8 |
| Battery voltage | 1 (2:1 divider) |

Measured by the original author on this build: 88 mA awake with the screen on, 2.2 mA in light sleep, 75 mA extra
with the radio on.

## Not measured

ES3C28P: current in any state, touch latency, audio level, frame rate on hardware.
