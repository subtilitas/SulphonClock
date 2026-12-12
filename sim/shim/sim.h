// Host stand-in for the ESP32 Arduino platform. Declares the subset of the platform API the sketch calls.
// Time is virtual: it advances only through delay(), vTaskDelay(), sleep calls and simAdvance().
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#include <math.h>
#include <time.h>
#include <sys/time.h>
#include <algorithm>
#include <functional>
#include <map>
#include <string>
#include <vector>
#include "pgmspace.h"
#include "WString.h"
#include "Print.h"
#include "Stream.h"
#include "IPAddress.h"
#include "stdlib_noniso.h"

typedef bool boolean;
typedef uint8_t byte;
using std::max;
using std::min;
using std::abs;
using std::isnan;
using std::isinf;
using std::round;

#define PI 3.1415926535897932384626433832795
#define HALF_PI 1.5707963267948966192313216916398
#define TWO_PI 6.283185307179586476925286766559
#define DEG_TO_RAD 0.017453292519943295769236907684886
#define RAD_TO_DEG 57.295779513082320876798154814105
#define constrain(amt, low, high) ((amt) < (low) ? (low) : ((amt) > (high) ? (high) : (amt)))
#define HIGH 1
#define LOW 0
#define INPUT 0x01
#define OUTPUT 0x03
#define INPUT_PULLUP 0x05
#define INPUT_PULLDOWN 0x09
#define CHANGE 0x03
#define RISING 0x01
#define FALLING 0x02
#define MSBFIRST 1
#define LSBFIRST 0
#define IRAM_ATTR
#define RTC_DATA_ATTR
#define ARDUINO 10819
#define digitalPinToInterrupt(p) (p)
#define REG_WRITE(reg, v) simRegWrite((reg), (v))
#define bit(b) (1UL << (b))
#define digitalPinToBitMask(p) (1UL << (p))
#define digitalPinToPort(p) 0
#define portOutputRegister(p) ((volatile uint32_t*)nullptr)

// ── simulation control ──────────────────────────────────────────────────────
namespace sim {
extern int64_t monoUs;                 // monotonic clock, microseconds since boot
extern int64_t wallOffsetUs;           // wall clock = monoUs + wallOffsetUs
extern int pinLevel[64];
extern int pinMode_[64];
extern int battMilliVolts;             // value analogReadMilliVolts() returns
extern std::string serialOut, serialIn;
extern bool serialEcho;
extern bool restartRequested, deepSleepRequested;
extern bool wifiAvailable;             // WiFi.begin() connects when true
extern std::map<std::string, std::string> httpResponses;   // URL prefix -> body
extern std::vector<uint8_t> udpReply;  // next UDP reply (NTP)
extern std::function<std::vector<uint8_t>(const std::string& host, const std::vector<uint8_t>& request)> udpHandler;   // builds the reply from the request; empty reply = none
extern std::string tcpReply;           // bytes a WiFiClient reads after connect() (HTTP Date fallback)
extern std::vector<std::string> dnsLog; // host names resolved, in order
extern std::string lastHost;
extern int sleepWakePinAfterMs;        // light sleep: >= 0 raises the wake pin after this many ms
extern std::function<void()> onPinWake; // called at that moment (a test presses the pad here)
extern int wakePin, wakeLevel;
extern uint32_t rngState;
void advance(int64_t us);
void setWallClock(time_t epoch);
void reset();
void (*isrFor(int pin))();
void setPin(int pin, int level);       // also runs an attached CHANGE interrupt
}
void simRegWrite(uint32_t reg, uint32_t v);

