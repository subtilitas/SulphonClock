// Implementation of the host stand-in declared in sim.h.
#include "sim.h"

namespace sim {
int64_t monoUs = 0, wallOffsetUs = 0;
int pinLevel[64], pinMode_[64];
int battMilliVolts = 0;
std::string serialOut, serialIn;
bool serialEcho = false, restartRequested = false, deepSleepRequested = false, wifiAvailable = false;
std::map<std::string, std::string> httpResponses, nvs;
std::vector<uint8_t> udpReply;
std::function<std::vector<uint8_t>(const std::string&, const std::vector<uint8_t>&)> udpHandler;
std::function<void()> onPinWake;
std::string tcpReply, lastHost; std::vector<std::string> dnsLog;
std::vector<std::string> httpIn; std::string httpOut;
int sleepWakePinAfterMs = -1, wakePin = -1, wakeLevel = 1;
uint32_t rngState = 0x1234567;
uint32_t ledcDuty[16], ledcFreq[16]; uint8_t neo[3];
void (*netTaskFn)(void*) = nullptr;
esp_sleep_wakeup_cause_t wakeCause = ESP_SLEEP_WAKEUP_UNDEFINED; uint64_t sleepTimerUs = 0; int lightSleeps = 0;
Panel panel;
bool touchDown = false, touchPresent = true; int touchX = 0, touchY = 0;
uint8_t codecReg[256]; int codecWrites = 0;
bool i2sUp = false; uint64_t i2sFrames = 0; void (*audioTaskFn)(void*) = nullptr;
void touch(int lx, int ly) { touchDown = true; touchX = 239 - ly; touchY = lx; if (wakePin >= 0) pinLevel[17] = 0; }
void release() { touchDown = false; pinLevel[17] = 1; }
static void (*isr[64])();
static int ledcPinCh[64];
void advance(int64_t us) { if (us > 0) monoUs += us; }
void setWallClock(time_t epoch) { wallOffsetUs = (int64_t)epoch * 1000000 - monoUs; }
void (*isrFor(int pin))() { return isr[pin & 63]; }
void setPin(int pin, int level) {
  bool ch = pinLevel[pin & 63] != level; pinLevel[pin & 63] = level;
  if (ch && isr[pin & 63]) isr[pin & 63]();
}
void reset() {
  monoUs = 0; wallOffsetUs = 0; memset(pinLevel, 0, sizeof pinLevel); memset(pinMode_, 0, sizeof pinMode_); memset(isr, 0, sizeof isr);
  battMilliVolts = 0; serialOut.clear(); serialIn.clear(); restartRequested = deepSleepRequested = false; wifiAvailable = false;
  httpResponses.clear(); nvs.clear(); udpReply.clear(); udpHandler = nullptr; onPinWake = nullptr; tcpReply.clear(); dnsLog.clear(); lastHost.clear(); httpIn.clear(); httpOut.clear(); sleepWakePinAfterMs = -1; rngState = 0x1234567;
  wakeCause = ESP_SLEEP_WAKEUP_UNDEFINED; sleepTimerUs = 0; lightSleeps = 0;
  touchDown = false; touchPresent = true; memset(codecReg, 0, sizeof codecReg); codecWrites = 0; i2sUp = false; i2sFrames = 0;
  pinLevel[0] = 1; pinLevel[17] = 1;                     // BOOT key and touch interrupt idle HIGH (ES3C28P)
}

void Panel::byte(uint8_t b, bool data) {
  bytes++;
  if (!data) {
    cmd = b; argN = 0; hi = true;
    if (b == 0x10) asleep = true;
    if (b == 0x11) asleep = false;
    if (b == 0x01) inits++;
    if (b == 0x2C) { cx = x0; cy = y0; }
    return;
  }
  if (cmd == 0x2A || cmd == 0x2B) {
    if (argN < 4) arg[argN++] = b;
    if (argN == 4) { int a = arg[0] << 8 | arg[1], e = arg[2] << 8 | arg[3]; if (cmd == 0x2A) { x0 = a; x1 = e; } else { y0 = a; y1 = e; } }
  } else if (cmd == 0x2C) {
    if (hi) { hiByte = b; hi = false; return; }
    hi = true; uint16_t c = (uint16_t)(hiByte << 8 | b);
    if (cx >= 0 && cx < w && cy >= 0 && cy < h) { px[(size_t)cy * w + cx] = c; pixels++; }
    if (++cx > x1) { cx = x0; if (++cy > y1) cy = y0; }
  }
}

// PNG writer (stored deflate blocks, no compression library needed)
static uint32_t crcTab[256]; static bool crcInit = false;
static uint32_t crc32(uint32_t c, const uint8_t* p, size_t n) {
  if (!crcInit) { for (uint32_t i = 0; i < 256; i++) { uint32_t k = i; for (int j = 0; j < 8; j++) k = k & 1 ? 0xEDB88320u ^ (k >> 1) : k >> 1; crcTab[i] = k; } crcInit = true; }
  c = ~c; while (n--) c = crcTab[(c ^ *p++) & 255] ^ (c >> 8); return ~c;
}
static void be32(std::vector<uint8_t>& v, uint32_t x) { for (int i = 3; i >= 0; i--) v.push_back((uint8_t)(x >> (i * 8))); }
static void chunk(FILE* f, const char* type, const std::vector<uint8_t>& d) {
  std::vector<uint8_t> b; be32(b, (uint32_t)d.size()); fwrite(b.data(), 1, 4, f);
  std::vector<uint8_t> t(type, type + 4); t.insert(t.end(), d.begin(), d.end()); fwrite(t.data(), 1, t.size(), f);
  b.clear(); be32(b, crc32(0, t.data(), t.size())); fwrite(b.data(), 1, 4, f);
}
bool writePng(const char* path, const uint16_t* p, int w, int h, int scale) {
  FILE* f = fopen(path, "wb"); if (!f) return false;
  int W = w * scale, H = h * scale;
  std::vector<uint8_t> raw; raw.reserve((size_t)(W * 3 + 1) * H);
  for (int y = 0; y < H; y++) {
    raw.push_back(0);
    for (int x = 0; x < W; x++) {
      uint16_t c = p[(size_t)(y / scale) * w + x / scale];
      uint8_t r = (c >> 11) & 31, g = (c >> 5) & 63, b = c & 31;
      raw.push_back((uint8_t)(r << 3 | r >> 2)); raw.push_back((uint8_t)(g << 2 | g >> 4)); raw.push_back((uint8_t)(b << 3 | b >> 2));
    }
  }
  std::vector<uint8_t> z = {0x78, 0x01}; uint32_t a = 1, b2 = 0;
  for (size_t i = 0; i < raw.size(); i += 65535) {
    size_t n = std::min<size_t>(65535, raw.size() - i);
    z.push_back(i + n >= raw.size()); z.push_back(n & 255); z.push_back(n >> 8); z.push_back(~n & 255); z.push_back((~n >> 8) & 255);
    z.insert(z.end(), raw.begin() + i, raw.begin() + i + n);
  }
  for (uint8_t v : raw) { a = (a + v) % 65521; b2 = (b2 + a) % 65521; }
  be32(z, b2 << 16 | a);
  static const uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10}; fwrite(sig, 1, 8, f);
  std::vector<uint8_t> ih; be32(ih, W); be32(ih, H); ih.insert(ih.end(), {8, 2, 0, 0, 0});
  chunk(f, "IHDR", ih); chunk(f, "IDAT", z); chunk(f, "IEND", {});
  fclose(f); return true;
}
}  // namespace sim
using namespace sim;

