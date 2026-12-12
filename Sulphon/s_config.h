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

// ─── Pins (see the wiring table in README.md) ────────────────────────────────────
#define PIN_BL     20      // TFT backlight (PWM)
#define PIN_TOUCH   3      // TTP223 OUT - must be GPIO0..5 for deep-sleep wake
#define PIN_BUZZ    5      // passive buzzer
#define PIN_LR      0      // RGB red   (common-cathode LED)
#define PIN_LG     21      // RGB green
#define PIN_LB      8      // RGB blue  - shared with the SuperMini on-board blue LED
#define PIN_BATT    1      // divider midpoint -> ADC1_CH1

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
