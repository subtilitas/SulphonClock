/* ═══════════════════════════════════════════════════════════════════════════
     ███████╗██╗   ██╗██╗     ██████╗ ██╗  ██╗ ██████╗ ███╗   ██╗
     ██╔════╝██║   ██║██║     ██╔══██╗██║  ██║██╔═══██╗████╗  ██║
     ███████╗██║   ██║██║     ██████╔╝███████║██║   ██║██╔██╗ ██║
     ╚════██║██║   ██║██║     ██╔═══╝ ██╔══██║██║   ██║██║╚██╗██║
     ███████║╚██████╔╝███████╗██║     ██║  ██║╚██████╔╝██║ ╚████║   OS v12
     ╚══════╝ ╚═════╝ ╚══════╝╚═╝     ╚═╝  ╚═╝ ╚═════╝ ╚═╝  ╚═══╝   by Ishaan

   Boards (selected in s_config.h, default: by the chip the sketch is compiled for)
     ESP32-C3 SuperMini · ST7735 160×128 · TTP223 · RGB LED · buzzer · 900 mAh
     LCDWIKI ES3C28P: ESP32-S3 · ILI9341V 320×240 · FT6336G touch · ES8311 codec · WS2812
   Target: ESP32 Arduino core 2.0.12

   Files in this sketch folder
     s_config.h   ← your settings (pins, battery, location)
     s_compat.h   core 2/3 + library-version shims
     s_core.h     data model, persistence, time, log
     s_canvas.h   drawing surface: maps the 160×128 layout onto the panel resolution
     s_hw.h       backlight, RGB engine (tri-state blue), sound, fuel gauge
     s_touch.h    gesture engine
     s_apps.h     alarms, focus, timer, astronomy, chime, night, game logic
     s_gfx.h      render primitives & art
     s_faces.h    12 clock faces
     s_builder.h  the Builder face (a worker rebuilds the time) and Buddy (he lives on every page)
     s_pages.h    all other pages, overlays, compositor
     s_actions.h  gesture → action mapping
     s_net.h      Wi-Fi task, NTP+drift, weather, web panel, OTA
     s_radar.h    Wi-Fi scope (CSI waterfall, signal)
     s_power.h    sleep state machine, fast display resume
     s_console.h  serial command line
   ═══════════════════════════════════════════════════════════════════════════ */
#include "s_config.h"
#include <Arduino.h>
#include <WiFi.h>
#include <WiFiManager.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <ArduinoOTA.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include <SPI.h>
#include <TFT_eSPI.h>
#include <time.h>
#include <sys/time.h>
#include <math.h>
#include <stdarg.h>
#include <algorithm>
#include "esp_sntp.h"
#include "esp_sleep.h"
#include "driver/rtc_io.h"
#include "esp_wifi.h"
#include "esp_timer.h"
#include "driver/gpio.h"
#include "soc/soc_caps.h"
#include "soc/gpio_reg.h"
#include "logo.h"

#include "s_compat.h"
#include "s_core.h"
#include "s_canvas.h"
#include "s_hw.h"
#include "s_touch.h"
#include "s_apps.h"
#include "s_gfx.h"
#include "s_qr.h"
#include "s_faces.h"
#include "s_pages.h"
#include "s_actions.h"
#include "s_http.h"
#include "s_net.h"
#include "s_radar.h"
#include "s_power.h"
#include "s_console.h"

#if SULPHON_BOARD == BOARD_ES3C28P && !defined(BOARD_HAS_PSRAM) && !defined(SULPHON_SIM)
  #error "ES3C28P: enable PSRAM (Tools > PSRAM > OPI PSRAM). The two 320x240 frame buffers (307 kB) do not fit in internal RAM next to Wi-Fi."
#endif
#if TFT_WIDTH != NH || TFT_HEIGHT != NW
  #error "TFT_eSPI is not using the Sulphon setup for this board (User_Setup.h / User_Setup_ES3C28P.h, see README)"
#endif

bool battCritical() { return R.hasBatt && !R.charging && R.soc >= 0 && R.soc < 3; }

