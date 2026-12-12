#pragma once
/* ═══════════════════════════════════════════════════════════════════════════
   s_actions.h — what every gesture does on every page
   ═══════════════════════════════════════════════════════════════════════════ */
enum { PW_ON = 0, PW_DIM, PW_OFF };
volatile uint8_t pw = PW_ON;
uint32_t lastAct = 0;
volatile bool netNeedNtp = false, netNeedWx = false, netWxForced = false, netNtpForced = false, netPortalReq = false, netOffReq = false, netBusy = false;
volatile const char* netToastMsg = nullptr;
char wifiSsid[33] = "", wifiPass[65] = "";            // fixed buffers: read by the network task while the main task may store new ones
bool repairRequest = false;
extern uint8_t ledAmbR, ledAmbG;   // defined in s_power.h
volatile bool netPortalCancel = false;

float blTargetOn();
void activity() {
  lastAct = millis();
  if (pw == PW_DIM) { G.ignoreUp = true; pw = PW_ON; blTarget = blTargetOn(); }
}
void netRequestWeather(bool forced) {
  if (S.wifiMode == WM_OFF) { toast("Wi-Fi is off (Settings)"); return; }
  netWxForced = forced; netNeedWx = true;
  if (forced) toast("Fetching weather...");
}
void netRequestSmart() {
  if (S.wifiMode == WM_OFF) return;
  uint32_t n = nowS();
  if (!R.timeSynced || n - R.lastNtp > 6UL * 3600) netNeedNtp = true;
  if (!R.wx.valid || n - R.lastWx > 30UL * 60) netNeedWx = true;
}

// ─── Alarm editor ───────────────────────────────────────────────────────────
void editTap(uint8_t n) {
  Alarm& a = S.al[alSel];
  if (editField == 0) a.h = (a.h + (n == 1 ? 1 : n == 2 ? 23 : 12)) % 24;
  else if (editField == 1) a.m = (a.m + (n == 1 ? 1 : n == 2 ? 10 : 55)) % 60;
  else {
    int cur = 0; for (int i = 0; i < 4; i++) if (DAYS_PRESET[i] == a.days) cur = i;
    a.days = DAYS_PRESET[(cur + (n == 1 ? 1 : 3)) % 4];
  }
  alarmRearm(alSel); markSettings();
}
void editAdvance() {
  if (++editField > 2) {
    editMode = false; S.al[alSel].on = true; markSettings();
    uint32_t n = nowS(), e = alarmNextOne(alSel, n); char b[32];
    if (e) { uint32_t d = e - n; snprintf(b, sizeof b, "Rings in %luh %02lum", (unsigned long)(d / 3600), (unsigned long)(d / 60 % 60)); toast(b, 2500); }
    else toast("Alarm saved");
    SFX(SFX_DONE);
  }
}