void simRegWrite(uint32_t, uint32_t) {}

// ── clocks ──────────────────────────────────────────────────────────────────
uint32_t millis() { monoUs += 1; return (uint32_t)(monoUs / 1000); }     // every reading costs 1 us, so polling loops end
uint32_t micros() { monoUs += 2; return (uint32_t)monoUs; }     // every reading costs 2 us, so busy-wait loops end
void delay(uint32_t ms) { monoUs += (int64_t)ms * 1000; }
void delayMicroseconds(uint32_t us) { monoUs += us; }
void yield() {}
void vTaskDelay(uint32_t ms) { monoUs += (int64_t)ms * 1000; }
int64_t esp_timer_get_time() { return monoUs; }
extern "C" {
time_t __wrap_time(time_t* t) { time_t v = (time_t)((monoUs + wallOffsetUs) / 1000000); if (t) *t = v; return v; }
int __wrap_gettimeofday(struct timeval* tv, void*) { int64_t u = monoUs + wallOffsetUs; tv->tv_sec = u / 1000000; tv->tv_usec = u % 1000000; return 0; }
int __wrap_settimeofday(const struct timeval* tv, const void*) { wallOffsetUs = (int64_t)tv->tv_sec * 1000000 + tv->tv_usec - monoUs; return 0; }
}