// ── Arduino core ────────────────────────────────────────────────────────────
uint32_t millis();
uint32_t micros();
void delay(uint32_t ms);
void delayMicroseconds(uint32_t us);
void yield();
void pinMode(uint8_t pin, uint8_t mode);
void digitalWrite(uint8_t pin, uint8_t v);
int digitalRead(uint8_t pin);
uint16_t analogRead(uint8_t pin);
uint32_t analogReadMilliVolts(uint8_t pin);
enum adc_attenuation_t { ADC_0db, ADC_2_5db, ADC_6db, ADC_11db };
void analogSetAttenuation(adc_attenuation_t a);
void attachInterrupt(uint8_t pin, void (*fn)(), int mode);
void detachInterrupt(uint8_t pin);
long random(long howbig);
long random(long howsmall, long howbig);
void randomSeed(unsigned long seed);
long map(long x, long in_min, long in_max, long out_min, long out_max);
uint32_t esp_random();
void esp_fill_random(void* buf, size_t len);
bool setCpuFrequencyMhz(uint32_t mhz);
uint32_t getCpuFrequencyMhz();
float temperatureRead();
bool psramFound();

void ledcSetup(uint8_t ch, uint32_t freq, uint8_t bits);
void ledcAttachPin(uint8_t pin, uint8_t ch);
void ledcDetachPin(uint8_t pin);
void ledcWrite(uint8_t ch, uint32_t duty);
uint32_t ledcChangeFrequency(uint8_t ch, uint32_t freq, uint8_t bits);
void neopixelWrite(uint8_t pin, uint8_t r, uint8_t g, uint8_t b);
namespace sim { extern uint32_t ledcDuty[16]; extern uint32_t ledcFreq[16]; extern uint8_t neo[3]; }

struct hw_timer_t { void (*isr)(); };
hw_timer_t* timerBegin(uint8_t num, uint16_t div, bool up);
void timerAttachInterrupt(hw_timer_t* t, void (*fn)(), bool edge);
void timerAlarmWrite(hw_timer_t* t, uint64_t v, bool reload);
void timerAlarmEnable(hw_timer_t* t);
void timerAlarmDisable(hw_timer_t* t);
void timerEnd(hw_timer_t* t);

class HWCDC : public Stream {
 public:
  void begin(unsigned long) {}
  void setTxTimeoutMs(uint32_t) {}
  size_t write(uint8_t c) override;
  size_t write(const uint8_t* b, size_t n) override;
  int available() override;
  int read() override;
  int peek() override;
  void flush() override {}
  size_t printf(const char* fmt, ...) __attribute__((format(printf, 2, 3)));
  operator bool() const { return true; }
};
extern HWCDC Serial;

class EspClass {
 public:
  uint32_t getFreeHeap() { return 200000; }
  uint32_t getMinFreeHeap() { return 150000; }
  uint32_t getFreePsram() { return 8000000; }
  void restart();
};
extern EspClass ESP;

// ── FreeRTOS ────────────────────────────────────────────────────────────────
typedef int portMUX_TYPE;
#define portMUX_INITIALIZER_UNLOCKED 0
#define taskENTER_CRITICAL(m) ((void)(m))
#define taskEXIT_CRITICAL(m) ((void)(m))
#define portENTER_CRITICAL(m) ((void)(m))
#define portEXIT_CRITICAL(m) ((void)(m))
#define pdMS_TO_TICKS(ms) (ms)
#define portMAX_DELAY 0xFFFFFFFFu
typedef void* TaskHandle_t;
typedef int BaseType_t;
void vTaskDelay(uint32_t ms);
int xTaskCreate(void (*fn)(void*), const char* name, uint32_t stack, void* arg, int prio, TaskHandle_t* h);
namespace sim { extern void (*netTaskFn)(void*); }

// ── ESP-IDF ─────────────────────────────────────────────────────────────────
typedef int esp_err_t;
#define ESP_OK 0
#define ESP_FAIL -1
typedef int gpio_num_t;
int64_t esp_timer_get_time();
enum esp_sleep_wakeup_cause_t { ESP_SLEEP_WAKEUP_UNDEFINED, ESP_SLEEP_WAKEUP_ALL, ESP_SLEEP_WAKEUP_EXT0, ESP_SLEEP_WAKEUP_EXT1,
                                ESP_SLEEP_WAKEUP_TIMER, ESP_SLEEP_WAKEUP_TOUCHPAD, ESP_SLEEP_WAKEUP_ULP, ESP_SLEEP_WAKEUP_GPIO };