// ─── Settings ───────────────────────────────────────────────────────────────
void settingChange(uint8_t i, int d) {
  switch (i) {
    case ST_TIMEOUT: S.timeoutIdx = (S.timeoutIdx + 5 + d) % 5; break;
    case ST_THEME:   S.theme = (S.theme + THEME_N + d) % THEME_N; applyTheme(); break;
    case ST_FACE:    S.face = (S.face + FACE_N + d) % FACE_N; break;
    case ST_BUDDY:   buddyOn = !buddyOn; prefs.putUChar("buddy", buddyOn ? 1 : 0); break;
    case ST_24H:     S.h24 = !S.h24; break;
    case ST_WIFI:    S.wifiMode = (S.wifiMode + 3 + d) % 3; if (S.wifiMode != WM_OFF) netRequestSmart(); break;
    case ST_VOLUME:  S.volume = (S.volume + 4 + d) % 4; if (S.volume) sndPlay(SFX_START, 2, false, VOL_LEVEL[S.volume]); break;
    case ST_TONE:    S.tone = (S.tone + TONE_N + d) % TONE_N; sndPlay(TONES[S.tone].n, TONES[S.tone].len, false, VOL_LEVEL[max<uint8_t>(S.volume, 1)]); break;
    case ST_SUNRISE: S.sunrise = !S.sunrise; break;
    case ST_CHIME:   S.chime = !S.chime; break;
    case ST_CLICKS:  S.clicks = !S.clicks; break;
    case ST_LEDS:    S.ledLevel = (S.ledLevel + 4 + d) % 4; S.leds = S.ledLevel > 0; break;
    case ST_DEMO:    builderDemo(!bdDemo); break;
    case ST_WIFISETUP: netPortalReq = true; toast("Join Wi-Fi: " AP_NAME, 3000); break;
    case ST_OTA:                                          // Web panel: on-demand control page, auto-closes
      if (otaWindowUntil && (int32_t)(otaWindowUntil - millis()) > 0) { otaWindowUntil = 0; toast("Web panel closed"); break; }
      if (!wifiSsid[0]) { netPortalReq = true; toast("Join Wi-Fi: " AP_NAME, 3000); break; }   // no network yet: set one up first
      otaWindowUntil = millis() + 10UL * 60 * 1000; panelSeen = false; toast("Panel opens at " HOSTNAME ".local", 3500); break;
    case ST_RESETSTATS:
      R.boots = R.wakes = R.lightSleeps = R.deepSleeps = R.touchWakes = 0; R.awakeS = R.lightS = R.deepS = 0;
      R.rate = 0; R.iAvg = 0; R.histN = 0; R.anchorEp = 0; batSaveNow(); toast("Stats cleared"); break;
    case ST_RESTART: saveSettingsNow(); toast("Restarting..."); renderFrame(); delay(400); ESP.restart(); break;
  }
  setFlashAt = millis();
  markSettings();
}

