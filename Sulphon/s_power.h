#pragma once
/* ═══════════════════════════════════════════════════════════════════════════
   s_power.h — power manager
     ON ─timeout─> DIM ─4 s─> LIGHT SLEEP ─N min─> DEEP SLEEP
     • panel: first 60 s of light sleep it stays awake (instant wake), then SLPIN
     • deep sleep: RST/CS held HIGH so the panel keeps its image + config, the
       next wake only sends SLPOUT (no 800 ms re-init)
     • every LED/buzzer/backlight pin parked so nothing leaks; blue floats
     • timer wakes handle alarms, chime, battery samples and NTP headless
     • learned clock-drift correction is applied after every sleep
   ═══════════════════════════════════════════════════════════════════════════ */

// ═══ Display power ══════════════════════════════════════════════════════════
void displaySleep() {                     // SLPIN: panel ~µA, keeps GRAM + config
  if (R.panelAsleep) return;
  tft.writecommand(0x10); delay(6); R.panelAsleep = true;
}
void displayWake() {                      // SLPOUT: only 5 ms before accepting pixels
  frameInvalidate();
  if (!R.panelAsleep) return;
  tft.writecommand(0x11); delay(6); R.panelAsleep = false;
}
bool displayUp = false;                               // the SPI bus and the panel were initialised in this boot
static void tftBusRestart() { tftSpi(tft, 0).end(); tftSpi(tft, 0).begin(TFT_SCLK, TFT_MISO, TFT_MOSI, TFT_CS); }
static void tftPanelInit() { tft.init(); tft.setRotation(DISPLAY_ROTATION); tft.fillScreen(TFT_BLACK); }
static inline void tftRstRelease() {
#if TFT_RST >= 0
  gpio_hold_dis((gpio_num_t)TFT_RST);
#endif
}
void displayInitFull() {
  frameInvalidate();
  tftBusRestart();                                    // light sleep leaves the SPI clock/pin-mux dead while SPI.begin() thinks it is up (no-op) -> white screen;
                                                      // bring the bus up ourselves first (v10-proven order; boot-time tft.init() alone is flaky on the C3 build)
  pinMode(TFT_CS, OUTPUT); digitalWrite(TFT_CS, HIGH);
  gpio_hold_dis((gpio_num_t)TFT_CS); tftRstRelease();
  tftPanelInit();
#if SULPHON_BOARD == BOARD_C3_SUPERMINI
  delay(40);                                          // the first init after power/sleep is flaky on this panel (that is why a
  tftBusRestart();                                    // second init always "repairs" it): do the second one ourselves, every time
  tftPanelInit();
#endif
  R.panelValid = true; R.panelAsleep = false; displayUp = true;
}
// After deep sleep: re-attach the SPI bus without resetting the panel
bool displayFastResume() {
  frameInvalidate();
#if FAST_DISPLAY_RESUME
  if (!R.panelValid || !R.panelAsleep) return false;
  pinMode(TFT_CS, OUTPUT);  digitalWrite(TFT_CS, HIGH);
#if TFT_RST >= 0
  pinMode(TFT_RST, OUTPUT); digitalWrite(TFT_RST, HIGH);
#endif
  pinMode(TFT_DC, OUTPUT);  digitalWrite(TFT_DC, HIGH);
  gpio_hold_dis((gpio_num_t)TFT_CS); tftRstRelease();
  tftSpi(tft, 0).begin(TFT_SCLK, TFT_MISO, TFT_MOSI, TFT_CS);   // explicit SS like the proven boot path
  tft.setRotation(DISPLAY_ROTATION);      // re-sends MADCTL, restores width/height
  displayUp = true;
  displayWake();
  return true;
#else
  return false;
#endif
}