enum esp_reset_reason_t { ESP_RST_UNKNOWN, ESP_RST_POWERON };
enum esp_deepsleep_gpio_wake_up_mode_t { ESP_GPIO_WAKEUP_GPIO_LOW, ESP_GPIO_WAKEUP_GPIO_HIGH };
enum gpio_int_type_t { GPIO_INTR_DISABLE, GPIO_INTR_POSEDGE, GPIO_INTR_NEGEDGE, GPIO_INTR_ANYEDGE, GPIO_INTR_LOW_LEVEL, GPIO_INTR_HIGH_LEVEL };
enum gpio_mode_t { GPIO_MODE_DISABLE, GPIO_MODE_INPUT, GPIO_MODE_OUTPUT };
enum gpio_pull_mode_t { GPIO_PULLUP_ONLY, GPIO_PULLDOWN_ONLY, GPIO_PULLUP_PULLDOWN, GPIO_FLOATING };
namespace sim { extern esp_sleep_wakeup_cause_t wakeCause; extern uint64_t sleepTimerUs; extern int lightSleeps; }
esp_sleep_wakeup_cause_t esp_sleep_get_wakeup_cause();
esp_reset_reason_t esp_reset_reason();
esp_err_t esp_sleep_enable_timer_wakeup(uint64_t us);
esp_err_t esp_sleep_enable_gpio_wakeup();
esp_err_t esp_sleep_enable_ext0_wakeup(gpio_num_t pin, int level);
esp_err_t esp_sleep_disable_wakeup_source(esp_sleep_wakeup_cause_t c);
esp_err_t esp_deep_sleep_enable_gpio_wakeup(uint64_t mask, esp_deepsleep_gpio_wake_up_mode_t m);
esp_err_t esp_light_sleep_start();
void esp_deep_sleep_start();
int gpio_get_level(gpio_num_t p);
esp_err_t gpio_hold_en(gpio_num_t p);
esp_err_t gpio_hold_dis(gpio_num_t p);
void gpio_deep_sleep_hold_en();
void gpio_deep_sleep_hold_dis();
esp_err_t gpio_wakeup_enable(gpio_num_t p, gpio_int_type_t t);
esp_err_t gpio_wakeup_disable(gpio_num_t p);
esp_err_t gpio_sleep_sel_en(gpio_num_t p);
esp_err_t gpio_sleep_sel_dis(gpio_num_t p);
esp_err_t gpio_sleep_set_direction(gpio_num_t p, gpio_mode_t m);
esp_err_t gpio_sleep_set_pull_mode(gpio_num_t p, gpio_pull_mode_t m);
void sntp_stop();
void esp_sntp_stop();
#define SOC_GPIO_SUPPORT_SLP_SWITCH 1
#define GPIO_ENABLE_W1TS_REG 0x24
#define GPIO_ENABLE_W1TC_REG 0x28

#define noInterrupts()
#define interrupts()
enum esp_sleep_ext1_wakeup_mode_t { ESP_EXT1_WAKEUP_ALL_LOW, ESP_EXT1_WAKEUP_ANY_HIGH };
esp_err_t esp_sleep_enable_ext1_wakeup(uint64_t mask, esp_sleep_ext1_wakeup_mode_t m);
enum esp_sleep_pd_domain_t { ESP_PD_DOMAIN_RTC_PERIPH };
enum esp_sleep_pd_option_t { ESP_PD_OPTION_OFF, ESP_PD_OPTION_ON, ESP_PD_OPTION_AUTO };
inline esp_err_t esp_sleep_pd_config(esp_sleep_pd_domain_t, esp_sleep_pd_option_t) { return ESP_OK; }
inline esp_err_t rtc_gpio_pullup_en(gpio_num_t) { return ESP_OK; }
inline esp_err_t rtc_gpio_pulldown_dis(gpio_num_t) { return ESP_OK; }