// ── pins ────────────────────────────────────────────────────────────────────
void pinMode(uint8_t pin, uint8_t mode) { pinMode_[pin & 63] = mode; }
void digitalWrite(uint8_t pin, uint8_t v) {
  // Chip select going LOW starts one display update: it is charged 10 ms, the time the real CPU spends drawing the frame.
  if (pin == panel.csPin && !v && pinLevel[pin & 63]) monoUs += 10000;
  pinLevel[pin & 63] = v;
}
int digitalRead(uint8_t pin) { return pinLevel[pin & 63]; }
int gpio_get_level(gpio_num_t p) { return pinLevel[p & 63]; }
uint16_t analogRead(uint8_t) { return (uint16_t)(battMilliVolts * 4095 / 3300); }
uint32_t analogReadMilliVolts(uint8_t) { return battMilliVolts; }
void analogSetAttenuation(adc_attenuation_t) {}
void attachInterrupt(uint8_t pin, void (*fn)(), int) { isr[pin & 63] = fn; }
void detachInterrupt(uint8_t pin) { isr[pin & 63] = nullptr; }
static uint32_t rng() { rngState ^= rngState << 13; rngState ^= rngState >> 17; rngState ^= rngState << 5; return rngState; }
long random(long howbig) { return howbig > 0 ? (long)(rng() % (uint32_t)howbig) : 0; }
long random(long a, long b) { return a >= b ? a : a + random(b - a); }
void randomSeed(unsigned long) {}                       // the sequence stays reproducible
long map(long x, long a, long b, long c, long d) { return (x - a) * (d - c) / (b - a) + c; }
uint32_t esp_random() { return rng(); }
void esp_fill_random(void* buf, size_t len) { uint8_t* p = (uint8_t*)buf; for (size_t i = 0; i < len; i++) p[i] = (uint8_t)rng(); }
static uint32_t cpuMhz = 160;
bool setCpuFrequencyMhz(uint32_t m) { cpuMhz = m; return true; }
uint32_t getCpuFrequencyMhz() { return cpuMhz; }
float temperatureRead() { return 41.5f; }
bool psramFound() { return false; }
void ledcSetup(uint8_t ch, uint32_t f, uint8_t) { ledcFreq[ch & 15] = f; }
void ledcAttachPin(uint8_t pin, uint8_t ch) { ledcPinCh[pin & 63] = ch; }
void ledcDetachPin(uint8_t) {}
void ledcWrite(uint8_t ch, uint32_t d) { ledcDuty[ch & 15] = d; }
uint32_t ledcChangeFrequency(uint8_t ch, uint32_t f, uint8_t) { ledcFreq[ch & 15] = f; return f; }
void neopixelWrite(uint8_t, uint8_t r, uint8_t g, uint8_t b) { neo[0] = r; neo[1] = g; neo[2] = b; }
hw_timer_t* timerBegin(uint8_t, uint16_t, bool) { return new hw_timer_t{nullptr}; }
void timerAttachInterrupt(hw_timer_t* t, void (*fn)(), bool) { t->isr = fn; }
void timerAlarmWrite(hw_timer_t*, uint64_t, bool) {}
void timerAlarmEnable(hw_timer_t* t) { if (t->isr) for (int i = 0; i < 8; i++) t->isr(); }   // a few ticks, so the handler runs
void timerAlarmDisable(hw_timer_t*) {}
void timerEnd(hw_timer_t* t) { delete t; }

// ── serial ──────────────────────────────────────────────────────────────────
HWCDC Serial; EspClass ESP; SPIClass SPI; WiFiClass WiFi; MDNSResponder MDNS; ArduinoOTAClass ArduinoOTA;
size_t HWCDC::write(uint8_t c) { serialOut.push_back((char)c); if (serialEcho) fputc(c, stdout); return 1; }
size_t HWCDC::write(const uint8_t* b, size_t n) { serialOut.append((const char*)b, n); if (serialEcho) fwrite(b, 1, n, stdout); return n; }
int HWCDC::available() { return (int)serialIn.size(); }
int HWCDC::read() { if (serialIn.empty()) return -1; int c = (uint8_t)serialIn[0]; serialIn.erase(0, 1); return c; }
int HWCDC::peek() { return serialIn.empty() ? -1 : (uint8_t)serialIn[0]; }
size_t HWCDC::printf(const char* fmt, ...) {
  char b[1024]; va_list a; va_start(a, fmt); int n = vsnprintf(b, sizeof b, fmt, a); va_end(a);
  if (n < 0) return 0; if (n >= (int)sizeof b) n = sizeof b - 1; return write((const uint8_t*)b, n);
}
void EspClass::restart() { restartRequested = true; }
bool Preferences::clear() {
  for (auto i = nvs.begin(); i != nvs.end();) i = i->first.compare(0, ns.size() + 1, ns + "/") == 0 ? nvs.erase(i) : std::next(i);
  return true;
}

