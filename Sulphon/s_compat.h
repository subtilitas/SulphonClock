#pragma once
/* ═══════════════════════════════════════════════════════════════════════════
   s_compat.h — written for ESP32 Arduino core 2.0.12 (IDF 4.4), but every API
   that changed in core 3.x is wrapped here, so a later move is painless.
   ═══════════════════════════════════════════════════════════════════════════ */
#if __has_include(<esp_arduino_version.h>)
  #include <esp_arduino_version.h>
#endif
#ifndef ESP_ARDUINO_VERSION_MAJOR
  #define ESP_ARDUINO_VERSION_MAJOR 2
#endif
#define CORE3 (ESP_ARDUINO_VERSION_MAJOR >= 3)
#define STR_(x) #x
#define STR(x) STR_(x)

// ─── LEDC (PWM) ─────────────────────────────────────────────────────────────
// C3 LEDC: channel pairs (0,1)(2,3)(4,5) share a timer. Backlight + LEDs run at
// 5 kHz on ch 0-3, the buzzer owns ch4 (timer 2) so its frequency changes
// never disturb anything else.
struct PwmOut { uint8_t pin, ch; uint32_t freq; bool on; };

static inline void pwmBegin(PwmOut& p) {
  if (p.on) return;
#if CORE3
  ledcAttachChannel(p.pin, p.freq, 8, p.ch);
#else
  ledcSetup(p.ch, p.freq, 8);
  ledcAttachPin(p.pin, p.ch);
#endif
  p.on = true;
}
static inline void pwmWrite(PwmOut& p, uint32_t d) {
  if (!p.on) return;
#if CORE3
  ledcWrite(p.pin, d);
#else
  ledcWrite(p.ch, d);
#endif
}
static inline void pwmFreq(PwmOut& p, uint32_t f) {
  if (!p.on || !f || f == p.freq) return;
  p.freq = f;
#if CORE3
  ledcChangeFrequency(p.pin, f, 8);
#else
  ledcChangeFrequency(p.ch, f, 8);
#endif
}
static inline void pwmEnd(PwmOut& p) {
  if (!p.on) return;
#if CORE3
  ledcDetach(p.pin);
#else
  ledcDetachPin(p.pin);
#endif
  p.on = false;
}

// ─── Hardware timer (for the blue-channel sigma-delta) ──────────────────────
static inline hw_timer_t* hwTimerStart(uint32_t hz, void (*isr)()) {
#if CORE3
  hw_timer_t* t = timerBegin(1000000);
  timerAttachInterrupt(t, isr);
  timerAlarm(t, 1000000 / hz, true, 0);
#else
  hw_timer_t* t = timerBegin(0, 80, true);            // 80 MHz APB / 80 = 1 MHz
  timerAttachInterrupt(t, isr, true);
  timerAlarmWrite(t, 1000000 / hz, true);
  timerAlarmEnable(t);
#endif
  return t;
}
static inline void hwTimerStop(hw_timer_t*& t) {
  if (!t) return;
#if !CORE3
  timerAlarmDisable(t);
#endif
  timerEnd(t);
  t = nullptr;
}

// ─── ArduinoJson 6 / 7 ──────────────────────────────────────────────────────
#if ARDUINOJSON_VERSION_MAJOR >= 7
  #define JSON_DOC(name, cap) JsonDocument name
#else
  #define JSON_DOC(name, cap) DynamicJsonDocument name(cap)
#endif

// ─── SNTP ───────────────────────────────────────────────────────────────────
// DNS with timeout (3-arg hostByName exists only on core 3.x)
static inline bool wifiHostByName(const char* host, IPAddress& ip, uint32_t timeoutMs) {
#if CORE3
  return WiFi.hostByName(host, ip, (int)timeoutMs) == 1;
#else
  (void)timeoutMs;
  return WiFi.hostByName(host, ip) == 1;
#endif
}
static inline void sntpHalt() {
#if CORE3
  esp_sntp_stop();
#else
  sntp_stop();
#endif
}

// ─── GPIO sleep behaviour ───────────────────────────────────────────────────
static inline void deepHoldDigital(bool on) {
  if (on) gpio_deep_sleep_hold_en(); else gpio_deep_sleep_hold_dis();
}
// pull: 0 = none, 1 = down, 2 = up. Applied only while in LIGHT sleep.
static inline void lightSleepAsInput(uint8_t pin, uint8_t pull) {
#if SOC_GPIO_SUPPORT_SLP_SWITCH
  gpio_sleep_sel_en((gpio_num_t)pin);
  gpio_sleep_set_direction((gpio_num_t)pin, GPIO_MODE_INPUT);
  gpio_sleep_set_pull_mode((gpio_num_t)pin, pull == 1 ? GPIO_PULLDOWN_ONLY : pull == 2 ? GPIO_PULLUP_ONLY : GPIO_FLOATING);
#else
  (void)pin; (void)pull;
#endif
}
// Keep the awake configuration (output level / pulls) through LIGHT sleep
static inline void lightSleepKeep(uint8_t pin) {
#if SOC_GPIO_SUPPORT_SLP_SWITCH
  gpio_sleep_sel_dis((gpio_num_t)pin);
#else
  (void)pin;
#endif
}

// ─── TFT_eSPI SPI instance (works whatever TFT_eSPI version you have) ───────
template <class T> static auto tftSpi(T& t, int) -> decltype(t.getSPIinstance()) { return t.getSPIinstance(); }
template <class T> static SPIClass& tftSpi(T&, long) { return SPI; }

#if CORE3
  #define CORE_STR "3.x"
#else
  #define CORE_STR "2.0.x"
#endif