// ── I2C: FT6336G touch controller (0x38) and ES8311 codec (0x18) models ──────
namespace sim {
extern bool touchDown; extern int touchX, touchY;      // panel portrait coordinates, as the controller reports them
extern bool touchPresent;                              // false: the controller does not answer
extern uint8_t codecReg[256]; extern int codecWrites;
void touch(int landscapeX, int landscapeY);            // finger down at a landscape position (rotation 1)
void release();
}
class TwoWire {
  uint8_t addr = 0, reg = 0; std::vector<uint8_t> tx; uint8_t rx[16]; int rn = 0, ri = 0;
 public:
  bool begin(int = -1, int = -1, uint32_t = 0) { return true; }
  void setTimeOut(uint16_t) {}
  void beginTransmission(uint8_t a) { addr = a; tx.clear(); }
  size_t write(uint8_t b) { tx.push_back(b); return 1; }
  uint8_t endTransmission(bool = true);
  uint8_t requestFrom(uint8_t a, uint8_t n);
  int read() { return ri < rn ? rx[ri++] : -1; }
  int available() { return rn - ri; }
};
extern TwoWire Wire;

// ── I2S (legacy driver API of ESP-IDF 4.4) ──────────────────────────────────
enum i2s_port_t { I2S_NUM_0, I2S_NUM_1 };
enum i2s_mode_t { I2S_MODE_MASTER = 1, I2S_MODE_SLAVE = 2, I2S_MODE_TX = 4, I2S_MODE_RX = 8 };
enum i2s_bits_per_sample_t { I2S_BITS_PER_SAMPLE_16BIT = 16 };
enum i2s_channel_fmt_t { I2S_CHANNEL_FMT_RIGHT_LEFT };
enum i2s_comm_format_t { I2S_COMM_FORMAT_STAND_I2S = 1 };
enum i2s_mclk_multiple_t { I2S_MCLK_MULTIPLE_256 = 256 };
#define I2S_PIN_NO_CHANGE (-1)
struct i2s_config_t { i2s_mode_t mode; uint32_t sample_rate; i2s_bits_per_sample_t bits_per_sample; i2s_channel_fmt_t channel_format;
  i2s_comm_format_t communication_format; int intr_alloc_flags, dma_buf_count, dma_buf_len; bool use_apll, tx_desc_auto_clear; int fixed_mclk; i2s_mclk_multiple_t mclk_multiple; };
struct i2s_pin_config_t { int mck_io_num, bck_io_num, ws_io_num, data_out_num, data_in_num; };
namespace sim { extern bool i2sUp; extern uint64_t i2sFrames; extern void (*audioTaskFn)(void*); }
esp_err_t i2s_driver_install(i2s_port_t, const i2s_config_t*, int, void*);
esp_err_t i2s_driver_uninstall(i2s_port_t);
esp_err_t i2s_set_pin(i2s_port_t, const i2s_pin_config_t*);
esp_err_t i2s_write(i2s_port_t, const void* src, size_t n, size_t* written, uint32_t ticks);

// ── Preferences ─────────────────────────────────────────────────────────────
namespace sim { extern std::map<std::string, std::string> nvs; }
class Preferences {
  std::string ns; bool ro = false;
  std::string key(const char* k) const { return ns + "/" + k; }
 public:
  bool begin(const char* name, bool readOnly = false) { ns = name; ro = readOnly; return true; }
  void end() {}
  bool clear();
  size_t putBytes(const char* k, const void* v, size_t n) { sim::nvs[key(k)] = std::string((const char*)v, n); return n; }
  size_t getBytesLength(const char* k) { auto i = sim::nvs.find(key(k)); return i == sim::nvs.end() ? 0 : i->second.size(); }
  size_t getBytes(const char* k, void* buf, size_t n) {
    auto i = sim::nvs.find(key(k)); if (i == sim::nvs.end() || i->second.size() > n) return 0;
    memcpy(buf, i->second.data(), i->second.size()); return i->second.size();
  }
  size_t putUChar(const char* k, uint8_t v) { return putBytes(k, &v, 1); }
  uint8_t getUChar(const char* k, uint8_t d = 0) { uint8_t v; return getBytes(k, &v, 1) == 1 ? v : d; }
  size_t putFloat(const char* k, float v) { return putBytes(k, &v, sizeof v); }
  float getFloat(const char* k, float d = 0) { float v; return getBytes(k, &v, sizeof v) == sizeof v ? v : d; }
  size_t putString(const char* k, const String& v) { return putBytes(k, v.c_str(), v.length()); }
  String getString(const char* k, const String& d = String()) {
    auto i = sim::nvs.find(key(k)); return i == sim::nvs.end() ? d : String(i->second.c_str());
  }
};