// ── SPI -> panel ────────────────────────────────────────────────────────────
static int spiNs = 0;
uint8_t SPIClass::transfer(uint8_t b) { spiNs += 400; if (spiNs >= 1000) { monoUs += spiNs / 1000; spiNs %= 1000; }   // 20 MHz bus: 0.4 us per byte
  panel.byte(b, panel.dcPin < 0 || pinLevel[panel.dcPin & 63]); return 0; }
void SPIClass::beginTransaction(const SPISettings&) {}
uint16_t SPIClass::transfer16(uint16_t w) { transfer((uint8_t)(w >> 8)); transfer((uint8_t)w); return 0; }
void SPIClass::transfer(void* buf, size_t n) { for (size_t i = 0; i < n; i++) transfer(((uint8_t*)buf)[i]); }

// ── tasks, sleep ────────────────────────────────────────────────────────────
int xTaskCreate(void (*fn)(void*), const char* name, uint32_t, void*, int, TaskHandle_t*) {   // tasks are recorded, not run
  if (!strcmp(name, "audio")) audioTaskFn = fn; else netTaskFn = fn;
  return 1;
}
esp_err_t esp_sleep_enable_ext1_wakeup(uint64_t, esp_sleep_ext1_wakeup_mode_t) { return ESP_OK; }

// ── I2C devices ─────────────────────────────────────────────────────────────
TwoWire Wire;
uint8_t TwoWire::endTransmission(bool) {
  if (addr == 0x38) { if (!touchPresent) return 2; if (!tx.empty()) reg = tx[0]; return 0; }
  if (addr == 0x18) { if (tx.size() >= 2) { codecReg[tx[0]] = tx[1]; codecWrites++; } return 0; }
  return 2;
}
uint8_t TwoWire::requestFrom(uint8_t a, uint8_t n) {
  rn = ri = 0;
  if (a != 0x38 || !touchPresent) return 0;
  uint8_t m[256]; memset(m, 0, sizeof m);
  m[0x02] = touchDown ? 1 : 0; m[0x03] = (touchX >> 8) & 0x0F; m[0x04] = touchX & 255; m[0x05] = (touchY >> 8) & 0x0F; m[0x06] = touchY & 255;
  for (; rn < n && rn < 16; rn++) rx[rn] = m[(reg + rn) & 255];
  return (uint8_t)rn;
}
esp_err_t i2s_driver_install(i2s_port_t, const i2s_config_t*, int, void*) { i2sUp = true; return ESP_OK; }
esp_err_t i2s_driver_uninstall(i2s_port_t) { i2sUp = false; return ESP_OK; }
esp_err_t i2s_set_pin(i2s_port_t, const i2s_pin_config_t*) { return ESP_OK; }
esp_err_t i2s_write(i2s_port_t, const void*, size_t n, size_t* w, uint32_t) { i2sFrames += n / 4; if (w) *w = n; return ESP_OK; }
esp_sleep_wakeup_cause_t esp_sleep_get_wakeup_cause() { return wakeCause; }
esp_reset_reason_t esp_reset_reason() { return ESP_RST_POWERON; }
esp_err_t esp_sleep_enable_timer_wakeup(uint64_t us) { sleepTimerUs = us; return ESP_OK; }
esp_err_t esp_sleep_enable_gpio_wakeup() { return ESP_OK; }
esp_err_t esp_sleep_enable_ext0_wakeup(gpio_num_t p, int l) { wakePin = p; wakeLevel = l; return ESP_OK; }
esp_err_t esp_sleep_disable_wakeup_source(esp_sleep_wakeup_cause_t) { return ESP_OK; }
esp_err_t esp_deep_sleep_enable_gpio_wakeup(uint64_t, esp_deepsleep_gpio_wake_up_mode_t) { return ESP_OK; }
esp_err_t esp_light_sleep_start() {
  lightSleeps++;
  if (sleepWakePinAfterMs >= 0 && (uint64_t)sleepWakePinAfterMs * 1000 < sleepTimerUs) {
    monoUs += (int64_t)sleepWakePinAfterMs * 1000; sleepWakePinAfterMs = -1;
    if (wakePin >= 0) pinLevel[wakePin & 63] = wakeLevel;
    if (onPinWake) onPinWake();
    wakeCause = ESP_SLEEP_WAKEUP_GPIO;
  } else { monoUs += sleepTimerUs; wakeCause = ESP_SLEEP_WAKEUP_TIMER; }
  return ESP_OK;
}
void esp_deep_sleep_start() { deepSleepRequested = true; }
esp_err_t gpio_hold_en(gpio_num_t) { return ESP_OK; }
esp_err_t gpio_hold_dis(gpio_num_t) { return ESP_OK; }
void gpio_deep_sleep_hold_en() {}
void gpio_deep_sleep_hold_dis() {}
esp_err_t gpio_wakeup_enable(gpio_num_t p, gpio_int_type_t t) { wakePin = p; wakeLevel = t == GPIO_INTR_HIGH_LEVEL; return ESP_OK; }
esp_err_t gpio_wakeup_disable(gpio_num_t) { return ESP_OK; }
esp_err_t gpio_sleep_sel_en(gpio_num_t) { return ESP_OK; }
esp_err_t gpio_sleep_sel_dis(gpio_num_t) { return ESP_OK; }
esp_err_t gpio_sleep_set_direction(gpio_num_t, gpio_mode_t) { return ESP_OK; }
esp_err_t gpio_sleep_set_pull_mode(gpio_num_t, gpio_pull_mode_t) { return ESP_OK; }
void sntp_stop() {}
void esp_sntp_stop() {}

