// ─────────────────────────────────────────────────────────────────────────────
//  TFT_eSPI setup for Sulphon OS on the LCDWIKI ES3C28P
//  ESP32-S3 + ILI9341V IPS 240x320, 4-wire SPI
//  Arduino IDE: copy this file OVER  Documents/Arduino/libraries/TFT_eSPI/User_Setup.h
//  Command line: tools/build.sh passes it to the compiler, the library stays untouched.
// ─────────────────────────────────────────────────────────────────────────────
#define USER_SETUP_INFO "Sulphon OS ES3C28P"

#define ILI9341_2_DRIVER         // alternative ILI9341 init sequence, used for the ILI9341V
#define TFT_WIDTH  240
#define TFT_HEIGHT 320
#define TFT_INVERSION_ON         // IPS panel: colours are inverted without it
// #define TFT_RGB_ORDER TFT_RGB // uncomment if red and blue look swapped

#define TFT_MISO 13
#define TFT_MOSI 11
#define TFT_SCLK 12
#define TFT_CS   10
#define TFT_DC   46
#define TFT_RST  -1              // panel reset is wired to the chip's EN line
// !! Do NOT define TFT_BL — Sulphon drives the backlight itself (GPIO45 PWM)

// USE_FSPI_PORT stays undefined: on core 2.0.12 it makes TFT_eSPI write to the SPI3 registers while the pins are
// routed to SPI2, and nothing reaches the panel. The default port is SPI2.

#define LOAD_GLCD
#define LOAD_FONT2
#define LOAD_FONT4
#define LOAD_FONT6
#define LOAD_FONT7
#define LOAD_FONT8
#define LOAD_GFXFF               // FreeSans 24 pt replaces font 4 at this resolution

#define SPI_FREQUENCY       40000000
#define SPI_READ_FREQUENCY   6000000