// ── SPI: bytes go to the panel model ────────────────────────────────────────
struct SPISettings { SPISettings() {} SPISettings(uint32_t, uint8_t, uint8_t) {} };
#define SPI_MODE0 0
#define SPI_MODE3 3
class SPIClass {
 public:
  explicit SPIClass(int = 0) {}
  void begin(int = -1, int = -1, int = -1, int = -1) {}
  void end() {}
  void beginTransaction(const SPISettings&);
  void endTransaction() {}
  void setBitOrder(int) {}
  void setDataMode(int) {}
  void setFrequency(uint32_t) {}
  void setClockDivider(uint32_t) {}
  uint8_t transfer(uint8_t b);
  uint16_t transfer16(uint16_t w);
  void transfer(void* buf, size_t n);
};
extern SPIClass SPI;
namespace sim {
struct Panel {
  int w = 0, h = 0, dcPin = -1, csPin = -1;
  std::vector<uint16_t> px;            // RGB565, panel orientation after MADCTL
  uint8_t cmd = 0; int argN = 0; uint8_t arg[4];
  int x0 = 0, x1 = 0, y0 = 0, y1 = 0, cx = 0, cy = 0; bool hi = true; uint8_t hiByte = 0;
  uint64_t bytes = 0, pixels = 0; bool asleep = false; int inits = 0;
  void init(int W, int H, int dc, int cs = -1) { w = W; h = H; dcPin = dc; csPin = cs; px.assign((size_t)W * H, 0); }
  void byte(uint8_t b, bool data);
};
extern Panel panel;
bool writePng(const char* path, const uint16_t* px565, int w, int h, int scale = 1);
}

// ── Wi-Fi ───────────────────────────────────────────────────────────────────
enum wl_status_t { WL_IDLE_STATUS, WL_NO_SSID_AVAIL, WL_SCAN_COMPLETED, WL_CONNECTED, WL_CONNECT_FAILED, WL_CONNECTION_LOST, WL_DISCONNECTED };
enum wifi_mode_t { WIFI_OFF, WIFI_STA, WIFI_AP, WIFI_AP_STA };
enum wifi_power_t { WIFI_POWER_8_5dBm = 34, WIFI_POWER_19_5dBm = 78 };
class WiFiClass {
 public:
  wl_status_t st = WL_DISCONNECTED; wifi_mode_t md = WIFI_OFF; String ssid_, psk_;
  bool mode(wifi_mode_t m) { md = m; if (m == WIFI_OFF) st = WL_DISCONNECTED; return true; }
  wl_status_t status() { return st; }
  wl_status_t begin(const char* s, const char* p = nullptr, int32_t = 0, const uint8_t* = nullptr, bool = true) {
    ssid_ = s; psk_ = p ? p : ""; st = sim::wifiAvailable ? WL_CONNECTED : WL_DISCONNECTED; return st; }
  bool disconnect(bool = false, bool = false) { st = WL_DISCONNECTED; return true; }
  void persistent(bool) {}
  bool setHostname(const char*) { return true; }
  bool setTxPower(wifi_power_t) { return true; }
  int hostByName(const char* host, IPAddress& ip, int = 0) { sim::dnsLog.push_back(host); sim::lastHost = host; ip = IPAddress(192, 0, 2, 1); return sim::wifiAvailable ? 1 : 0; }
  String SSID() { return ssid_; }
  String psk() { return psk_; }
  int8_t RSSI() { return -55; }
  uint8_t* BSSID() { static uint8_t b[6] = {2, 0, 0, 0, 0, 1}; return b; }
  int32_t channel() { return 6; }
  IPAddress localIP() { return IPAddress(192, 168, 1, 50); }
  IPAddress gatewayIP() { return IPAddress(192, 168, 1, 1); }
};
extern WiFiClass WiFi;

