// ─────────────────────────────────────────────────────────────────────────────
//  TFT_eSPI User_Setup.h for Sulphon OS v12
//  ESP32-C3 SuperMini + ST7735 1.8" 128x160 (same wiring as v10)
//  Copy this file OVER  Documents/Arduino/libraries/TFT_eSPI/User_Setup.h
// ─────────────────────────────────────────────────────────────────────────────
#define USER_SETUP_INFO "Sulphon OS v13"

#define ST7735_DRIVER
#define TFT_WIDTH  128
#define TFT_HEIGHT 160
#define ST7735_BLACKTAB          // edge garbage / offset? try ST7735_GREENTAB2 or ST7735_REDTAB
// #define TFT_RGB_ORDER TFT_BGR // uncomment if red and blue look swapped

#define TFT_MISO -1
#define TFT_MOSI  6
#define TFT_SCLK  4
#define TFT_CS    7
#define TFT_DC    2
#define TFT_RST  10
// !! Do NOT define TFT_BL — Sulphon drives the backlight itself (GPIO20 PWM)

#define LOAD_GLCD
#define LOAD_FONT2
#define LOAD_FONT4
#define LOAD_FONT6
#define LOAD_FONT7

#define SPI_FREQUENCY       20000000   // was 27 MHz - flaky white screens on this wiring; 20 MHz is v10's proven value
#define SPI_READ_FREQUENCY   6000000