// ═══ Backlight target & LEDs ════════════════════════════════════════════════
float sunElevCache = 30; uint32_t sunElevAt = 0;
float blTargetOn() {
  float v = BL_LEVELS[S.bright];
  if (S.autoBright && R.timeSynced) {
    if (!sunElevAt || millis() - sunElevAt > 60000) { sunElevCache = sunToday().elev; sunElevAt = millis() | 1; }
    if (sunElevCache < -6) v *= .7f; else if (sunElevCache < 0) v *= .85f;
  }
  return max(v, 110.f);                              // never near-off: gamma8(110) is ~18% duty, clearly visible
}
const float LED_MASTER[4] = {0, .22f, .55f, 1.f};
uint32_t findUntil = 0;
// Red + green only (this build's blue channel is dead): the ambient colour follows what is on screen,
// whatever the theme. h: 0 = red ... .5 = yellow ... 1 = green.
uint8_t ledAmbR = 255, ledAmbG = 120;
static void ledHue(float h, uint8_t& r, uint8_t& g) {
  h = constrain(h, 0.f, 1.f);
  r = h < .5f ? 255 : (uint8_t)(255 * (1.f - (h - .5f) * 2.f));
  g = h < .5f ? (uint8_t)(255 * h * 2.f) : 255;
}
static float ledPageHue() {
  float drift = .5f - .5f * cosf(wave(millis(), 40000.f / 6.2832f));          // slow red -> green -> red cycle
  switch (page) {
    case P_RADAR: return millis() - rdMoveAt < 1500 ? 0.f : 1.f;                      // red while something moves
    case P_WEATHER: { Wx w = wxCopy(); if (w.valid) return 1.f - constrain((w.t - 8.f) / 28.f, 0.f, 1.f); return drift; }   // cold = green, hot = red
    case P_SKY:      return .32f;
    case P_ALARMS:   return .2f;
    case P_WORLD:    return .75f;
    case P_CALENDAR: return .42f;
    case P_STOPWATCH:return .5f;
    case P_POWER:    return R.hasBatt ? constrain(battPct() / 100.f, 0.f, 1.f) : 1.f;
    case P_SETTINGS: return .4f;
    default:         return drift;
  }
}
bool ledManual = false;                              // console "led r g b" holds a colour for testing
void ledAuto() {
  float sp;
  if (ledManual) return;
  if (findUntil && (int32_t)(findUntil - millis()) > 0) { ledSet(FX_RAINBOW, 0, 0, 0, 900); return; }
  if (ring) { if (ring == RING_ALARM) ledSet(FX_STROBE, 255, 60, 0, 360); else ledSet(FX_STROBE, 255, 0, 40, 300); return; }
  if (sunriseActive(&sp)) { ledSet(FX_SOLID, 255, (uint8_t)(40 + 120 * sp), (uint8_t)(30 * sp * sp)); return; }
  if (pw != PW_ON || !S.leds || nightNow) { ledSet(FX_OFF); return; }
  if (R.hasBatt && !R.charging && battPct() < 15) { ledSet(FX_BLIP, 255, 0, 0, 4000); return; }
  switch (page) {
    case P_FOCUS:
      if (R.pomState == PS_RUN) { if (R.pomPhase == PH_FOCUS) ledSet(FX_BREATHE, 255, 28, 0, 4000); else ledSet(FX_BREATHE, 30, 255, 0, 2500); }
      else ledSet(FX_OFF);
      break;
    case P_TIMER:
      if (R.tmrState == TS_RUN) {
        float f = R.tmrSet ? tmrRemaining() / (float)R.tmrSet : 0;
        if (tmrRemaining() <= 10) ledSet(FX_HEART, 255, 0, 0, 600);
#if LED_GREEN_ONLY
        else ledSet(FX_SOLID, 0, (uint8_t)(40 + 215 * f), 0);                         // the light drains with the sand
#else
        else ledSet(FX_SOLID, (uint8_t)(255 * min(1.f, 2 - 2 * f)), (uint8_t)(255 * min(1.f, 2 * f)), 0);
#endif
      } else ledSet(FX_OFF);
      break;
    case P_STOPWATCH: if (R.swRun) ledSet(FX_BLIP, 0, 255, 120, 1000); else ledSet(FX_OFF); break;
    case P_BREATHE:
      if (breathRun) {
        float fr, lv; static uint8_t lastPh = 0; uint8_t ph = breathState(fr, lv);
        if (ph == 0 && lastPh != 0) breathCycles++;
        lastPh = ph;
        uint8_t br, bg; ledHue(lv, br, bg); float kk = .25f + .75f * lv;      // red when breathing out, green when in
        ledSet(FX_SOLID, br * kk, bg * kk, 0);
      } else ledSet(FX_OFF);
      break;
    case P_GAME: ledSet(FX_OFF); break;
    case P_RADAR:                                      // a slow pulse while the radio listens, off when idle
      if (!rdArmed) ledSet(FX_OFF); else ledSet(FX_BREATHE, 0, 120, 0, 2400);
      break;
    default: {
      uint8_t cr, cg; ledHue(R.charging ? 1.f : ledPageHue(), cr, cg); ledAmbR = cr; ledAmbG = cg;
      ledSet(FX_BREATHE, cr, cg, 0, page == P_POWER ? 2500 : 6000);
      break; }
  }
}
float ledMaster() {
  if (ring || sunriseActive() || (findUntil && (int32_t)(findUntil - millis()) > 0)) return 1.f;
  return LED_MASTER[S.ledLevel % 4];
}