class WiFiClient : public Stream {
 public:
  std::string in, out; size_t rd = 0; bool open = false;
  std::string* sink = nullptr;         // where written bytes are collected (set by the server model)
  int connect(const char* host, uint16_t port, int32_t timeout = 0);
  size_t write(uint8_t c) override { (sink ? *sink : out).push_back((char)c); return 1; }
  size_t write(const uint8_t* b, size_t n) override { (sink ? *sink : out).append((const char*)b, n); return n; }
  int available() override { return (int)(in.size() - rd); }
  int read() override { return rd < in.size() ? (uint8_t)in[rd++] : -1; }
  int peek() override { return rd < in.size() ? (uint8_t)in[rd] : -1; }
  void flush() override {}
  void stop() { open = false; }
  uint8_t connected() { return open; }
  void setNoDelay(bool) {}
  void setTimeout(uint32_t) {}
  operator bool() { return open; }
};
class WiFiServer {
 public:
  explicit WiFiServer(uint16_t) {}
  void begin() {}
  void stop() {}
  WiFiClient available();
};
namespace sim { extern std::vector<std::string> httpIn; extern std::string httpOut; }   // queued requests, collected responses
class WiFiUDP {
  std::vector<uint8_t> rx; size_t rd = 0;
 public:
  std::vector<uint8_t> tx;
  uint8_t begin(uint16_t) { return 1; }
  void stop() {}
  int beginPacket(IPAddress, uint16_t) { tx.clear(); return 1; }
  size_t write(const uint8_t* b, size_t n) { tx.insert(tx.end(), b, b + n); return n; }
  int endPacket();
  int parsePacket() { return (int)(rx.size() - rd); }
  int read(uint8_t* b, size_t n) { size_t k = std::min(n, rx.size() - rd); memcpy(b, rx.data() + rd, k); rd += k; return (int)k; }
};

#define HTTP_CODE_OK 200
class HTTPClient {
  std::string body; WiFiClient stream; bool found = false;
 public:
  void useHTTP10(bool) {}
  void setConnectTimeout(int) {}
  void setTimeout(int) {}
  bool begin(const String& url);
  int GET() { return found ? 200 : -1; }
  Stream& getStream() { return stream; }
  String getString() { return String(body.c_str()); }
  void end() {}
};

class WiFiManager {
 public:
  bool active = false;
  void setConfigPortalBlocking(bool) {}
  void setConfigPortalTimeout(int) {}
  void setTitle(const char*) {}
  void setCustomHeadElement(const char*) {}
  bool startConfigPortal(const char*) { active = true; return false; }
  bool stopConfigPortal() { active = false; return true; }
  bool process() { return false; }
  bool getConfigPortalActive() { return active; }
};
class MDNSResponder {
 public:
  bool begin(const char*) { return true; }
  void end() {}
  void addService(const char*, const char*, uint16_t) {}
};
extern MDNSResponder MDNS;
typedef int ota_error_t;
class ArduinoOTAClass {
 public:
  std::function<void()> onStartFn, onEndFn; std::function<void(unsigned, unsigned)> onProgressFn; std::function<void(ota_error_t)> onErrorFn;
  void setHostname(const char*) {}
  void setPassword(const char*) {}
  void begin() {}
  void end() {}
  void handle() {}
  void onStart(std::function<void()> f) { onStartFn = f; }
  void onEnd(std::function<void()> f) { onEndFn = f; }
  void onProgress(std::function<void(unsigned, unsigned)> f) { onProgressFn = f; }
  void onError(std::function<void(ota_error_t)> f) { onErrorFn = f; }
};
extern ArduinoOTAClass ArduinoOTA;