// ═══════════════════════════════════════════════════════════════════════════
void setup() {
  int64_t tBoot = esp_timer_get_time();
  bootCause = esp_sleep_get_wakeup_cause();
  bool cold = (R.magic != RT_MAGIC);
  if (cold) runtimeDefaults();
  R.boots++;
  Serial.begin(115200);
  Serial.setTxTimeoutMs(0);   // core 2.0.12 HWCDC: never block on TX when no host is attached
  prefs.begin("sulphon", false);
  loadSettings();
  applyTZ();
  if (cold) { R.rate = prefs.getFloat("rate", 0); R.ppm = prefs.getFloat("ppm", 0); R.pomRemain = pomLen(PH_FOCUS); }
  if (!cold && R.sleepStartUs && bootCause != ESP_SLEEP_WAKEUP_UNDEFINED) {
    int64_t slept = epochUs() - R.sleepStartUs;
    if (slept > 0) { R.deepS += slept / 1000000; driftCorrect(slept); }
    R.sleepStartUs = 0;
  }
  diagLoad(cold);
  if (cold) batLoad();
  { Preferences q; q.begin("sulphd", false); q.putUChar("bc", (uint8_t)bootCause); q.putUChar("rr", (uint8_t)esp_reset_reason()); q.end(); }
  analogSetAttenuation(ADC_11db);
  touchHwInit();
  credsLoad();

  // ── Timer wake from deep sleep: do the job in the dark, sleep again ──────
  if (bootCause == ESP_SLEEP_WAKEUP_TIMER && !cold) {
    R.wakes++;
    pw = PW_OFF;                                       // headless: keeps netWantStay() false (no web/OTA bring-up)
    battSample(true);
    if (!eventDue()) {
      if (chimeDue()) headlessChime();
      if (ntpDue()) headlessNtp();
      if (!eventDue()) { accountAwake(); enterDeepSleep(sleepBudgetUs()); }   // count the headless wake as awake time
    }
    // something is due → continue into a full wake
  }
  if (wokeByPad(bootCause)) R.touchWakes++;

  // ── Display bring-up (v10 order: pins → panel, BEFORE any PWM machinery) ─
  // After a deep-sleep wake try the fast resume (SLPOUT only, ~5 ms) so the
  // panel config in GRAM is reused; otherwise a full init. Never move this
  // below pinsAwake/LEDC — that re-introduces the flaky stuck-white boot bug.
  pinsReleaseHolds();
  bool fast = false;
  if (!cold && bootCause != ESP_SLEEP_WAKEUP_UNDEFINED && displayFastResume()) fast = true;
  else displayInitFull();

  // ── Full wake ──────────────────────────────────────────────────────────
  setCpuFrequencyMhz(CPU_MHZ);
  pinsAwake(); blSnap(0);
#if !HAS_TOUCHSCREEN
  lightSleepKeep(PIN_TOUCH);
#endif
#if SULPHON_BOARD == BOARD_C3_SUPERMINI
  if (cold) autoRepArm = true;
#endif
  spr.setColorDepth(16);
  spriteOk = spr.createSprite(W, H) != nullptr;
  if (!spriteOk) slog("sprite alloc failed");
  touchAttach();
  randomSeed(esp_random());
  page = (R.page < P_COUNT && pageVisible(R.page)) ? R.page : (uint8_t)P_CLOCK;
  if (R.pomState == PS_IDLE) R.pomRemain = pomLen(R.pomPhase);
  webSetup();
  startNetTask();
  netOffReq = false;
  battSample(false);
  nightEvaluate();
  if (cold) {
    slog("Power on, v" FW_VERSION); bootAnimation();
    // The first init after power-on leaves this panel with stray off-colour pixels (a re-init ~3 s later always fixed
    // them, see autoRep in loop()). Do that repair now, while the screen is still dark from the boot animation, so the
    // first clock frame is already clean. The 3.4 s repair stays as a backup; both are invisible (black, then redrawn).
#if SULPHON_BOARD == BOARD_C3_SUPERMINI
    tftBusRestart(); tftPanelInit(); frameInvalidate();
#endif
  }
  else slog("%s wake (%s)", wokeByPad(bootCause) ? "Touch" : bootCause == ESP_SLEEP_WAKEUP_TIMER ? "Timer" : "Reset", fast ? "fast" : "init");
  pw = PW_ON; lastAct = millis();                     // awakeSince keeps counting from boot (setup time is awake time)
  touchSwallowCurrent();
  renderFrame();
  bootWakeMs = (uint32_t)((esp_timer_get_time() - tBoot) / 1000);
  blTarget = blTargetOn();
  netRequestSmart();
  Serial.printf("[boot] Sulphon OS %s core %s cause=%d boot#%lu heap=%u first frame %lums\n", FW_VERSION, CORE_STR,
                (int)bootCause, (unsigned long)R.boots, (unsigned)ESP.getFreeHeap(), (unsigned long)bootWakeMs);
}