// ═══ Clock-drift correction ═════════════════════════════════════════════════
void driftCorrect(int64_t sleptUs) {
  if (sleptUs <= 0) return;
  R.sleepUsSinceSync += sleptUs;
  if (!R.timeSynced || R.ppm == 0) return;
  R.driftFrac += (float)(sleptUs / 1000.0 * R.ppm * 1e-6);
  int32_t ms = (int32_t)R.driftFrac;
  if (ms == 0) return;
  R.driftFrac -= ms;
  struct timeval tv; gettimeofday(&tv, nullptr);
  int64_t us = (int64_t)tv.tv_sec * 1000000 + tv.tv_usec + (int64_t)ms * 1000;
  tv.tv_sec = us / 1000000; tv.tv_usec = us % 1000000; settimeofday(&tv, nullptr);
}
static int64_t epochUs() { struct timeval tv; gettimeofday(&tv, nullptr); return (int64_t)tv.tv_sec * 1000000 + tv.tv_usec; }

// ═══ Pin parking ════════════════════════════════════════════════════════════
#if SULPHON_BOARD == BOARD_ES3C28P
// Backlight on LEDC, WS2812 on one pin, the audio path owns its pins. PIN_TP_INT and PIN_KEY are the wake sources.
void pinsAwake() {
  gpio_hold_dis((gpio_num_t)PIN_BL);
  pwmBegin(pwmBL); pwmWrite(pwmBL, 0);
  ledWriteRaw(0, 0, 0);
  if (!auUp) { gpio_hold_dis((gpio_num_t)PIN_AMP_EN); pinMode(PIN_AMP_EN, OUTPUT); digitalWrite(PIN_AMP_EN, HIGH); }   // amplifier off until the first tone
}
static void parkCommon() {
  ledsOffNow(); audioStop();
  pwmEnd(pwmBL); pinMode(PIN_BL, OUTPUT); digitalWrite(PIN_BL, LOW);
  neopixelWrite(PIN_NEO, 0, 0, 0);                  // the pin stays with the RMT driver (idle LOW); pinMode() would detach it for good
}
void pinsForLightSleep() {
  parkCommon();
  lightSleepKeep(PIN_BL); lightSleepKeep(PIN_NEO); lightSleepKeep(PIN_AMP_EN);
  lightSleepKeep(PIN_TP_INT); lightSleepKeep(PIN_KEY); lightSleepKeep(PIN_TP_RST);
  lightSleepKeep(TFT_CS); lightSleepKeep(TFT_DC); lightSleepKeep(TFT_SCLK); lightSleepKeep(TFT_MOSI);
}
void pinsForDeepSleep() {
  parkCommon();
  pinMode(TFT_CS, OUTPUT); digitalWrite(TFT_CS, HIGH);
  const uint8_t held[] = {PIN_BL, PIN_NEO, PIN_AMP_EN, PIN_TP_RST, (uint8_t)TFT_CS};
  for (uint8_t p : held) gpio_hold_en((gpio_num_t)p);
  deepHoldDigital(true);
}
void pinsReleaseHolds() {
  pinMode(PIN_BL, OUTPUT); digitalWrite(PIN_BL, LOW);
  const uint8_t held[] = {PIN_BL, PIN_NEO, PIN_AMP_EN, PIN_TP_RST, (uint8_t)TFT_CS};
  for (uint8_t p : held) gpio_hold_dis((gpio_num_t)p);
  deepHoldDigital(false);
}
// Wake sources: a finger on the screen pulls PIN_TP_INT LOW, the BOOT key pulls PIN_KEY LOW.
static void padWakeLightOn()  { gpio_wakeup_enable((gpio_num_t)PIN_TP_INT, GPIO_INTR_LOW_LEVEL); gpio_wakeup_enable((gpio_num_t)PIN_KEY, GPIO_INTR_LOW_LEVEL); }
static void padWakeLightOff() { gpio_wakeup_disable((gpio_num_t)PIN_TP_INT); gpio_wakeup_disable((gpio_num_t)PIN_KEY); }
static esp_err_t padWakeDeep() {                    // both pins are RTC pins (GPIO0..21)
  esp_err_t e = esp_sleep_enable_ext0_wakeup((gpio_num_t)PIN_TP_INT, 0);
  if (e == ESP_OK) e = esp_sleep_enable_ext1_wakeup(1ULL << PIN_KEY, ESP_EXT1_WAKEUP_ALL_LOW);
  return e;
}
// ext0 / ext1 hand both pins to the RTC domain, where the digital pull-ups do not apply: RTC pull-ups are enabled
// and the RTC peripherals stay powered. The touch controller must be in level mode (INT LOW while touched).
static void padPrepDeep() {
  touchLevelMode();
  rtc_gpio_pullup_en((gpio_num_t)PIN_TP_INT); rtc_gpio_pulldown_dis((gpio_num_t)PIN_TP_INT);
  rtc_gpio_pullup_en((gpio_num_t)PIN_KEY);    rtc_gpio_pulldown_dis((gpio_num_t)PIN_KEY);
  esp_sleep_pd_config(ESP_PD_DOMAIN_RTC_PERIPH, ESP_PD_OPTION_ON);
}
#else
void pinsAwake() {                                  // (re)attach PWM outputs
  pwmBegin(pwmR); pwmBegin(pwmG); pwmBegin(pwmBZ);
  pinMode(PIN_BL, OUTPUT);                          // backlight is plain on/off GPIO, never LEDC (see blDrive)
#if !BLUE_TRISTATE
  pwmBegin(pwmB);
#endif
  pwmWrite(pwmR, 0); pwmWrite(pwmG, 0); pwmWrite(pwmBZ, 0);
}
void parkOutputLow(PwmOut& p) { pwmEnd(p); pinMode(p.pin, OUTPUT); digitalWrite(p.pin, LOW); }
void pinsForLightSleep() {
  parkOutputLow(pwmR); parkOutputLow(pwmG); parkOutputLow(pwmBZ); parkOutputLow(pwmBL);
  lightSleepKeep(PIN_LR); lightSleepKeep(PIN_LG); lightSleepKeep(PIN_BUZZ); lightSleepKeep(PIN_BL);
#if BLUE_TRISTATE
  blueRelease(); lightSleepAsInput(PIN_LB, 0);
#else
  parkOutputLow(pwmB); lightSleepKeep(PIN_LB);
#endif
  lightSleepKeep(PIN_TOUCH);
  lightSleepKeep(TFT_CS); lightSleepKeep(TFT_RST); lightSleepKeep(TFT_DC); lightSleepKeep(TFT_SCLK); lightSleepKeep(TFT_MOSI);
}
void pinsForDeepSleep() {
  parkOutputLow(pwmR); parkOutputLow(pwmG); parkOutputLow(pwmBZ); parkOutputLow(pwmBL);
#if BLUE_TRISTATE
  blueRelease();
#else
  parkOutputLow(pwmB);
#endif
  pinMode(TFT_CS, OUTPUT); digitalWrite(TFT_CS, HIGH);
  pinMode(TFT_RST, OUTPUT); digitalWrite(TFT_RST, HIGH);
  const uint8_t held[] = {PIN_LR, PIN_LG, PIN_BUZZ, PIN_BL, (uint8_t)TFT_CS, (uint8_t)TFT_RST};
  for (uint8_t p : held) gpio_hold_en((gpio_num_t)p);
  deepHoldDigital(true);
}
void pinsReleaseHolds() {
  pinMode(PIN_BL, OUTPUT); digitalWrite(PIN_BL, LOW);
  pinMode(PIN_LR, OUTPUT); digitalWrite(PIN_LR, LOW);
  pinMode(PIN_LG, OUTPUT); digitalWrite(PIN_LG, LOW);
  pinMode(PIN_BUZZ, OUTPUT); digitalWrite(PIN_BUZZ, LOW);
  const uint8_t held[] = {PIN_LR, PIN_LG, PIN_BUZZ, PIN_BL};
  for (uint8_t p : held) gpio_hold_dis((gpio_num_t)p);
  gpio_hold_dis((gpio_num_t)TFT_CS); gpio_hold_dis((gpio_num_t)TFT_RST);
  deepHoldDigital(false);
}
static void padWakeLightOn()  { gpio_wakeup_enable((gpio_num_t)PIN_TOUCH, GPIO_INTR_HIGH_LEVEL); }
static void padWakeLightOff() { gpio_wakeup_disable((gpio_num_t)PIN_TOUCH); }
static esp_err_t padWakeDeep() { return esp_deep_sleep_enable_gpio_wakeup(1ULL << PIN_TOUCH, ESP_GPIO_WAKEUP_GPIO_HIGH); }
static void padPrepDeep() {
  gpio_hold_dis((gpio_num_t)PIN_TOUCH);
  pinMode(PIN_TOUCH, INPUT);                          // high-Z, let the TTP223 drive (v10-proven)
  gpio_sleep_set_pull_mode((gpio_num_t)PIN_TOUCH, GPIO_PULLDOWN_ONLY);   // sleep-side pull
}
#endif
// A wake by the pad: GPIO wake (light sleep, C3 deep sleep) or EXT0/EXT1 (ESP32-S3 deep sleep)
static inline bool wokeByPad(esp_sleep_wakeup_cause_t c) { return c == ESP_SLEEP_WAKEUP_GPIO || c == ESP_SLEEP_WAKEUP_EXT0 || c == ESP_SLEEP_WAKEUP_EXT1; }

