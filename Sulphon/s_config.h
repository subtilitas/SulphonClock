#pragma once
/* ═══════════════════════════════════════════════════════════════════════════
   s_config.h — everything you are likely to change lives in this file.
   Most of it can also be changed at runtime from the web panel.
   ═══════════════════════════════════════════════════════════════════════════ */

// ─── Location / time defaults (editable in the web panel) ───────────────────
#define DEFAULT_LAT     18.52f
#define DEFAULT_LON     73.86f
#define DEFAULT_TZ      "IST-5:30"          // POSIX TZ string
#define DEFAULT_CITY    "Pune"
#define HOSTNAME        "sulphon"           // http://sulphon.local
#define OTA_PASSWORD    "change-me"         // CHANGE THIS before flashing: anyone on your Wi-Fi who knows it can upload firmware
#define AP_NAME         "Sulphon-Setup"     // Wi-Fi setup hotspot

// ─── Internet time ──────────────────────────────────────────────────────────
// The clock has no battery-backed real-time clock: the time of day always comes from these servers (NTP, UDP port 123).
// They are asked in this order until one answers. DEFAULT_NTP can be changed at runtime (web panel, console "ntp <host>").
#define DEFAULT_NTP     "pool.ntp.org"
#define NTP_FALLBACK_1  "time.google.com"
#define NTP_FALLBACK_2  "time.cloudflare.com"
#define NTP_FALLBACK_3  "time.nist.gov"

// ─── Battery ────────────────────────────────────────────────────────────────
// Two 100 kΩ resistors in series from battery + to GND, midpoint to PIN_BATT
// (equal resistors -> divider of exactly 2.0).
// Fine-tune: BATT_DIVIDER *= (multimeter volts / volts shown on Power page)
#define BATT_DIVIDER        2.000f
#define BATT_CAPACITY_MAH   900
// Measured on the bench supply (battery terminals); used by the usage-based battery estimate.
#define I_AWAKE_MA          88.0f    // screen on, Wi-Fi off
#define I_SLEEP_MA           2.2f    // light sleep
#define I_WIFI_EXTRA_MA     75.0f    // extra while the radio is on

// ─── Board ──────────────────────────────────────────────────────────────────
// 1 = ESP32-C3 SuperMini + ST7735 160x128 + TTP223 pad + buzzer + RGB LED (the original build)
// 2 = LCDWIKI ES3C28P: ESP32-S3, ILI9341V 320x240, FT6336G touch screen, ES8311 audio codec, WS2812 LED
// Left undefined, the board follows the chip the sketch is compiled for.
#define BOARD_C3_SUPERMINI 1
#define BOARD_ES3C28P      2
#ifndef SULPHON_BOARD
  #include <sdkconfig.h>
  #if defined(CONFIG_IDF_TARGET_ESP32S3)
    #define SULPHON_BOARD BOARD_ES3C28P
  #else
    #define SULPHON_BOARD BOARD_C3_SUPERMINI
  #endif
#endif

#if SULPHON_BOARD == BOARD_C3_SUPERMINI
// ─── Pins: ESP32-C3 SuperMini (see the wiring table in README.md) ────────────
#define BOARD_NAME "ESP32-C3"
#define PANEL_NAME "ST7735"
#define NW 160             // panel width and height in landscape
#define NH 128
#define PIN_BL     20      // TFT backlight
#define PIN_TOUCH   3      // TTP223 OUT - must be GPIO0..5 for deep-sleep wake
#define PIN_BUZZ    5      // passive buzzer
#define PIN_LR      0      // RGB red   (common-cathode LED)
#define PIN_LG     21      // RGB green
#define PIN_LB      8      // RGB blue  - shared with the SuperMini on-board blue LED
#define PIN_BATT    1      // divider midpoint -> ADC1_CH1
#define BL_PWM            0   // this backlight driver lights only on a steady HIGH: on/off, no dimming
#define HAS_TOUCHSCREEN   0   // one TTP223 pad
#define HAS_CODEC         0   // passive buzzer on LEDC
#define HAS_NEOPIXEL      0   // three LEDC channels
#define CPU_MHZ         160
#define CONSOLE_PIN_LIST PIN_BL, PIN_BUZZ, PIN_LR, PIN_LG, PIN_LB   // pins the console command "pin" may drive
#define NTP_EVERY_S   (6UL * 3600)   // battery build: the radio comes up only for this