// esp_wifi subset (Wi-Fi scope page)
enum wifi_interface_t { WIFI_IF_STA, WIFI_IF_AP };
enum wifi_ps_type_t { WIFI_PS_NONE, WIFI_PS_MIN_MODEM, WIFI_PS_MAX_MODEM };
enum wifi_bandwidth_t { WIFI_BW_HT20 = 1, WIFI_BW_HT40 };
enum wifi_promiscuous_pkt_type_t { WIFI_PKT_MGMT, WIFI_PKT_CTRL, WIFI_PKT_DATA, WIFI_PKT_MISC };
#define WIFI_PROTOCOL_11B 1
#define WIFI_PROTOCOL_11G 2
#define WIFI_PROTOCOL_11N 4
#define WIFI_PROMIS_FILTER_MASK_MGMT 1
#define WIFI_PROMIS_FILTER_MASK_DATA 2
struct wifi_sta_config_t { uint8_t ssid[32]; uint8_t password[64]; };
union wifi_config_t { wifi_sta_config_t sta; };
struct wifi_pkt_rx_ctrl_t { signed rssi : 8; unsigned rate : 5; unsigned sig_mode : 2; unsigned channel : 4; unsigned sig_len : 12; unsigned noise_floor : 8; };
struct wifi_promiscuous_pkt_t { wifi_pkt_rx_ctrl_t rx_ctrl; uint8_t payload[0]; };
struct wifi_promiscuous_filter_t { uint32_t filter_mask; };
struct wifi_csi_config_t { bool lltf_en, htltf_en, stbc_htltf2_en, ltf_merge_en, channel_filter_en, manu_scale; uint8_t shift; };
struct wifi_csi_info_t { wifi_pkt_rx_ctrl_t rx_ctrl; uint8_t mac[6]; uint8_t dmac[6]; bool first_word_invalid; int8_t* buf; uint16_t len; };
typedef void (*wifi_csi_cb_t)(void* ctx, wifi_csi_info_t* data);
typedef void (*wifi_promiscuous_cb_t)(void* buf, wifi_promiscuous_pkt_type_t type);
esp_err_t esp_wifi_get_config(wifi_interface_t, wifi_config_t* c);
esp_err_t esp_wifi_set_ps(wifi_ps_type_t);
esp_err_t esp_wifi_set_csi(bool);
esp_err_t esp_wifi_set_csi_config(const wifi_csi_config_t*);
esp_err_t esp_wifi_set_csi_rx_cb(wifi_csi_cb_t, void*);
esp_err_t esp_wifi_set_promiscuous(bool);
esp_err_t esp_wifi_set_promiscuous_filter(const wifi_promiscuous_filter_t*);
esp_err_t esp_wifi_set_promiscuous_rx_cb(wifi_promiscuous_cb_t);
esp_err_t esp_wifi_get_bandwidth(wifi_interface_t, wifi_bandwidth_t*);
esp_err_t esp_wifi_set_bandwidth(wifi_interface_t, wifi_bandwidth_t);
esp_err_t esp_wifi_get_protocol(wifi_interface_t, uint8_t*);
esp_err_t esp_wifi_set_protocol(wifi_interface_t, uint8_t);
typedef void* esp_ping_handle_t;
struct ip_addr_sim { struct { struct { uint32_t addr; } ip4; } u_addr; int type; };
struct esp_ping_config_t { uint32_t count, interval_ms, timeout_ms, data_size; uint8_t tos, ttl; ip_addr_sim target_addr; uint32_t task_stack_size, task_prio, interface; };
struct esp_ping_callbacks_t { void* cb_args; void (*on_ping_success)(esp_ping_handle_t, void*); void (*on_ping_timeout)(esp_ping_handle_t, void*); void (*on_ping_end)(esp_ping_handle_t, void*); };
#define ESP_PING_COUNT_INFINITE 0
#define ESP_PING_DEFAULT_CONFIG() esp_ping_config_t{5, 1000, 1000, 64, 0, 64, {{{0}}, 0}, 2048, 2, 0}
#define IPADDR_TYPE_V4 0
esp_err_t esp_ping_new_session(const esp_ping_config_t*, const esp_ping_callbacks_t*, esp_ping_handle_t*);
esp_err_t esp_ping_start(esp_ping_handle_t);
esp_err_t esp_ping_stop(esp_ping_handle_t);
esp_err_t esp_ping_delete_session(esp_ping_handle_t);