// ═══ Persistent power diagnostics (flash: survives resets / USB / deep sleep) ═══
// Read with the serial command `diag`. Written at every sleep entry and every timer wake.
struct DiagRec {
  uint32_t magic, awakeS, lightS, deepS, wakes, touchWakes, lightSleeps, deepSleeps, wifiS, ntpTries, n;
  uint32_t at[32]; uint16_t mv[32];
};
#define DIAG_MAGIC 0xD1A60002u
DiagRec D;
uint32_t diagWifiS = 0, diagNtp = 0;
void diagLoad(bool cold) {
  Preferences p; p.begin("sulphd", true);
  size_t got = p.getBytes("d", &D, sizeof D); p.end();
  if (got != sizeof D || D.magic != DIAG_MAGIC) { memset(&D, 0, sizeof D); D.magic = DIAG_MAGIC; }
  diagWifiS = D.wifiS; diagNtp = D.ntpTries;
  if (cold) {                                         // RTC stats were wiped by the reset: restore them
    R.awakeS = D.awakeS; R.lightS = D.lightS; R.deepS = D.deepS; R.wakes = D.wakes; R.touchWakes = D.touchWakes;
    R.lightSleeps = D.lightSleeps; R.deepSleeps = D.deepSleeps;
  }
}
void diagSave() {
  D.awakeS = R.awakeS; D.lightS = R.lightS; D.deepS = R.deepS; D.wakes = R.wakes; D.touchWakes = R.touchWakes;
  D.lightSleeps = R.lightSleeps; D.deepSleeps = R.deepSleeps; D.wifiS = diagWifiS; D.ntpTries = diagNtp;
  uint32_t tot = R.awakeS + R.lightS + R.deepS;
  if (R.vRest > 0 && (!D.n || tot - D.at[D.n > 32 ? 31 : D.n - 1] >= 600)) {
    if (D.n >= 32) { memmove(D.at, D.at + 1, 31 * 4); memmove(D.mv, D.mv + 1, 31 * 2); D.n = 31; }
    D.at[D.n] = tot; D.mv[D.n] = (uint16_t)(R.vRest * 1000); D.n++;
  }
  Preferences p; p.begin("sulphd", false); p.putBytes("d", &D, sizeof D); p.end();
}
static void dStage(uint8_t st) { Preferences q; q.begin("sulphd", false); q.putUChar("stg", st); q.end(); }   // breadcrumb: last deep-sleep step reached
void diagPrint() {
  { Preferences q; q.begin("sulphd", true);
    Serial.printf("DIAG stage=%u bootCause=%u resetReason=%u\n", q.getUChar("stg", 0), q.getUChar("bc", 255), q.getUChar("rr", 255)); q.end(); }
  uint32_t tot = D.awakeS + D.lightS + D.deepS;
  Serial.printf("DIAG total=%lus awake=%lus light=%lus deep=%lus wifi=%lus ntpTries=%lu\n", (unsigned long)tot, (unsigned long)D.awakeS,
                (unsigned long)D.lightS, (unsigned long)D.deepS, (unsigned long)D.wifiS, (unsigned long)D.ntpTries);
  Serial.printf("DIAG wakes=%lu touchWakes=%lu lightSleeps=%lu deepSleeps=%lu awake%%=%.1f\n", (unsigned long)D.wakes, (unsigned long)D.touchWakes,
                (unsigned long)D.lightSleeps, (unsigned long)D.deepSleeps, tot ? 100.0 * D.awakeS / tot : 0.0);
  for (uint32_t i = 0; i < D.n && i < 32; i++) Serial.printf("DIAG v t=%lus mV=%u\n", (unsigned long)D.at[i], (unsigned)D.mv[i]);
}