#elif SULPHON_BOARD == BOARD_ES3C28P
// ─── Pins: LCDWIKI ES3C28P (fixed by the board, schematic "2.8-inch ESP32-S3 display module") ───
#define BOARD_NAME "ESP32-S3"
#define PANEL_NAME "ILI9341V"
#define NW 320
#define NH 240
#define PIN_BL     45      // backlight, N-MOSFET low side, HIGH = on, 5 kHz PWM
#define PIN_TP_SDA 16      // FT6336G touch controller and ES8311 codec share this I2C bus
#define PIN_TP_SCL 15
#define PIN_TP_RST 18      // LOW = reset
#define PIN_TP_INT 17      // LOW while a finger is down (wake source)
#define PIN_KEY     0      // BOOT key, LOW = pressed: works as a second pad
#define PIN_NEO    42      // WS2812 RGB LED
#define PIN_BATT    9      // 200 k / 200 k divider midpoint -> ADC1_CH8
#define PIN_AMP_EN  1      // speaker amplifier shutdown: LOW = on
#define PIN_I2S_MCK 4
#define PIN_I2S_BCK 5
#define PIN_I2S_WS  7
#define PIN_I2S_DO  8      // ESP32 -> codec
#define BL_PWM            1
#define HAS_TOUCHSCREEN   1
#define HAS_CODEC         1
#define HAS_NEOPIXEL      1
#define CPU_MHZ         240
#define CONSOLE_PIN_LIST PIN_BL, PIN_AMP_EN                          // pins the console command "pin" may drive
#define NTP_EVERY_S   (1UL * 3600)
// Display and touch orientation. The panel is used in landscape. If the picture is upside down set
// DISPLAY_ROTATION to 3. If a swipe to the left goes to the previous page, flip TOUCH_FLIP_X.
#define DISPLAY_ROTATION  1
#define TOUCH_FLIP_X      0
#define SWIPE_MIN_PX     60      // horizontal travel that counts as a swipe (of 320)
#define SPEAKER_VOLUME  0xBF     // ES8311 DAC volume register: 0xBF = 0 dB, 0.5 dB per step
#else
  #error "SULPHON_BOARD: unknown board"
#endif
#ifndef DISPLAY_ROTATION
  #define DISPLAY_ROTATION 1
#endif

// ─── Hardware behaviour ─────────────────────────────────────────────────────
// The SuperMini's blue LED sits between 3V3 and GPIO8 (lit when GPIO8 = LOW).
// Normal PWM therefore lights it during every LOW phase, and v10 even HELD the
// pin LOW in deep sleep -> permanent blue glow + drain.
// With BLUE_TRISTATE 1 the blue channel never drives LOW: a 20 kHz sigma-delta
// toggles the pin between HIGH and FLOATING, so the on-board LED stays dark
// and the pin floats in every sleep mode.
#define BLUE_TRISTATE        1
#define LED_ACTIVE_LOW       0     // 0 = common cathode
// 1 = only the green channel of your RGB LED works (e.g. a dead red or blue die):
// every colour becomes green brightness, and states that used colour use their own blink pattern instead.
#define LED_GREEN_ONLY       0

// Fast display resume: the ST7735 is put to sleep (SLPIN) instead of being
// re-initialised. RST and CS are held HIGH through deep sleep, so on wake only
// SLPOUT is needed (~120 ms instead of ~800 ms of TFT_eSPI init).
// Requires the panel VCC to stay powered (3V3 rail). If the screen ever shows
// garbage after waking, hold the pad for 5 s (repairs it) or set this to 0.
#define FAST_DISPLAY_RESUME  0   // 0 = full panel init after deep sleep (fast resume left a white screen)

#define SERIAL_CONSOLE       1     // type "help" in the Serial Monitor @115200
#define FW_VERSION          "13.0"