// ═══════════════════════════════════════════════════════════════════════════
void loop() {
  if (shiftPending) applyShift();
  static bool autoRep = false;                       // safety net: one-shot repair on cold boots
  if (autoRepArm && !autoRep && millis() > 3400) {
    autoRep = true; autoRepArm = false;
    R.panelAsleep = false;
    tftSpi(tft, 0).begin(TFT_SCLK, TFT_MISO, TFT_MOSI, TFT_CS);
    tftPanelInit(); frameInvalidate();
    slog("auto-repair at %lums", (unsigned long)millis());
    renderFrame();
  }
  if (netToastMsg) { toast((const char*)netToastMsg); netToastMsg = nullptr; }
  if (repairRequest) {
    repairRequest = false; displayInitFull(); page = P_CLOCK; transDir = 0; editMode = false;
    toast("Display re-initialised"); slog("Display repaired");
  }
  if (findRequest) { findRequest = false; findUntil = millis() + 6000; wakeRequest = true; sndPlay(T_ARCADE, 6, false, 128); }
  if (testRingRequest) { testRingRequest = false; startRing(RING_ALARM, 0); }
  if (webTapReq) { int8_t r = webTapReq; webTapReq = 0; lastAct = millis(); if (r > 0) onTap(r); else onHold(r == -1 ? 1 : -1); }

  // expired one-shot deadlines are cleared, so they cannot match again when millis() wraps (49.7 days)
  if (findUntil && (int32_t)(findUntil - millis()) <= 0) findUntil = 0;
  if (wakePrevStart && millis() - wakePrevStart >= 20000) wakePrevStart = 0;
  if (tlAt && millis() - tlAt >= TL_MS) tlAt = 0;
  if (doodleShow && millis() - doodleAt >= DOODLE_MS) doodleShow = false;
  if (toastMsg[0] && millis() - toastAt > toastDur) toastMsg[0] = 0;

  touchProcess();
  serviceEvents();
  ringUpdate();
  sndUpdate();
  audioService();
  ledAuto(); ledUpdate(ledMaster());
  blUpdate();

  static uint32_t lb = 0, lr = 0, la = 0;
  uint32_t now = millis();
  if (now - lb > 15000) {
    lb = now; battSample(false);
    if (R.hasBatt && !R.charging && battPct() <= 10 && !R.lowWarned) { R.lowWarned = true; JINGLE(SFX_LOWBAT); toast("Battery low", 3000); slog("Battery low %u%%", battPct()); }
    if (R.charging || battPct() > 20) R.lowWarned = false;
  }
  if (now - lr > 30UL * 60 * 1000) { lr = now; battSample(pw != PW_ON); }   // a rested reading only while the screen is off
  if (now - la > 10000) { la = now; accountAwake(); }
  static uint32_t lw = 0; static bool lwInit = false;  // Wi-Fi-on seconds (power diagnostics)
  if (!lwInit) { lwInit = true; lw = now; }            // (old `lw = now | 1` made now - lw wrap to ~4e9 -> garbage)
  else if ((int32_t)(now - lw) >= 1000) {
    uint32_t d = now - lw;
    if (d < 5000 && (netState == NET_CONNECTING || netState == NET_ONLINE || netState == NET_PORTAL)) diagWifiS += d / 1000;   // gaps > 5 s = a sleep, not Wi-Fi time
    lw = now - d % 1000;
  }
  if (settingsDirty && now - settingsDirtyAt > 3000) saveSettingsNow();
  consolePoll();
  radarService();

  uint32_t fi = pw == PW_ON ? 10 : 120;                    // up to ~100 fps on (dirty-span push keeps frames cheap), ~8 fps dimmed
  buddyService();                                          // an errand's action runs here, outside the frame
  if (now - lastFrameMs >= fi) renderFrame();
  { static bool critShown = false; bool crit = battCritical();   // the 10 s screen timeout is applied in powerManage, the saved setting stays
    if (crit && !critShown) toast("Battery critical", 3000);
    critShown = crit; }
  powerManage();
  vTaskDelay(1);
}