// ── network ─────────────────────────────────────────────────────────────────
int WiFiClient::connect(const char*, uint16_t, int32_t) { open = wifiAvailable; in = tcpReply; rd = 0; return open; }
WiFiClient WiFiServer::available() {
  WiFiClient c;
  if (!httpIn.empty()) { c.in = httpIn.front(); httpIn.erase(httpIn.begin()); c.open = true; c.sink = &httpOut; }
  return c;
}
int WiFiUDP::endPacket() { rx = udpHandler ? udpHandler(lastHost, tx) : udpReply; rd = 0; udpReply.clear(); return 1; }
bool HTTPClient::begin(const String& url) {
  found = false; std::string u = url.c_str();
  for (auto& kv : httpResponses) if (u.compare(0, kv.first.size(), kv.first) == 0) { body = kv.second; found = true; }
  stream = WiFiClient(); stream.in = body; stream.open = true;
  return wifiAvailable;
}
esp_err_t esp_wifi_get_config(wifi_interface_t, wifi_config_t* c) { memset(c, 0, sizeof *c); return ESP_OK; }
esp_err_t esp_wifi_set_ps(wifi_ps_type_t) { return ESP_OK; }
esp_err_t esp_wifi_set_csi(bool) { return ESP_OK; }
esp_err_t esp_wifi_set_csi_config(const wifi_csi_config_t*) { return ESP_OK; }
esp_err_t esp_wifi_set_csi_rx_cb(wifi_csi_cb_t, void*) { return ESP_OK; }
esp_err_t esp_wifi_set_promiscuous(bool) { return ESP_OK; }
esp_err_t esp_wifi_set_promiscuous_filter(const wifi_promiscuous_filter_t*) { return ESP_OK; }
esp_err_t esp_wifi_set_promiscuous_rx_cb(wifi_promiscuous_cb_t) { return ESP_OK; }
esp_err_t esp_wifi_get_bandwidth(wifi_interface_t, wifi_bandwidth_t* b) { *b = WIFI_BW_HT20; return ESP_OK; }
esp_err_t esp_wifi_set_bandwidth(wifi_interface_t, wifi_bandwidth_t) { return ESP_OK; }
esp_err_t esp_wifi_get_protocol(wifi_interface_t, uint8_t* p) { *p = 7; return ESP_OK; }
esp_err_t esp_wifi_set_protocol(wifi_interface_t, uint8_t) { return ESP_OK; }
esp_err_t esp_ping_new_session(const esp_ping_config_t*, const esp_ping_callbacks_t*, esp_ping_handle_t* h) { *h = (void*)1; return ESP_OK; }
esp_err_t esp_ping_start(esp_ping_handle_t) { return ESP_OK; }
esp_err_t esp_ping_stop(esp_ping_handle_t) { return ESP_OK; }
esp_err_t esp_ping_delete_session(esp_ping_handle_t) { return ESP_OK; }

// newlib extras the core string classes call
extern "C" {
char* utoa(unsigned v, char* s, int base) {
  char t[34]; int i = 0; if (base < 2 || base > 16) { *s = 0; return s; }
  do { t[i++] = "0123456789abcdef"[v % base]; v /= base; } while (v);
  char* p = s; while (i) *p++ = t[--i]; *p = 0; return s;
}
char* itoa(int v, char* s, int base) {
  if (base == 10 && v < 0) { *s = '-'; utoa(0u - (unsigned)v, s + 1, base); return s; }
  return utoa((unsigned)v, s, base);
}
}