// ─── Gestures ───────────────────────────────────────────────────────────────
// A full-screen web-panel / Wi-Fi-setup page is showing: any tap or hold closes it.
bool overlayDismiss() {
  if (wakePrevStart) { wakePrevStart = 0; return true; }
  if (doodleOn()) { doodleShow = false; return true; }
  if (sunriseActive()) { sunCancelAlarm = alarmNext(nowS()); toast("Wake light skipped"); return true; }
  if (otaWindowOpen() && !otaActive && !panelSeen) { otaWindowUntil = 0; toast("Web panel closed"); return true; }
  if (netState == NET_PORTAL || netPortalReq) { netPortalCancel = true; netPortalReq = false; toast("Wi-Fi setup closed"); return true; }
  return false;
}
void onPress() {
  if (page == P_GAME && !ring && pw == PW_ON) flFlap();
}
void radarTap(uint8_t n);                                    // s_radar.h
void onTap(uint8_t n) {
  if (ring) { if (ring == RING_ALARM) snoozeRing(); else stopRing(); return; }
  if (overlayDismiss()) return;
  tapFxAt = millis(); buddyTap();
  if (page == P_GAME) return;                               // handled on press
  if (S.leds && !nightNow) ledFlash(ledAmbR, ledAmbG, 0);
  SFX(SFX_TAP);
  switch (page) {
    case P_CLOCK:
      if (n == 1) faceTap();
      else if (n == 2) { S.h24 = !S.h24; markSettings(); toast(S.h24 ? "24-hour" : "12-hour"); }
      else if (n == 3) { S.face = (S.face + 1) % FACE_N; markSettings(); toast(FACE_TXT[S.face]); }
      break;
    case P_WEATHER: if (n == 1) wxView = (wxView + 1) % 4; else buddyErrand(ER_STOMP, 40, SB + 20, [] { netRequestWeather(true); }); break;
    case P_FOCUS:
      if (n == 1) buddyErrand(ER_STOMP, 80, SB + 14, [] { pomToggle(); });
      else if (n == 2) buddyErrand(ER_PUNCH, 80, SB + 52, [] { pomReset(); toast("Focus reset"); }); else { pomAdvance(false); toast(PH_TXT[R.pomPhase]); }
      break;
    case P_TIMER:
      if (R.tmrState == TS_IDLE) {                           // Buddy punches +1m / +5m, stomps on start
        if (n == 1) buddyErrand(ER_PUNCH, 30, SB + 80, [] { timerAdd(60); });
        else if (n == 2) buddyErrand(ER_PUNCH, 80, SB + 80, [] { timerAdd(300); });
        else if (R.tmrSet > 0) buddyErrand(ER_STOMP, 130, SB + 73, [] { timerStart(); });
        else toast("Set a time first");
      }
      else if (n == 1) buddyErrand(ER_STOMP, 80, SB + 12, [] {   // he stomps on the numbers to pause / resume
        if (R.tmrState == TS_RUN) { R.tmrRemain = max<int32_t>(0, R.tmrEnd - nowS()); R.tmrState = TS_PAUSE; }
        else if (R.tmrState == TS_PAUSE) { R.tmrEnd = nowS() + R.tmrRemain; R.tmrState = TS_RUN; }
      });
      else buddyErrand(ER_PUNCH, 80, SB + 30, [] { R.tmrState = TS_IDLE; R.tmrSet = 0; R.tmrRemain = 0; toast("Timer cleared"); });
      break;
    case P_STOPWATCH:
      if (n == 1) buddyErrand(ER_STOMP, 62, SB + 12, [] {    // Buddy stomps start / stop, punches reset and lap
        if (R.swRun) { R.swAcc += nowMs() - R.swStart; R.swRun = false; } else { R.swStart = nowMs(); R.swRun = true; } });
      else if (n == 2) buddyErrand(ER_PUNCH, 62, SB + 30, [] { R.swRun = false; R.swAcc = 0; R.lapN = 0; memset(R.laps, 0, sizeof(R.laps)); });
      else if (R.swRun) { R.laps[2] = R.laps[1]; R.laps[1] = R.laps[0]; R.laps[0] = swElapsed(); if (R.lapN < 250) R.lapN++; }
      break;
    case P_ALARMS:
      if (editMode) { editTap(n); break; }
      if (n == 1) alSel = (alSel + 1) % ALARM_N;
      else if (n == 2) { uint8_t i = alSel;                  // Buddy punches the switch
        buddyErrand(ER_PUNCH, 147, SB + 1 + i * 27 + 12, [i] { S.al[i].on = !S.al[i].on; alarmRearm(i); markSettings(); toast(S.al[i].on ? "Alarm on" : "Alarm off"); }); }
      else { editMode = true; editField = 0; toast("tap + \x07 2x jump \x07 hold next", 2400); }
      break;
    case P_WORLD: S.citySet = (S.citySet + 1) % CITYSET_N; cityOffSet = 255; markSettings(); break;
    case P_CALENDAR: if (n == 1) calOffset--; else if (n == 2) calOffset++; else calOffset = 0; break;
    case P_BREATHE:
      if (n == 1) { breathRun = !breathRun; breathT0 = millis(); breathCycles = 0; }
      else { S.breathPat = (S.breathPat + 1) % BREATH_N; breathT0 = millis(); markSettings(); toast(BREATH[S.breathPat].name); }
      break;
    case P_POWER: buddyErrand(ER_PUNCH, 80, H - 14, [] { battSample(false); toast("Measured"); }); break;
    case P_RADAR: radarTap(n); break;
    case P_SETTINGS:
      if (n == 1) setSel = (setSel + 1) % SET_N;
      else if (n == 2) {                                     // Buddy punches the value and it changes
        char b[24]; settingValue(setSel, b, sizeof b); int vy = SB + 1 + setSel * 16 - (int)setScroll + 8;
        uint8_t sel = setSel; buddyErrand(ER_PUNCH, 152 - spr.textWidth(b, 2) / 2, vy, [sel] { settingChange(sel, +1); });
      }
      else setSel = (setSel + SET_N - 1) % SET_N;
      break;
    default: break;
  }
}
void onHold(int dir) {
  if (ring) { stopRing(); return; }
  if (overlayDismiss()) return;
  if (editMode && page == P_ALARMS) { editAdvance(); return; }
  if (page == P_BREATHE) breathRun = false;
  goPage(page + dir, dir);
}
void onRepair() { repairRequest = true; }