// ═══ Sleep primitives ═══════════════════════════════════════════════════════
esp_sleep_wakeup_cause_t lightSleep(uint64_t us) {
  touchDetach();
  if (padDown()) { touchAttach(); return ESP_SLEEP_WAKEUP_GPIO; }
  bool tapDown = false;
  padWakeLightOn();
  esp_err_t ge = esp_sleep_enable_gpio_wakeup();
  if (ge != ESP_OK) slog("gpio wake cfg err %d", (int)ge);
  tapDown = padDown();                              // tap already in progress at sleep entry
  esp_sleep_enable_timer_wakeup(us);
  // Serial.flush() removed (v12.1): HWCDC::flush() hangs forever on core 2.0.12 when no
  // host is draining the TX ring (light sleep kills the USB link first) — the first
  // sleep-critical flush froze the whole loopTask: black screen, tap-dead, no WDT.
  int64_t t0 = epochUs();
  esp_err_t e = esp_light_sleep_start();
  int64_t slept = epochUs() - t0;
  esp_sleep_wakeup_cause_t c = e == ESP_OK ? esp_sleep_get_wakeup_cause() : ESP_SLEEP_WAKEUP_UNDEFINED;
  padWakeLightOff();
  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
  bool pad = padDown();
  slog("slp %dms c=%d pin=%d", (int)(slept / 1000), (int)c, pad);
  if (c != ESP_SLEEP_WAKEUP_GPIO && pad) c = ESP_SLEEP_WAKEUP_GPIO;   // pad down post-wake = tap, whatever the cause register says
  touchAttach();
  if (tapDown && c == ESP_SLEEP_WAKEUP_GPIO && pad) {
    G.down = true; G.downT = millis();              // reconstruct the press the ISR missed
  }
  if (e != ESP_OK) { slog("light sleep err %d", (int)e); delay(30); }
  else { R.lightSleeps++; R.lightS += slept / 1000000; driftCorrect(slept); }
  return c;
}
uint64_t sleepBudgetUs() {
  uint64_t us = 30ULL * 60 * 1000000ULL;                      // battery sample cadence
  uint32_t ev = nextEventS(), n = nowS();
  if (ev) { int64_t d = (int64_t)ev - n; if (d < 1) d = 1; us = min<uint64_t>(us, (uint64_t)d * 1000000ULL); }
  if (!R.timeSynced && S.wifiMode != WM_OFF) us = min<uint64_t>(us, 2ULL * 3600 * 1000000ULL);
  return us;
}
bool ntpDue() {
  uint32_t n = nowS();
  if (S.wifiMode == WM_OFF || !wifiSsid[0]) return false;
  if (R.lastNtpTry && n - R.lastNtpTry < min<uint32_t>(2UL * 3600, NTP_EVERY_S)) return false;
  uint32_t every = R.ppm != 0 ? 2 * NTP_EVERY_S : NTP_EVERY_S;   // a learned drift correction halves the sync rate
  return !R.timeSynced || n - R.lastNtp > every;
}
void headlessNtp() {
  startNetTask();
  netOffReq = false; netNeedNtp = true; R.lastNtpTry = nowS(); diagNtp++;
  uint32_t t = millis(), wifiT0 = t;
  while ((netNeedNtp || netState == NET_CONNECTING) && millis() - t < 45000) delay(40);
  netOffReq = true; t = millis();
  while (netState != NET_OFF && netState != NET_FAIL && millis() - t < 2500) delay(20);
  diagWifiS += (millis() - wifiT0) / 1000;
  if (shiftPending) applyShift();
}
void enterDeepSleep(uint64_t us) {                  // returns only if it could not sleep
  dStage(1);
  touchDetach();
  uint32_t t = millis();
  while (padDown() && millis() - t < 3000) delay(10);
  if (padDown()) { dStage(11); touchAttach(); return; }
  dStage(2);
  if (settingsDirty) saveSettingsNow();
  dStage(3);
  displaySleep();
  dStage(4);
  pinsForDeepSleep();
  dStage(5);
  padPrepDeep();
  delay(30);                                          // let the pad/pull settle (v10 had 20 ms)
  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
  esp_err_t e = padWakeDeep();
  if (e != ESP_OK) {
    dStage(12); slog("deep wake rejected %d", (int)e);
    pinsReleaseHolds(); pinsAwake(); touchAttach(); return;
  }
  if (us) esp_sleep_enable_timer_wakeup(us);
  if (padDown()) {                                    // straggler press while arming — abort, don't sleep-cycle
    delay(30);                                        // TTP223 output-lag guard
    if (padDown()) {
      pinsReleaseHolds(); pinsAwake(); if (displayUp) displayWake(); touchAttach(); return;
    }
  }
  R.deepSleeps++; R.sleepStartUs = epochUs(); diagSave();
  dStage(6);
  Serial.printf("[sleep] deep %llus\n", (unsigned long long)(us / 1000000ULL));
  delay(4);
  esp_deep_sleep_start();
}

