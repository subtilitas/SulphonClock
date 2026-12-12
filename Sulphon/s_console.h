#pragma once
/* ═══════════════════════════════════════════════════════════════════════════
   s_console.h — Serial Monitor command line (115200 baud, newline)
   ═══════════════════════════════════════════════════════════════════════════ */
#if SERIAL_CONSOLE
char conBuf[96]; uint8_t conLen = 0;
static const int CONSOLE_PINS[] = { CONSOLE_PIN_LIST };

void conStatus() {
  struct tm t; localNow(t); char b[40], e[24];
  strftime(b, sizeof b, "%Y-%m-%d %H:%M:%S", &t); battEstimate(e, sizeof e);
  Serial.printf("time   %s %s (synced %d, ppm %+.0f)\n", b, S.tz, R.timeSynced, R.ppm);
  Serial.printf("ntp    server %s  last source %s  last sync %lu s ago\n", ntpHost, ntpLastSrc[0] ? ntpLastSrc : "-", R.lastNtp ? (unsigned long)(nowS() - R.lastNtp) : 0UL);
  Serial.printf("batt   %u%%  %.3fV live  %.3fV rest  %s  avg %.2fmA\n", battPct(), R.vLive, R.vRest, e, battAvgMa());
  Serial.printf("power  boots %lu wakes %lu light %lu deep %lu touch %lu | awake %lus light %lus deep %lus\n",
    (unsigned long)R.boots, (unsigned long)R.wakes, (unsigned long)R.lightSleeps, (unsigned long)R.deepSleeps,
    (unsigned long)R.touchWakes, (unsigned long)R.awakeS, (unsigned long)R.lightS, (unsigned long)R.deepS);
  Serial.printf("wifi   mode %s  state %u  ssid '%s'  ip %s\n", WIFI_TXT[S.wifiMode], netState, wifiSsid, ipStr);
  Serial.printf("sys    heap %u  min %u  fps %.0f (render %.1f ms, push %.1f ms)  last wake %lums\n", (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMinFreeHeap(), fps, frameRenderUs / 1000.f, framePushUs / 1000.f, (unsigned long)bootWakeMs);
  for (int i = 0; i < ALARM_N; i++) { char d[16]; Serial.printf("alarm%d %s %02d:%02d %s\n", i + 1, S.al[i].on ? "ON " : "off", S.al[i].h, S.al[i].m, daysText(S.al[i].days, d, sizeof d)); }
}
void conExec(char* l) {
  char* cmd = strtok(l, " "); if (!cmd) return;
  lastAct = millis(); wakeRequest = true;                      // any command keeps the clock awake (recording sessions)
  char* a1 = strtok(nullptr, " "); char* a2 = strtok(nullptr, " "); char* a3 = strtok(nullptr, "");
  if (!strcmp(cmd, "help")) {
    Serial.println("status | log | alarm <1-4> <hh:mm> [on|off] | wifi <ssid> <pass> | wifimode <0-2>\n"
                   "tz <posix> | loc <lat> <lon> | bright <1-5> | theme <0-6> | face <0-9> | page <0-15>\n"
                   "note <text> | ring | find | wake [hour] | sync | ntp [host] | weather | sleep | reboot | factory\n"
                   "snap | sky <elev|off> [wx 0-7] | radar | panel | mute <0|1>");
  } else if (!strcmp(cmd, "status")) conStatus();
  else if (!strcmp(cmd, "diag")) { diagSave(); diagPrint(); }
  else if (!strcmp(cmd, "snap")) {                                  // raw frame: "SNAP w h\n" + w*h*2 bytes (sprite order) + "\nEND\n"
    uint16_t* p = (uint16_t*)spr.getPointer();
    if (!p) { Serial.println("no sprite"); return; }
    Serial.setTxTimeoutMs(250); Serial.flush();                    // the loop is blocked here, so the sprite cannot change mid-send
    Serial.printf("SNAP %d %d\n", FBW, FBH);
    const uint8_t* b = (const uint8_t*)p; size_t n = (size_t)FBW * FBH * 2, o = 0;
    int stall = 0;
    while (o < n && stall < 20) { size_t k = min((size_t)256, n - o), w = Serial.write(b + o, k); o += w; stall = w ? 0 : stall + 1; }
    Serial.print("\nEND\n"); Serial.flush(); Serial.setTxTimeoutMs(0);
  }
  else if (!strcmp(cmd, "radar")) {                                  // radar | radar on | radar log <seconds>
    if (a1 && !strcmp(a1, "on")) { goPage(P_RADAR, 1); rdArmed = true; rdEnterAt = millis(); rdBase = 0; rdStartAt = millis(); }
    else if (a1 && !strcmp(a1, "log")) rdLogUntil = millis() + (a2 ? atoi(a2) : 30) * 1000UL;
    else radarPrint();
  }
  else if (!strcmp(cmd, "pin") && a1) {                              // pin <gpio> <0|1> drives a pin directly (LED tests); "pin reset" restores
    if (!strcmp(a1, "reset")) { pinsAwake(); Serial.println("pins restored"); }
    else {
      int g = atoi(a1); bool okPin = false;
      for (int k : CONSOLE_PINS) if (k == g) okPin = true;       // only the board's LED / sound / backlight outputs
      if (!okPin) Serial.println("pin not allowed");
      else { pinMode(g, OUTPUT); digitalWrite(g, a2 && atoi(a2) ? HIGH : LOW); Serial.printf("gpio %d = %d\n", g, a2 ? atoi(a2) : 0); }
    }
  }
  else if (!strcmp(cmd, "led") && a1) {                              // led <r> <g> <b> solid colour (0-255) | led auto
    extern bool ledManual;
    if (!strcmp(a1, "auto")) ledManual = false;
    else { ledManual = true; ledSet(FX_SOLID, atoi(a1), a2 ? atoi(a2) : 0, a3 ? atoi(a3) : 0); }
  }
  else if (!strcmp(cmd, "prof")) {
    static const char* N[7] = {"setup+sky", "stars", "sun", "moon", "birds/clouds/wx", "city", "text"};
    for (int i = 0; i < 7; i++) { Serial.printf("%-16s %6.2f ms\n", N[i], wProfN ? wProf[i] / 1000.f / wProfN : 0.f); wProf[i] = 0; }
    Serial.printf("frames %lu  whole frame render %.1f ms\n", (unsigned long)wProfN, frameRenderUs / 1000.f); wProfN = 0;
  }
  else if (!strcmp(cmd, "slowmo")) { transSlow = a1 ? constrain(atoi(a1), 1, 40) : 1; }
  else if (!strcmp(cmd, "bd")) bdDebug(a1, a2);                     // bd rain|drizzle|storm|snow|clear|auto|fire|sit (Builder face)
  else if (!strcmp(cmd, "buddy")) { buddyOn = !(a1 && !strcmp(a1, "off")); prefs.putUChar("buddy", buddyOn); Serial.printf("buddy %d\n", buddyOn); }
  else if (!strcmp(cmd, "bench")) {                                  // bench: time the drawing calls the Builder face uses (us per call)
    auto tm = [&](const char* n, std::function<void()> f) { uint32_t t0 = micros(); for (int i = 0; i < 50; i++) f(); Serial.printf("%-22s %7.1f us\n", n, (micros() - t0) / 50.f); };
    uint16_t c = T->pri, bg = bgv(60);
    tm("wLine bar 5px", [&] { wLine(40.3f, 60.2f, 52.1f, 61.7f, 5, c, bg); });
    tm("wLine limb 3.8px", [&] { wLine(40.3f, 60.2f, 44.1f, 66.7f, 3.8f, c, bg); });
    tm("wLine limb 1.8px", [&] { wLine(40.3f, 60.2f, 44.1f, 66.7f, 1.8f, c, bg); });
    tm("spr.drawWideLine", [&] { spr.drawWideLine(40.3f, 60.2f, 44.1f, 66.7f, 1.8f, c, bg); });
    tm("wSpot r3.5", [&] { wSpot(40.3f, 60.2f, 3.5f, c, bg); });
    tm("fillRoundRect bar", [&] { spr.fillRoundRect(40, 60, 17, 5, 2, c); });
    tm("fillSmoothCircle r4", [&] { spr.fillSmoothCircle(40, 60, 4, c, bg); });
    tm("sinf+cosf", [&] { volatile float x = sinf(1.3f) + cosf(.4f); (void)x; });
  }
  else if (!strcmp(cmd, "tap")) { lastAct = millis(); onTap(a1 ? constrain(atoi(a1), 1, 3) : 1); }   // tap <1-3>: simulate the touch pad
  else if (!strcmp(cmd, "vol") && a1) { S.volume = constrain(atoi(a1), 0, 3); markSettings(); Serial.printf("volume %d\n", S.volume); }
  else if (!strcmp(cmd, "csitest")) csiTest(a1 ? atoi(a1) : 0);
  else if (!strcmp(cmd, "toast") && a1) {                            // toast <text>: show a message on the clock
    static char tb[64]; snprintf(tb, sizeof tb, "%s%s%s%s%s", a1, a2 ? " " : "", a2 ? a2 : "", a3 ? " " : "", a3 ? a3 : ""); toast(tb, 4000);
  }
  else if (!strcmp(cmd, "panel")) { otaWindowUntil = millis() + 10UL * 60 * 1000; panelSeen = false; wakeRequest = true; Serial.println("panel open"); }
  else if (!strcmp(cmd, "mute")) { devMute = a1 && atoi(a1); prefs.putUChar("dmute", devMute ? 1 : 0); if (devMute) sndStop(); Serial.printf("mute %d\n", devMute); }
  else if (!strcmp(cmd, "sky")) {                                   // sky <elev|off> [weather 0-7|off]
    dbgElev = (!a1 || !strcmp(a1, "off")) ? NAN : atof(a1);
    dbgWx = (a2 && strcmp(a2, "off")) ? constrain(atoi(a2), 0, 7) : -1;
  }
  else if (!strcmp(cmd, "wake")) { wakePrevHour = a1 ? constrain(atoi(a1), 0, 23) : 7; wakePrevStart = millis() | 1; wakeRequest = true; }
  else if (!strcmp(cmd, "ntp")) {                                 // ntp: show the time server | ntp <host>: set it and sync
    if (a1) {
      if (!ntpHostValid(a1)) { Serial.println("bad host name"); return; }
      strlcpy(ntpHost, a1, sizeof ntpHost); markSettings(); R.lastNtpTry = 0; netNtpForced = true; netNeedNtp = true;
    }
    Serial.printf("ntp server %s (fallbacks " NTP_FALLBACK_1 ", " NTP_FALLBACK_2 ", " NTP_FALLBACK_3 ")\n", ntpHost);
  }
  else if (!strcmp(cmd, "qr") && a1) {                          // prints the QR matrix (test against the Python reference)
    qrN = 0; if (qrBuild(a1)) { Serial.printf("QR n=%d\n", qrN); for (int y = 0; y < qrN; y++) { for (int x = 0; x < qrN; x++) Serial.print(qrM[y][x] ? '1' : '0'); Serial.println(); } } else Serial.println("QR too long"); }
  else if (!strcmp(cmd, "log")) {
    for (int i = 0; i < logCount; i++) { const LogLine& x = logBuf[(logHead + LOG_N - logCount + i) % LOG_N]; Serial.printf("%lu %s\n", (unsigned long)x.ep, x.msg); }
  } else if (!strcmp(cmd, "alarm") && a1 && a2) {
    int i = constrain(atoi(a1) - 1, 0, ALARM_N - 1), h = 0, m = 0;
    if (sscanf(a2, "%d:%d", &h, &m) == 2) { S.al[i].h = constrain(h, 0, 23); S.al[i].m = constrain(m, 0, 59); }
    S.al[i].on = !(a3 && !strcmp(a3, "off")); alarmRearm(i); markSettings(); Serial.println("ok");   // an edited alarm may ring again today
  } else if (!strcmp(cmd, "wifi") && a1) {
    String pass = a2 ? String(a2) : String(""); if (a3) { pass += " "; pass += a3; }
    credsSave(a1, pass); R.fastOk = false; netNeedNtp = netNeedWx = true; Serial.println("saved");
  } else if (!strcmp(cmd, "wifimode") && a1) { S.wifiMode = constrain(atoi(a1), 0, 2); markSettings(); }
  else if (!strcmp(cmd, "tz") && a1) { String z = a1; if (a2) { z += " "; z += a2; } strncpy(S.tz, z.c_str(), sizeof(S.tz) - 1); S.tz[sizeof(S.tz) - 1] = 0; applyTZ(); markSettings(); }
  else if (!strcmp(cmd, "loc") && a1 && a2) {
    float la = atof(a1), lo = atof(a2);
    if (!isfinite(la) || !isfinite(lo) || la < -90 || la > 90 || lo < -180 || lo > 180) { Serial.println("lat -90..90, lon -180..180"); return; }
    S.lat = la; S.lon = lo; markSettings(); netNeedWx = true;
  }
  else if (!strcmp(cmd, "bright") && a1) { S.bright = constrain(atoi(a1) - 1, 0, 4); markSettings(); }
  else if (!strcmp(cmd, "theme") && a1) { S.theme = constrain(atoi(a1), 0, (int)THEME_N - 1); applyTheme(); markSettings(); }
  else if (!strcmp(cmd, "face") && a1) { S.face = constrain(atoi(a1), 0, FACE_N - 1); markSettings(); }
  else if (!strcmp(cmd, "page") && a1) { goPage(constrain(atoi(a1), 0, P_COUNT - 1), 1); }
  else if (!strcmp(cmd, "note")) { String n = a1 ? String(a1) : String(""); if (a2) { n += " "; n += a2; } if (a3) { n += " "; n += a3; } strncpy(S.note, n.c_str(), sizeof(S.note) - 1); S.note[sizeof(S.note) - 1] = 0; markSettings(); }
  else if (!strcmp(cmd, "ring")) startRing(RING_ALARM, 0);
  else if (!strcmp(cmd, "find")) findRequest = true;
  else if (!strcmp(cmd, "sync")) { R.lastNtpTry = 0; netNtpForced = true; netNeedNtp = true; }
  else if (!strcmp(cmd, "weather")) { netWxForced = true; netNeedWx = true; }
  else if (!strcmp(cmd, "d")) {                                    // DIAG: on-demand full re-init
    Serial.printf("d: pre panelValid=%d panelAsleep=%d\n", (int)R.panelValid, (int)R.panelAsleep);
    R.panelAsleep = false;
    tftSpi(tft, 0).begin(TFT_SCLK, TFT_MISO, TFT_MOSI, TFT_CS);
    tft.init(); tft.setRotation(DISPLAY_ROTATION); tft.fillScreen(TFT_GREEN); frameInvalidate();
    Serial.println("d: init done - GREEN shown? (ok/bus-dead)");
  }
  else if (!strcmp(cmd, "sleep")) { lastAct = 0; pw = PW_DIM; slog("sc request"); }
  else if (!strcmp(cmd, "reboot")) { saveSettingsNow(); ESP.restart(); }
  else if (!strcmp(cmd, "factory")) {
    prefs.clear();                                                 // settings, then the Wi-Fi credentials and the diagnostics
    { Preferences q; q.begin("sulphonw", false); q.clear(); q.end(); }
    { Preferences q; q.begin("sulphd", false); q.clear(); q.end(); }
    WiFi.disconnect(true, true);                                   // also the copy the Wi-Fi driver keeps
    R.magic = 0; Serial.println("factory reset"); delay(200); ESP.restart(); }
  else Serial.println("? (type help)");
}
void consolePoll() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\r') continue;
    if (c == '\n') { conBuf[conLen] = 0; if (conLen) conExec(conBuf); conLen = 0; }
    else if (conLen < sizeof(conBuf) - 1) conBuf[conLen++] = c;
  }
}
#else
void consolePoll() {}
#endif