// ═══ Headless chime (from deep-sleep timer wake, screen stays dark) ═════════
void headlessChime() {
  sndOutOn();
  struct tm t; localNow(t); R.lastChimeHour = t.tm_hour;
  JINGLE(SFX_HOUR);
  uint32_t s = millis(); while (snd.active && millis() - s < 1500) { sndUpdate(); delay(2); }
  sndStop(); sndOutOff();
}

// ═══ Sleep cycle (from the awake loop) ══════════════════════════════════════
uint32_t awakeSince = 0;
void accountAwake() { uint32_t n = millis(); R.awakeS += (n - awakeSince) / 1000; awakeSince = n - (n - awakeSince) % 1000; }
void sleepCycle() {
  uint32_t t = millis();
  blTarget = 0;
  while (blCur > .5f && millis() - t < 500) { blUpdate(); ledUpdate(0); delay(8); }
  blSnap(0); ledsOffNow(); sndStop();
  displaySleep();                       // SLPIN now, while the SPI bus is known alive (after a light sleep it may not be,
                                        // so the old "SLPIN after 60 s" could silently never reach the panel). Every
                                        // resume runs displayInitFull() anyway, so the 60 s awake-panel tier bought nothing.
  netOffReq = true; t = millis();
  while (netState != NET_OFF && netState != NET_FAIL && millis() - t < 2500) delay(20);
  if (settingsDirty) saveSettingsNow();
  accountAwake();
  pw = PW_OFF;
  slog("sc enter");
  pinsForLightSleep();
  delay(40); battSample(true); diagSave();
  uint32_t offStart = millis(); int64_t offStartUs = epochUs(); bool deepAllowed = true;
  int fails = 0;
  for (;;) {
    accountAwake();                                    // work done between sleeps (samples, flash, chime, NTP) is awake time
    uint64_t us = sleepBudgetUs();
    int64_t el = (epochUs() - offStartUs) / 1000;
    if (!R.panelAsleep) {                              // instant-wake tier
      if (el >= 60000) displaySleep(); else us = min<uint64_t>(us, (uint64_t)(60000 - el) * 1000ULL);
    }
    uint16_t dm = DEEP_AFTER[S.deepIdx];
    if (dm && deepAllowed) {
      int64_t lim = (int64_t)dm * 1000;
      if (el >= lim) { enterDeepSleep(sleepBudgetUs()); deepAllowed = false; pinsForLightSleep(); continue; }
      us = min<uint64_t>(us, (uint64_t)(lim - el) * 1000ULL);
    }
    if (us < 20000) us = 20000;
    esp_sleep_wakeup_cause_t c = lightSleep(us);
    awakeSince = millis();                             // the light sleep itself was counted in lightS
    bool padNow = c == ESP_SLEEP_WAKEUP_UNDEFINED && padDown();
    if (c == ESP_SLEEP_WAKEUP_GPIO || padNow) { R.touchWakes++; break; }
    if (c == ESP_SLEEP_WAKEUP_UNDEFINED) {            // lightSleep() failed without waking
      if (++fails >= 10) { slog("sleep fail cap, waking"); break; }
    } else fails = 0;
    R.wakes++;
    battSample(true); diagSave();
    if (chimeDue()) {
      sndOutOn(); serviceEvents();
      if (!ring) { uint32_t s = millis(); while (snd.active && millis() - s < 1500) { sndUpdate(); delay(2); } sndStop(); sndOutOff(); }   // an alarm that started in the same second keeps its tone
    }
    serviceEvents();
    if (ntpDue()) { headlessNtp(); serviceEvents(); }  // an alarm that came due during the sync (up to 47 s) still rings
    if (ring || wakeRequest || sunriseActive()) break;
    (void)offStart;
  }
  // ── resume: picture first, then light ──
  uint32_t w0 = millis();
  pinsAwake();
  slog("sc resume pin=%d", (int)padDown());
  netOffReq = false;
  displayInitFull();                    // SLPOUT alone left a white screen after light sleep: re-init the panel on every wake
  touchSwallowCurrent();
  pw = PW_ON; lastAct = millis(); wakeRequest = false; awakeSince = millis();
  nightEvaluate();
  renderFrame();
  bootWakeMs = millis() - w0;
  blTarget = blTargetOn();
  netRequestSmart();
}

bool battCritical();
void powerManage() {
  if (wakeRequest) { wakeRequest = false; lastAct = millis(); if (pw != PW_ON) pw = PW_ON; blTarget = blTargetOn(); }
  float sp;
  if (sunriseActive(&sp)) {
    if (pw != PW_ON) { page = P_CLOCK; transDir = 0; }
    pw = PW_ON; lastAct = millis(); blTarget = 255; return;      // backlight is on/off only: full on, the scene does the fading
  }
  if (ring || otaActive || otaWindowOpen() || (wakePrevStart && millis() - wakePrevStart < 20000) || netState == NET_PORTAL || netPortalReq || (page == P_BREATHE && breathRun) ||
      (findUntil && (int32_t)(findUntil - millis()) > 0)) {
    lastAct = millis(); pw = PW_ON; blTarget = ring ? 255 : blTargetOn(); return;
  }
  if (pw == PW_ON) blTarget = blTargetOn();
  uint16_t to = TIMEOUTS[battCritical() ? 0 : S.timeoutIdx];   // critical battery: shortest timeout, without changing the setting
  if (page == P_GAME && fl.started && fl.alive) to = max<uint16_t>(to, 30);
  if (!to || G.down) return;
  uint32_t idle = millis() - lastAct;
  if (pw == PW_ON && idle > to * 1000UL) { pw = PW_DIM; blTarget = min(blTargetOn(), (float)BL_DIM); }
  else if (pw == PW_DIM && idle > to * 1000UL + 4000) {
    if (netBusy && idle < to * 1000UL + 15000) return;
    sleepCycle();
  }
}
