#pragma once
/* ═══════════════════════════════════════════════════════════════════════════
   s_pages.h — every non-clock page, overlays, frame compositor, transitions,
   boot animation
   ═══════════════════════════════════════════════════════════════════════════ */
uint8_t wxView = 0; int calOffset = 0;
uint8_t setSel = 0; float setScroll = 0, setHiY = -100; uint32_t setFlashAt = 0;
float alHi[4] = {0, 0, 0, 0}, alKnob[4] = {0, 0, 0, 0}; bool alAnimInit = false;   // glide state for the alarm cards
uint32_t tapFxAt = 0;                                                              // edge pulse on every tap
uint8_t alSel = 0; bool editMode = false; uint8_t editField = 0;
esp_sleep_wakeup_cause_t bootCause = ESP_SLEEP_WAKEUP_UNDEFINED;
uint32_t bootWakeMs = 0;                                    // time from reset to first frame

// ═══ WEATHER (4 views) ══════════════════════════════════════════════════════
const char* const WX_VIEW[4] = {"NOW", "NEXT 12H", "4 DAYS", "AIR"};
void pageWeather() {
  Wx w = wxCopy(); char b[40];
  if (!w.valid) {
    drawWxIcon(WI_PARTLY, 80, 34, 1.0f, true, bgv(34));
    txt("No weather yet", 80, 68, 2, T->txt, MC_DATUM);
    txt(S.wifiMode == WM_OFF ? "Wi-Fi is off (Settings)" : "double-tap to fetch", 80, 86, 1, T->sub, MC_DATUM);
    if (netState == NET_CONNECTING) txt("connecting...", 80, 100, 1, T->acc, MC_DATUM);
    return;
  }
  for (int i = 0; i < 4; i++) spr.fillSmoothCircle(68 + i * 8, 108, i == wxView ? 2.5f : 1.5f, i == wxView ? T->pri : T->dim);
  if (wxView == 0) {
    drawWxIcon(wxIcon(w.code), 32, 32, 1.0f, w.day, bgv(32));
    snprintf(b, sizeof b, "%d", (int)lroundf(w.t));
    int tw = txt(b, 66, 6, 6, T->txt);
    drawDeg(66 + tw + 6, 12, 4, T->txt); txt("C", 66 + tw + 12, 8, 2, T->sub);
    txtFit(wxText(w.code), 66, 56, 2, T->acc, 92);
    snprintf(b, sizeof b, "H%d  L%d  UV%u", w.dMax[0] / 10, w.dMin[0] / 10, w.uv); txtFit(b, 66, 73, 1, T->sub, 90);
    const char* lab[3] = {"FEELS", "HUMID", "WIND"};
    for (int i = 0; i < 3; i++) {
      int x = 4 + i * 52; card(x, 82, 48, 22, 6, T->card);
      txt(lab[i], x + 24, 84, 1, T->sub, TC_DATUM);
      if (i == 0) { snprintf(b, sizeof b, "%d", (int)lroundf(w.feels)); degText(b, x + 20, 93, 1, T->txt, TC_DATUM); }
      if (i == 1) { snprintf(b, sizeof b, "%u%%", w.hum); txt(b, x + 24, 93, 1, T->txt, TC_DATUM); }
      if (i == 2) { snprintf(b, sizeof b, "%dkm/h", (int)lroundf(w.wind)); txt(b, x + 24, 93, 1, T->txt, TC_DATUM); }
    }
  } else if (wxView == 1) {
    int mn = 9999, mx = -9999;
    for (int i = 0; i < 12; i++) { mn = min<int>(mn, w.hT[i]); mx = max<int>(mx, w.hT[i]); }
    if (mx - mn < 20) { mx += 10; mn -= 10; }
    const int x0 = 22, x1 = 152, y0 = 14, y1 = 62;
    auto px = [&](int i) { return x0 + i * (x1 - x0) / 11.f; };
    auto py = [&](int v) { return y1 - (v - mn) * (float)(y1 - y0) / (mx - mn); };
    txt(WX_VIEW[1], 4, 0, 1, T->acc);
    spr.drawFastHLine(x0, y0, x1 - x0, mixc(T->sub, bgv(y0), 50)); spr.drawFastHLine(x0, y1, x1 - x0, mixc(T->sub, bgv(y1), 50));
    snprintf(b, sizeof b, "%d", (int)lroundf(mx / 10.f)); txt(b, 2, y0 - 3, 1, T->sub);
    snprintf(b, sizeof b, "%d", (int)lroundf(mn / 10.f)); txt(b, 2, y1 - 6, 1, T->sub);
    for (int x = x0; x <= x1; x++) {
      float fi = (x - x0) * 11.f / (x1 - x0); int i = min(10, (int)fi); float fr = fi - i;
      float yv = py(w.hT[i]) * (1 - fr) + py(w.hT[i + 1]) * fr;
      for (int y = (int)yv + 1; y < y1; y += 2) spr.drawPixel(x, y, mixc(T->pri, bgv(y), (uint8_t)(110 * (y1 - y) / (float)(y1 - y0 + 1))));
    }
    for (int i = 0; i < 11; i++) wLine(px(i), py(w.hT[i]), px(i + 1), py(w.hT[i + 1]), 2.2f, T->pri, bgv((int)py(w.hT[i])));
    for (int i = 0; i < 12; i++) {
      int bh = w.hP[i] * 14 / 100;
      if (bh) spr.fillRect((int)px(i) - 3, 80 - bh, 6, bh, mixc(C565(80, 160, 255), bgv(74), 200));
      if (i % 3 == 0) {
        spr.fillSmoothCircle(px(i), py(w.hT[i]), 2.5f, T->acc);
        snprintf(b, sizeof b, "%d", (int)lroundf(w.hT[i] / 10.f)); txt(b, (int)px(i), (int)py(w.hT[i]) - 10, 1, T->txt, TC_DATUM);
        snprintf(b, sizeof b, "%02d", (w.h0 + i) % 24); txt(b, (int)px(i), 84, 1, T->sub, TC_DATUM);
      }
    }
    int maxP = 0; for (int i = 0; i < 12; i++) maxP = max<int>(maxP, w.hP[i]);
    snprintf(b, sizeof b, maxP >= 40 ? "rain likely (%d%%)" : "rain chance %d%%", maxP); txt(b, 80, 96, 1, maxP >= 40 ? T->acc : T->sub, TC_DATUM);
  } else if (wxView == 2) {
    txt(WX_VIEW[2], 4, 0, 1, T->acc);
    struct tm t; localNow(t);
    const char* DN[7] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
    int gmn = 999, gmx = -999; for (int i = 0; i < 4; i++) { gmn = min<int>(gmn, w.dMin[i]); gmx = max<int>(gmx, w.dMax[i]); }
    if (gmx - gmn < 10) gmx = gmn + 10;
    for (int i = 0; i < 4; i++) {
      int y = 12 + i * 23; card(4, y, 152, 21, 6, i == 0 ? mixc(T->cardHi, T->card, 120) : T->card);
      txt(i == 0 ? "TODAY" : DN[(t.tm_wday + i) % 7], 10, y + 7, 1, i == 0 ? T->pri : T->txt);
      drawWxIcon(wxIcon(w.dCode[i]), 56, y + 10, .32f, true, i == 0 ? mixc(T->cardHi, T->card, 120) : T->card);
      snprintf(b, sizeof b, "%d", (int)lroundf(w.dMin[i] / 10.f)); txt(b, 80, y + 7, 1, T->sub, TR_DATUM);
      int xa = 84 + (w.dMin[i] - gmn) * 44 / (gmx - gmn), xb = 84 + (w.dMax[i] - gmn) * 44 / (gmx - gmn);
      spr.fillSmoothRoundRect(84, y + 9, 44, 3, 1, T->dim);
      spr.fillSmoothRoundRect(xa, y + 8, max(4, xb - xa), 5, 2, mixc(T->acc, T->pri, 140));
      snprintf(b, sizeof b, "%d", (int)lroundf(w.dMax[i] / 10.f)); txt(b, 132, y + 7, 1, T->txt);
      if (w.dRain[i] >= 20) { snprintf(b, sizeof b, "%u%%", w.dRain[i]); txt(b, 154, y + 7, 1, C565(110, 180, 255), TR_DATUM); }
    }
  } else {
    txt(WX_VIEW[3], 4, 0, 1, T->acc);
    const char* at; uint16_t ac; aqiInfo(w.aqi, &at, &ac);
    const int cx = 50, cy = 52; uint16_t b0 = bgv(cy);
    wArc(cx, cy, 36, 30, 50, 310, mixc(ac, b0, 50), b0, true);
    float f = w.aqi < 0 ? 0 : min(1.f, w.aqi / 300.f);
    if (f > 0) wArc(cx, cy, 36, 30, 50, 50 + (uint32_t)(260 * f), ac, b0, true);
    snprintf(b, sizeof b, w.aqi >= 0 ? "%d" : "--", w.aqi); txt(b, cx, cy - 4, 4, T->txt, MC_DATUM);
    txt("US AQI", cx, cy + 14, 1, T->sub, MC_DATUM);
    txt(at, cx, cy + 34, 2, ac, MC_DATUM);
    txt("PM2.5", 100, 16, 1, T->sub); snprintf(b, sizeof b, "%.1f", w.pm25); txt(b, 100, 26, 2, T->txt);
    txt("UV INDEX", 100, 48, 1, T->sub); snprintf(b, sizeof b, "%u", w.uv);
    txt(b, 100, 58, 2, w.uv >= 8 ? COL_BAD : w.uv >= 6 ? COL_WARN : T->txt);
    uint32_t ago = nowS() - w.ep; char ag[8]; fmtAgo(ag, sizeof ag, ago);
    snprintf(b, sizeof b, "updated %s ago", ag); txt(b, 100, 82, 1, T->dim);
  }
}

// ═══ SKY: sun arc + moon ════════════════════════════════════════════════════
void pageSky() {
  SunInfo si = sunToday(); char b[32];
  if (si.rise < 0 || si.set < 0) { txt(R.timeSynced ? "No sunrise today" : "Waiting for time...", 80, 50, 2, T->sub, MC_DATUM); return; }   // polar day / night: no rise or set
  struct tm t; localNow(t); int nowM = t.tm_hour * 60 + t.tm_min;
  const int cx = 52, cy = 62, r = 44;
  for (int a = 0; a <= 180; a += 3) {                       // dotted horizon arc
    float rad = a * DEG2RAD; spr.drawPixel(cx - cosf(rad) * r, cy - sinf(rad) * r * .8f, T->dim);
  }
  spr.drawFastHLine(4, cy, 96, mixc(T->sub, bgv(cy), 120));
  // minutes are taken modulo one day, so a sunset after local midnight (set < rise) keeps its arc
  const int daySpan = max(1, (si.set - si.rise + 1440) % 1440), nightSpan = max(1, 1440 - daySpan);
  const int sinceRise = (nowM - si.rise + 1440) % 1440;
  float f = sinceRise / (float)daySpan;
  bool up = sinceRise <= daySpan;
  if (up) {
    for (int a = 0; a <= (int)(180 * f); a += 2) { float rad = a * DEG2RAD; spr.drawPixel(cx - cosf(rad) * r, cy - sinf(rad) * r * .8f, T->acc); }
    float rad = f * PI; sunShape(cx - cosf(rad) * r, cy - sinf(rad) * r * .8f, .55f, bgv(cy - 20), false);
  } else {
    float p = moonPhase(); float g = ((nowM - si.set + 1440) % 1440) / (float)nightSpan;
    float rad = constrain(g, 0.f, 1.f) * PI; drawMoon(cx - cosf(rad) * r, cy - sinf(rad) * r * .8f, 6, p, bgv(cy - 20));
  }
  snprintf(b, sizeof b, "%02d:%02d", si.rise / 60, si.rise % 60); txt(b, 4, cy + 4, 1, T->txt);
  snprintf(b, sizeof b, "%02d:%02d", si.set / 60, si.set % 60); txt(b, 100, cy + 4, 1, T->txt, TR_DATUM);
  txt("rise", 4, cy + 14, 1, T->sub); txt("set", 100, cy + 14, 1, T->sub, TR_DATUM);
  snprintf(b, sizeof b, "%dh %02dm daylight", (int)si.dayLen, (int)((si.dayLen - (int)si.dayLen) * 60));
  txt(b, 52, cy + 30, 1, T->acc, TC_DATUM);
  snprintf(b, sizeof b, "sun %+.0f\xF8", si.elev); txt(b, 52, cy + 40, 1, T->sub, TC_DATUM);
  // moon card
  float p = moonPhase();
  card(106, 2, 50, 106, 8, T->card);
  drawMoon(131, 26, 16, p, T->card);
  snprintf(b, sizeof b, "%d%%", (int)lroundf(moonIllum(p) * 100)); txt(b, 131, 50, 2, T->txt, TC_DATUM);
  const char* mn = moonName(p); char w1[16] = "", w2[16] = "";
  const char* sp = strchr(mn, ' ');
  if (sp) { snprintf(w1, sizeof w1, "%.*s", (int)(sp - mn), mn); snprintf(w2, sizeof w2, "%s", sp + 1); } else snprintf(w1, sizeof w1, "%s", mn);
  txt(w1, 131, 70, 1, T->sub, TC_DATUM); txt(w2, 131, 80, 1, T->sub, TC_DATUM);
  int dFull = (int)lroundf(fmodf(.5f - p + 1, 1) * 29.53f);
  snprintf(b, sizeof b, dFull ? "full %dd" : "full now", dFull); txt(b, 131, 96, 1, T->acc, TC_DATUM);
}

// ═══ FOCUS · TIMER · STOPWATCH ══════════════════════════════════════════════
void bigRing(float frac, uint16_t col, bool glowHead) {
  const int cx = 80, cy = 54; uint16_t b0 = bgv(cy), trk = mixc(col, b0, 40);
  wArc(cx, cy, 47, 40, 0, 360, trk, b0, false);
  arcFrac(cx, cy, 47, 40, frac, col, trk);
  if (glowHead && frac > .01f) {
    float a = frac * 6.28318f, x = cx + 43.5f * sinf(a), y = cy - 43.5f * cosf(a);
    spr.fillSmoothCircle(x, y, 6, mixc(col, b0, 90)); spr.fillSmoothCircle(x, y, 3, COL_WHITE);
  }
}
void pageFocus() {
  uint16_t col = R.pomPhase == PH_FOCUS ? T->pri : (nightNow ? T->acc : COL_OK);
  int32_t rem = pomRemaining(); uint32_t tot = pomLen(R.pomPhase); char b[12];
  bigRing(tot ? rem / (float)tot : 0, col, R.pomState == PS_RUN);
  txt(PH_TXT[R.pomPhase], 80, 30, 1, col, MC_DATUM);
  fmtDur(b, sizeof b, rem); txt(b, 80, 52, 4, T->txt, MC_DATUM);
  for (int i = 0; i < 4; i++) { int x = 68 + i * 8; if (i < (int)(R.pomCycle % 4)) spr.fillSmoothCircle(x, 72, 2.5f, col); else spr.drawCircle(x, 72, 2, T->dim); }
  txt(R.pomState == PS_RUN ? "running" : R.pomState == PS_PAUSE ? "paused" : "ready", 80, 84, 1, T->sub, MC_DATUM);   // short: must fit inside the ring
  pomRollDay();
  txt("TODAY", 4, 2, 1, T->sub); snprintf(b, sizeof b, "%d", R.pomToday); txt(b, 4, 12, 4, T->acc);
  snprintf(b, sizeof b, "%um", R.pomMinutesToday); txt(b, 4, 38, 1, T->sub);
  txt("CYCLE", 156, 2, 1, T->sub, TR_DATUM); snprintf(b, sizeof b, "%u/%u", S.pomWork, S.pomShort); txt(b, 156, 12, 2, T->txt, TR_DATUM);
}
// Timer: built as the Stopwatch's twin (big numerals, a thin bar, a card below) so the two tools read as a pair,
// while Focus keeps its ring. The card changes with the state and always shows what the taps do.
void tmrPills(const char* const* lab, const bool* on, int n, int y) {
  int w = 48, gap = 2, x = 80 - (n * w + (n - 1) * gap) / 2;
  for (int i = 0; i < n; i++, x += w + gap) pill(x, y, w, 14, on[i] ? T->acc : mixc(T->pri, T->card, 40), lab[i], on[i] ? COL_BLACK : T->sub);
}
void pageTimer() {
  int32_t rem = max<int32_t>(tmrRemaining(), 0); bool run = R.tmrState == TS_RUN, paused = R.tmrState == TS_PAUSE, idle = R.tmrState == TS_IDLE;
  bool hot = run && rem <= 10; uint32_t ms = millis(); char b[24];
  float pulse = .5f + .5f * sinf(wave(ms, 90.f));
  // numerals: dim when nothing is set, soft when set or paused, full while running, red and pulsing in the last 10 s
  uint16_t nc = hot ? mixc(COL_BAD, T->txt, (uint8_t)(150 + 105 * pulse)) : run ? T->txt : (idle && !R.tmrSet) ? T->dim : T->sub;
  if (paused) nc = mixc(T->sub, bgv(30), (uint8_t)(140 + 115 * (.5f + .5f * sinf(wave(ms, 260.f)))));   // a slow breath while paused
  int32_t show = idle ? R.tmrSet : rem;
  if (show < 3600) { snprintf(b, sizeof b, "%02ld:%02ld", (long)(show / 60), (long)(show % 60)); txtGlow(b, 80, 30, 6, nc, bgv(30)); }
  else { snprintf(b, sizeof b, "%ld:%02ld:%02ld", (long)(show / 3600), (long)(show / 60 % 60), (long)(show % 60)); txtGlow(b, 80, 30, 4, nc, bgv(30)); }
  // bar: what is left of the set time
  float f = R.tmrSet ? (idle ? 1.f : rem / (float)R.tmrSet) : 0;
  uint16_t bc = hot ? COL_BAD : T->acc;
  spr.fillSmoothRoundRect(10, 58, 140, 3, 1, mixc(bc, bgv(58), 40));
  if (f * 140 > 2) spr.fillSmoothRoundRect(10, 58, (int)(140 * f), 3, 1, run ? bc : mixc(bc, bgv(58), 140));
  // card
  card(4, 66, 152, 44, 8, T->card);
  if (idle) {
    static const char* const L[3] = {"tap +1m", "2x +5m", "3x start"};
    const bool on[3] = {false, false, R.tmrSet > 0};
    tmrPills(L, on, 3, 73);
    if (R.tmrSet) { time_t e = nowS() + R.tmrSet; struct tm t; localtime_r(&e, &t); char h[8]; fmtHM(h, sizeof h, t.tm_hour, t.tm_min, S.h24);
      snprintf(b, sizeof b, "would end at %s%s", h, S.h24 ? "" : t.tm_hour < 12 ? " am" : " pm"); txt(b, 80, 99, 1, T->sub, MC_DATUM); }
    else txt("set a time to begin", 80, 99, 1, T->dim, MC_DATUM);
    return;
  }
  time_t e = run ? R.tmrEnd : nowS() + rem; struct tm t; localtime_r(&e, &t); char h[8]; fmtHM(h, sizeof h, t.tm_hour, t.tm_min, S.h24);
  txt(paused ? "PAUSED" : "ENDS AT", 12, 71, 1, paused ? T->acc : T->sub);
  txt(h, 12, 80, 4, paused ? T->sub : T->txt, TL_DATUM);
  if (!S.h24) txt(t.tm_hour < 12 ? "am" : "pm", 15 + spr.textWidth(h, 4), 100, 1, T->sub, ML_DATUM);
  txt(paused ? "tap resume" : "tap pause", 150, 80, 1, T->sub, MR_DATUM);
  txt(paused ? "2x clear" : "2x stop", 150, 94, 1, T->dim, MR_DATUM);
}
void pageStopwatch() {
  int64_t el = swElapsed(); char b[16];
  uint32_t sec = (uint32_t)(el / 1000); uint8_t cs = (uint8_t)((el / 10) % 100);
  if (sec < 3600) {
    snprintf(b, sizeof b, "%02lu:%02lu", (unsigned long)(sec / 60), (unsigned long)(sec % 60));
    txtGlow(b, 62, 30, 6, R.swRun ? T->txt : T->sub, bgv(30));
    snprintf(b, sizeof b, ".%02u", cs); txt(b, 124, 22, 4, R.swRun ? T->acc : T->dim);
  } else {
    snprintf(b, sizeof b, "%lu:%02lu:%02lu", (unsigned long)(sec / 3600), (unsigned long)(sec / 60 % 60), (unsigned long)(sec % 60));
    txtGlow(b, 80, 30, 4, T->txt, bgv(30));
  }
  float f = (el % 60000) / 60000.f;
  spr.fillSmoothRoundRect(10, 58, 140, 3, 1, mixc(T->acc, bgv(58), 40));
  if (f * 140 > 2) spr.fillSmoothRoundRect(10, 58, (int)(140 * f), 3, 1, T->acc);
  card(4, 66, 152, 44, 8, T->card);
  if (!R.lapN) { txt(R.swRun ? "3x tap = lap" : "tap to start", 80, 88, 1, T->sub, MC_DATUM); return; }
  int rows = min<int>(3, R.lapN);
  for (int i = 0; i < rows; i++) {
    int y = 70 + i * 13; int64_t sp = R.laps[i];
    int64_t prev = (i + 1 < 3 && R.lapN > i + 1) ? R.laps[i + 1] : (R.lapN == i + 1 ? 0 : -1);
    snprintf(b, sizeof b, "LAP %u", (unsigned)(R.lapN - i)); txt(b, 10, y + 3, 1, T->sub);
    uint32_t s2 = (uint32_t)(sp / 1000);
    snprintf(b, sizeof b, "%02lu:%02lu.%02u", (unsigned long)(s2 / 60), (unsigned long)(s2 % 60), (unsigned)((sp / 10) % 100));
    txt(b, 50, y, 2, i == 0 ? T->txt : T->sub);
    if (prev >= 0) { int64_t d = sp - prev; snprintf(b, sizeof b, "+%ld.%01u", (long)(d / 1000), (unsigned)((d / 100) % 10)); txt(b, 150, y + 3, 1, T->acc, TR_DATUM); }
  }
}

// ═══ ALARMS (4 slots + editor) ══════════════════════════════════════════════
void pageAlarms() {
  char b[24], d[16]; uint32_t n = nowS();
  for (int i = 0; i < ALARM_N; i++) {
    const Alarm& a = S.al[i]; int y = 1 + i * 27; bool sel = i == alSel;
    if (!alAnimInit) { for (int k = 0; k < ALARM_N; k++) { alHi[k] = (k == alSel); alKnob[k] = S.al[k].on; } alAnimInit = true; }
    alHi[i] += ((sel ? 1.f : 0.f) - alHi[i]) * min(1.f, fdt * 14.f);
    alKnob[i] += ((a.on ? 1.f : 0.f) - alKnob[i]) * min(1.f, fdt * 16.f);
    uint16_t cb = mixc(T->pri, T->card, (uint8_t)(60 * alHi[i]));
    card(2, y, 156, 25, 7, cb);
    { int bh = (int)(15 * alHi[i]); if (bh >= 2) spr.fillSmoothRoundRect(2, y + 12 - bh / 2, 3, bh, 1, T->pri); }   // bar grows from the middle
    bool blink = (millis() / 300) & 1;
    int hr = S.h24 ? a.h : (a.h % 12 == 0 ? 12 : a.h % 12);
    char hh[8], mm[8]; snprintf(hh, sizeof hh, S.h24 ? "%02d" : "%d", hr); snprintf(mm, sizeof mm, "%02d", (int)a.m);
    uint16_t tc = a.on ? T->txt : T->dim;
    bool ed = editMode && sel;
    int x = 10;
    x += txt(hh, x, y + 1, 4, (ed && editField == 0) ? (blink ? T->acc : T->pri) : tc);
    x += txt(":", x, y + 1, 4, tc);
    x += txt(mm, x, y + 1, 4, (ed && editField == 1) ? (blink ? T->acc : T->pri) : tc);
    int rx = x + 5; if (!S.h24) { txt(a.h < 12 ? "am" : "pm", x + 1, y + 13, 1, T->sub); rx = x + 1 + spr.textWidth("am", 1) + 4; }   // right column starts after the time
    int rw = 137 - rx;
    daysText(a.days, d, sizeof d);
    if (alName[i][0] && !(ed && editField == 2)) txtFit(alName[i], rx, y + 4, 1, a.on ? T->acc : T->dim, rw);
    else txtFit(d, rx, y + 4, 1, (ed && editField == 2) ? (blink ? T->acc : T->pri) : (a.on ? T->acc : T->dim), rw);
    uint32_t e = alarmNextOne(i, n);
    if (a.on && e) { uint32_t dd = e - n; if (dd >= 86400) snprintf(b, sizeof b, "%lud%luh", (unsigned long)(dd / 86400), (unsigned long)(dd / 3600 % 24)); else snprintf(b, sizeof b, "%luh%02lum", (unsigned long)(dd / 3600), (unsigned long)(dd / 60 % 60)); }
    else strcpy(b, a.on ? "" : "off");
    txtFit(b, rx, y + 14, 1, T->sub, rw);
    uint16_t pc = mixc(T->pri, T->dim, (uint8_t)(255 * alKnob[i]));   // toggle pill, knob glides
    spr.fillSmoothRoundRect(139, y + 7, 16, 10, 5, pc);
    spr.fillSmoothCircle(144 + (int)(6 * alKnob[i] + .5f), y + 12, 3, COL_WHITE, pc);
  }
}

// ═══ WORLD · CALENDAR ═══════════════════════════════════════════════════════
void pageWorld() {
  cityOffsetsRefresh();
  time_t n = time(nullptr); int32_t lo = localOffsetS();
  for (int i = 0; i < 3; i++) {
    int y = 2 + i * 36; uint16_t cb = i % 2 ? T->card : mixc(T->cardHi, T->card, 120);
    card(4, y, 152, 34, 8, cb);
    const City& c = CITIES[(S.citySet % CITYSET_N) * 3 + i];
    time_t ct = n + cityOff[i]; struct tm g; gmtime_r(&ct, &g);
    txt(c.name, 10, y + 3, 2, T->txt);
    int32_t d = cityOff[i] - lo; char b[24], dd[4]; strftime(dd, sizeof dd, "%a", &g);
    int dh = abs(d) / 3600, dm = (abs(d) / 60) % 60;
    if (dm) snprintf(b, sizeof b, "%c%d:%02dh  %s", d < 0 ? '-' : '+', dh, dm, dd); else snprintf(b, sizeof b, "%c%dh  %s", d < 0 ? '-' : '+', dh, dd);
    txt(b, 10, y + 21, 1, T->sub);
    bool day = g.tm_hour >= 6 && g.tm_hour < 18;
    if (day) spr.fillSmoothCircle(98, y + 17, 5, C565(255, 200, 40), cb); else iconMoonSmall(98, y + 17, C565(225, 225, 205), cb);
    if (R.timeSynced) fmtHM(b, sizeof b, g.tm_hour, g.tm_min, S.h24); else strcpy(b, "--:--");
    txt(b, 151, y + 5, 4, day ? T->txt : T->sub, TR_DATUM);
  }
}
void pageCalendar() {
  struct tm t; localNow(t);
  int y = t.tm_year + 1900, m = t.tm_mon + calOffset;
  while (m < 0) { m += 12; y--; } while (m > 11) { m -= 12; y++; }
  const char* MN[] = {"January","February","March","April","May","June","July","August","September","October","November","December"};
  char b[40]; snprintf(b, sizeof b, "%s %d", MN[m], y);
  txt(b, 80, 8, 2, T->txt, MC_DATUM);
  txt("<", 6, 8, 2, T->dim, ML_DATUM); txt(">", 154, 8, 2, T->dim, MR_DATUM);
  const char* L = "SMTWTFS";
  for (int i = 0; i < 7; i++) { char c[2] = {L[i], 0}; txt(c, 16 + i * 21, 22, 1, (i == 0 || i == 6) ? T->acc : T->sub, MC_DATUM); }
  struct tm f = {}; f.tm_year = y - 1900; f.tm_mon = m; f.tm_mday = 1; f.tm_hour = 12; mktime(&f);
  struct tm nx = {}; nx.tm_year = y - 1900; nx.tm_mon = m + 1; nx.tm_mday = 0; nx.tm_hour = 12; mktime(&nx);
  int dim = nx.tm_mday, start = f.tm_wday;
  bool cur = (y == t.tm_year + 1900 && m == t.tm_mon && R.timeSynced);
  uint8_t alDays = 0; for (auto& a : S.al) if (a.on) alDays |= a.days ? a.days : 0;
  for (int dd = 1; dd <= dim; dd++) {
    int pos = start + dd - 1, col = pos % 7, row = pos / 7, cx = 16 + col * 21, cy = 36 + row * 13;
    snprintf(b, sizeof b, "%d", dd);
    bool past = cur && dd < t.tm_mday;
    if (cur && dd == t.tm_mday) { spr.fillSmoothCircle(cx, cy, 6, T->pri); txt(b, cx, cy, 1, COL_BLACK, MC_DATUM); }
    else txt(b, cx, cy, 1, past ? T->dim : (col == 0 || col == 6) ? mixc(T->acc, T->txt, 140) : T->txt, MC_DATUM);
    if (!past && (alDays >> col & 1)) spr.drawPixel(cx, cy + 5, T->acc);
  }
  if (calOffset == 0) { snprintf(b, sizeof b, "day %d \x07 week %d", t.tm_yday + 1, isoWeek(t)); txt(b, 80, 108, 1, T->dim, BC_DATUM); }
}

// ═══ BREATHE ════════════════════════════════════════════════════════════════
void pageBreathe() {
  const char* PH[4] = {"breathe in", "hold", "breathe out", "hold"};
  float frac = 0, lvl = 0; uint8_t ph = breathRun ? breathState(frac, lvl) : 0;
  const int cx = 80, cy = 52; uint16_t b0 = bgv(cy);
  float r = breathRun ? 14 + 26 * lvl : 18 + 2 * sinf(wave(millis(), 700.f));
  for (int i = 3; i >= 1; i--) spr.fillSmoothCircle(cx, cy, r + i * 4, mixc(T->pri, b0, 18 * (4 - i)), b0);
  spr.fillSmoothCircle(cx, cy, r, mixc(T->pri, b0, 160), b0);
  spr.fillSmoothCircle(cx - r / 3, cy - r / 3, r / 3, mixc(COL_WHITE, mixc(T->pri, b0, 160), 60));
  if (breathRun) { arcFrac(cx, cy, 50, 47, frac, T->acc, b0); txt(PH[ph], cx, 104, 2, T->txt, BC_DATUM); }
  else txt("tap to begin", cx, 104, 2, T->sub, BC_DATUM);
  txt(BREATH[S.breathPat % BREATH_N].name, 4, 0, 1, T->acc);
  if (breathCycles) { char b[12]; snprintf(b, sizeof b, "%u", breathCycles); txt(b, 156, 0, 1, T->sub, TR_DATUM); }
}

// ═══ FLAPPY ═════════════════════════════════════════════════════════════════
void pageGame() {
  flStep(fdt);
  uint16_t sky = mixc(T->pri, COL_BLACK, 30);
  spr.fillRectVGradient(0, 0, W, CH, sky, mixc(T->acc, COL_BLACK, 40));
  for (int i = 0; i < 6; i++) { int x = (int)(i * 32 - (millis() % 1920) / 60.f); spr.fillSmoothCircle(x, CH - 4, 14, mixc(T->dim, sky, 160)); }
  for (auto& p : fl.p) {
    uint16_t pc = nightNow ? T->acc : COL_OK;
    spr.fillRect((int)p.x, 0, 12, p.gapY - 17, pc); spr.fillRect((int)p.x - 1, p.gapY - 21, 14, 4, mixc(pc, COL_WHITE, 180));
    spr.fillRect((int)p.x, p.gapY + 17, 12, CH - p.gapY - 17, pc); spr.fillRect((int)p.x - 1, p.gapY + 17, 14, 4, mixc(pc, COL_WHITE, 180));
  }
  float ang = constrain(fl.v / 200.f, -.5f, .9f);
  spr.fillSmoothCircle(36, fl.y, 5, C565(255, 210, 40));
  spr.fillSmoothCircle(38, fl.y - 2, 1.5f, COL_BLACK);
  spr.fillTriangle(41, (int)fl.y, 46, (int)(fl.y + 1 + ang * 3), 41, (int)fl.y + 2, C565(255, 120, 20));
  char b[16]; snprintf(b, sizeof b, "%u", fl.score); txtGlow(b, 80, 12, 4, COL_WHITE, sky);
  if (!fl.started) { txt("tap to flap", 80, 70, 2, COL_WHITE, MC_DATUM); snprintf(b, sizeof b, "best %u", S.gameBest); txt(b, 80, 88, 1, T->sub, MC_DATUM); }
  if (!fl.alive) { card(30, 40, 100, 40, 8, mixc(COL_BLACK, sky, 180)); txt("GAME OVER", 80, 52, 2, COL_BAD, MC_DATUM); snprintf(b, sizeof b, "best %u", S.gameBest); txt(b, 80, 70, 1, COL_WHITE, MC_DATUM); }
}

// ═══ POWER ══════════════════════════════════════════════════════════════════
void pagePower() {
  char b[40];
  if (!R.hasBatt) {
    txt("No battery detected", 80, 34, 2, T->txt, MC_DATUM);
    snprintf(b, sizeof b, "GPIO%d reads %.2f V", PIN_BATT, R.vLive); txt(b, 80, 54, 1, T->sub, MC_DATUM);
    txt("check divider / BATT_DIVIDER", 80, 68, 1, T->sub, MC_DATUM);
    return;
  }
  uint8_t p = battPct(); uint16_t fc = p > 40 ? COL_OK : p > 15 ? COL_WARN : COL_BAD;
  spr.drawSmoothRoundRect(6, 6, 5, 3, 40, 22, T->txt, bgv(16));
  spr.fillRect(46, 12, 3, 10, T->txt);
  int fw = 32 * p / 100; if (fw > 1) spr.fillSmoothRoundRect(10, 10, fw, 14, 3, fc);
  if (R.charging) { float k = .5f + .5f * sinf(wave(millis(), 300.f)); spr.fillSmoothRoundRect(10, 10, 32, 14, 3, mixc(COL_OK, fc, (uint8_t)(k * 120))); }
  snprintf(b, sizeof b, "%u%%", p); txt(b, 56, 4, 4, T->txt);
  snprintf(b, sizeof b, "%.2fV %s", R.vRest > 0 ? R.vRest : R.vLive, R.charging ? "charging" : "rest"); txt(b, 56, 30, 1, T->sub);
  battEstimate(b, sizeof b); txt(b, 6, 38, 2, T->acc);
  uint32_t tot = R.awakeS + R.lightS + R.deepS;
  if (battRate() > .02f) snprintf(b, sizeof b, "avg %.1fmA", battAvgMa()); else strcpy(b, "avg --");
  txt(b, 6, 55, 1, T->sub);
  if (tot > 60) {                                            // time split bar
    int x = 70, w = 86, wa = (int)((uint64_t)w * R.awakeS / tot), wl = (int)((uint64_t)w * R.lightS / tot);
    spr.fillRect(x, 55, wa, 6, T->pri); spr.fillRect(x + wa, 55, wl, 6, T->acc); spr.fillRect(x + wa + wl, 55, w - wa - wl, 6, T->dim);
  }
  card(4, 64, 152, 46, 8, T->card);
  uint16_t gl = mixc(T->sub, T->card, 50);
  spr.drawFastHLine(10, 68, 140, gl); spr.drawFastHLine(10, 87, 140, gl); spr.drawFastHLine(10, 106, 140, gl);
  txt("24h", 150, 70, 1, T->dim, TR_DATUM);
  if (R.histN < 2) { txt("collecting history...", 80, 92, 1, T->sub, MC_DATUM); return; }
  for (int i = 1; i < R.histN; i++) {
    float xa = 10 + (i - 1) * 140.f / 47, xb = 10 + i * 140.f / 47;
    wLine(xa, 106 - R.hist[i - 1] * .38f, xb, 106 - R.hist[i] * .38f, 2, fc, T->card);
  }
}

// ═══ SYSTEM (diagnostics) ═══════════════════════════════════════════════════
float chipTemp = NAN; uint32_t chipTempAt = 0;
void pageSystem() {
  char b[40]; int y = 0;
  if (!chipTempAt || millis() - chipTempAt > 3000) { chipTemp = temperatureRead(); chipTempAt = millis(); }
  auto row = [&](const char* k, const char* v, uint16_t c) { txt(k, 4, y, 1, T->sub); txt(v, 156, y, 1, c, TR_DATUM); y += 10; };
  snprintf(b, sizeof b, "%u MHz  %.0f fps", (unsigned)getCpuFrequencyMhz(), fps); row("CPU", b, T->txt);
  snprintf(b, sizeof b, "%u KB (min %u)", (unsigned)(ESP.getFreeHeap() / 1024), (unsigned)(ESP.getMinFreeHeap() / 1024)); row("Heap", b, T->txt);
  snprintf(b, sizeof b, "%.1f C", chipTemp); row("Chip temp", b, T->txt);
  unsigned long up = millis() / 1000; snprintf(b, sizeof b, "%luh %02lum", up / 3600, up / 60 % 60); row("Uptime", b, T->txt);
  snprintf(b, sizeof b, "%lu boot %lu wake", (unsigned long)R.boots, (unsigned long)R.wakes); row("Count", b, T->txt);
  snprintf(b, sizeof b, "%lu light %lu deep", (unsigned long)R.lightSleeps, (unsigned long)R.deepSleeps); row("Sleeps", b, T->txt);
  snprintf(b, sizeof b, "%lu ms", (unsigned long)bootWakeMs); row("Last wake", b, bootWakeMs < 400 ? COL_OK : COL_WARN);
  snprintf(b, sizeof b, "%+.0f ppm", R.ppm); row("Sleep drift", b, T->txt);
  if (netState == NET_ONLINE) snprintf(b, sizeof b, "%d dBm %s", WiFi.RSSI(), ipStr); else snprintf(b, sizeof b, "%s", WIFI_TXT[S.wifiMode]);
  row("Wi-Fi", b, netState == NET_ONLINE ? T->pri : T->txt);
  spr.drawFastHLine(4, y + 1, 152, T->dim); y += 4;
  taskENTER_CRITICAL(&logMux); uint8_t c = logCount, h = logHead; LogLine l[2];
  for (int i = 0; i < 2 && i < c; i++) l[i] = logBuf[(h + LOG_N - 1 - i) % LOG_N];
  taskEXIT_CRITICAL(&logMux);
  for (int i = 0; i < 2 && i < c; i++) { txtFit(l[i].msg, 4, y, 1, i ? T->dim : T->acc, 152); y += 10; }
}

// ═══ SETTINGS ═══════════════════════════════════════════════════════════════
enum { ST_OTA, ST_WIFISETUP, ST_TIMEOUT, ST_THEME, ST_FACE, ST_BUDDY, ST_24H, ST_WIFI, ST_VOLUME, ST_TONE,
       ST_SUNRISE, ST_CHIME, ST_CLICKS, ST_LEDS, ST_DEMO, ST_RESETSTATS, ST_RESTART, SET_N };
const char* const SET_LABEL[SET_N] = {"Web panel","Wi-Fi setup","Screen off","Theme","Clock face","Buddy","24-hour",
  "Wi-Fi mode","Volume","Alarm tone","Wake light","Hourly chime","Click sounds","LED glow","Demo","Reset stats","Restart"};
const char* const VOL_TXT[] = {"Mute", "Low", "Mid", "High"};
const char* const LED_TXT[] = {"Off", "Low", "Mid", "High"};
uint32_t otaWindowUntil = 0;
bool panelSeen = false;                               // a browser loaded the panel: the QR screen steps aside, the panel stays reachable
void settingValue(uint8_t i, char* b, size_t n) {
  switch (i) {
    case ST_TIMEOUT: snprintf(b, n, "%s", TIMEOUT_TXT[S.timeoutIdx]); break;
    case ST_THEME:   snprintf(b, n, "%s", THEMES[S.theme].name); break;
    case ST_FACE:    snprintf(b, n, "%s", FACE_TXT[S.face]); break;
    case ST_BUDDY:   snprintf(b, n, "%s", buddyOn ? "On" : "Off"); break;
    case ST_24H:     snprintf(b, n, "%s", S.h24 ? "On" : "Off"); break;
    case ST_WIFI:    snprintf(b, n, "%s", WIFI_TXT[S.wifiMode]); break;
    case ST_VOLUME:  snprintf(b, n, "%s", VOL_TXT[S.volume]); break;
    case ST_TONE:    snprintf(b, n, "%s", TONES[S.tone % TONE_N].name); break;
    case ST_SUNRISE: snprintf(b, n, "%s", S.sunrise ? "On" : "Off"); break;
    case ST_CHIME:   snprintf(b, n, "%s", S.chime ? "On" : "Off"); break;
    case ST_CLICKS:  snprintf(b, n, "%s", S.clicks ? "On" : "Off"); break;
    case ST_LEDS:    snprintf(b, n, "%s", LED_TXT[S.ledLevel]); break;
    case ST_DEMO:    snprintf(b, n, "%s", bdDemo ? "On" : "Off"); break;
    case ST_WIFISETUP: snprintf(b, n, "%s", netState == NET_PORTAL ? "running" : "start"); break;
    case ST_OTA:     snprintf(b, n, "%s", otaWindowUntil && (int32_t)(otaWindowUntil - millis()) > 0 ? "close" : "open"); break;
    default:         snprintf(b, n, "2x"); break;
  }
}
void pageSettings() {
  float target = constrain(setSel * 16 - 48, 0, SET_N * 16 - CH);
  setScroll += (target - setScroll) * min(1.f, fdt * 12);
  char b[24];
  float hiT = 1 + setSel * 16 - setScroll;                    // selection highlight glides to the chosen row
  if (fabsf(setHiY - hiT) > 70) setHiY = hiT;
  setHiY += (hiT - setHiY) * min(1.f, fdt * 18.f);
  { int hy = (int)roundf(setHiY); card(2, hy, 154, 15, 6, mixc(T->pri, T->card, 70)); spr.fillSmoothRoundRect(2, hy + 3, 3, 9, 1, T->pri); }
  for (int i = 0; i < SET_N; i++) {
    int y = 1 + i * 16 - (int)setScroll;
    if (y < -16 || y > CH) continue;
    txt(SET_LABEL[i], 9, y, 2, (i <= ST_WIFISETUP || i >= ST_RESETSTATS) ? T->acc : T->txt);
    settingValue(i, b, sizeof b);
    { uint16_t vc = i == setSel ? T->pri : T->sub; uint32_t fe = millis() - setFlashAt;
      if (i == setSel && fe < 400) vc = mixc(COL_WHITE, T->pri, (uint8_t)(255 - 255 * fe / 400));      // value flashes when it changes
      txt(b, 152, y, 2, vc, TR_DATUM); }
  }
  float sh = CH * CH / (float)(SET_N * 16), sy = setScroll * (CH - sh) / (SET_N * 16 - CH);
  spr.fillRect(158, (int)sy, 2, (int)sh, mixc(T->pri, bgv(50), 90));
}

// ═══ ABOUT ══════════════════════════════════════════════════════════════════
void pageAbout() {
  float pulse = .5f + .5f * sinf(wave(millis(), 700.f));
  spr.fillSmoothCircle(80, 28, 30 + pulse * 3, mixc(T->pri, bgv(28), (uint8_t)(25 + pulse * 30)));
  drawLogo(48, 4, 255);
  txtGlow("SULPHON OS", 80, 62, 4, T->txt, bgv(62));
  txt("v" FW_VERSION " \x07 by Ishaan", 80, 78, 1, T->acc, MC_DATUM);
  char b[44];
  if (netState == NET_ONLINE) snprintf(b, sizeof b, "%s \x07 " HOSTNAME ".local", ipStr);
  else snprintf(b, sizeof b, "%s \x07 Wi-Fi %s", S.city, WIFI_TXT[S.wifiMode]);
  txt(b, 80, 92, 1, T->sub, MC_DATUM);
  txt(BOARD_NAME " \x07 " PANEL_NAME " \x07 core " CORE_STR, 80, 104, 1, T->dim, MC_DATUM);
}

// ═══ Overlays ═══════════════════════════════════════════════════════════════
void drawStatusBar() {
  uint16_t sb = mixc(T->card, T->bgTop, 110);
  spr.fillRect(0, 0, W, SB, sb);
  spr.drawFastHLine(0, SB - 1, W, mixc(T->pri, sb, 60));
  char tb[24];
  if (editMode) strcpy(tb, "EDIT");
  else if (page == P_CLOCK && R.timeSynced) { struct tm t; localNow(t); strftime(tb, sizeof tb, "%a %d", &t); upcase(tb); }
  else strcpy(tb, PAGE_TITLE[page]);
  txt(tb, 4, 4, 1, T->pri);
  int vis = 0, idx = 0;
  for (int i = 0; i < P_COUNT; i++) if (S.pageMask >> i & 1) { if (i == page) idx = vis; vis++; }
  int x0 = 104 - vis * 3;
  bool bud = buddyHere();                             // Buddy stands on the current page's dot instead of the marker
  for (int i = 0; i < vis; i++) { int x = x0 + i * 3; if (i == idx) { if (!bud) spr.fillRect(x - 1, 6, 3, 4, T->pri); } else spr.drawPixel(x, 8, T->dim); }
  int x = 128;
  uint8_t ns = netState;
  if (ns == NET_ONLINE) iconWifi(x - 4, 12, T->pri, sb);
  else if (ns == NET_CONNECTING) iconWifi(x - 4, 12, ((millis() / 300) & 1) ? T->sub : T->dim, sb);
  else if (ns == NET_PORTAL) txt("AP", x - 4, 4, 1, T->acc, TC_DATUM);
  if (nightNow) iconMoonSmall(x - 16, 8, T->acc, sb);
  if (R.hasBatt) iconBattery(138, 4, battPct(), R.charging, T->sub); else txt("USB", 156, 4, 1, T->sub, TR_DATUM);
  if (bud) buddyDraw(x0 + idx * 3);
}
void drawToast() {
  uint32_t el = millis() - toastAt;
  if (!toastMsg[0] || el > toastDur) return;
  float a = min(1.f, min(el, toastDur - el) / 150.f);
  int tw = spr.textWidth(toastMsg, 1) + 18, y = H - 4 - (int)(18 * easeOut(a)), x = (W - tw) / 2;
  spr.fillSmoothRoundRect(x, y, tw, 15, 7, mixc(T->cardHi, COL_BLACK, 230));
  spr.drawRoundRect(x, y, tw, 15, 7, mixc(T->pri, T->cardHi, 140));
  txt(toastMsg, W / 2, y + 8, 1, T->txt, MC_DATUM);
}
void drawHoldRing() {
  uint32_t ms = holdMs(); if (ms < 180) return;
  const int cx = 146, cy = SB + 14; uint16_t bg = bgAt(cy), base = mixc(T->cardHi, bg, 230);
  spr.fillSmoothCircle(cx, cy, 11, base, bg);
  if (ms >= HOLD_REPAIR_MS - 1500) {
    float f = (ms - (HOLD_REPAIR_MS - 1500)) / 1500.f;
    arcFrac(cx, cy, 10, 8, f, COL_BAD, base); txt(f >= 1 ? "!" : "", cx, cy + 1, 2, COL_BAD, MC_DATUM);
    if (f > .2f) { card(30, H - 22, 100, 16, 8, mixc(COL_BAD, COL_BLACK, 120)); txt(f >= 1 ? "release: repair" : "keep holding: repair", 80, H - 14, 1, COL_WHITE, MC_DATUM); }
    return;
  }
  float p = ms / (float)HOLD_BACK_MS, k = HOLD_NEXT_MS / (float)HOLD_BACK_MS;
  bool back = p >= 1.f;
  if (p < k) arcFrac(cx, cy, 10, 8, p / k, T->pri, base);
  else { wArc(cx, cy, 10, 8, 0, 360, back ? T->acc : T->pri, base, false); if (!back) arcFrac(cx, cy, 10, 8, (p - k) / (1 - k), T->acc, T->pri); }
  txt(p < k ? "" : back ? "<" : ">", cx, cy + 1, 2, T->txt, MC_DATUM);
}
void drawRingScreen() {
  uint32_t t = millis() - ringStartMs; float pulse = .5f + .5f * sinf(wave(t, 160.f));
  uint16_t hot = ring == RING_ALARM ? T->pri : COL_BAD;
  spr.fillRectVGradient(0, 0, W, H, mixc(hot, T->bgTop, (uint8_t)(40 + pulse * 70)), T->bgBot);
  for (int i = 0; i < 3; i++) {
    float ph = fmodf((t % 1400) / 1400.f + i / 3.f, 1.f);
    spr.drawSmoothCircle(80, 70, 10 + ph * 70, mixc(hot, bgAt(70), (uint8_t)(200 * (1 - ph))), bgAt(70));
  }
  char b[24];
  if (ring == RING_ALARM) { if (alName[ringAlarm % ALARM_N][0]) snprintf(b, sizeof b, "%s", alName[ringAlarm % ALARM_N]); else snprintf(b, sizeof b, "ALARM %u", ringAlarm + 1); } else strcpy(b, "TIME'S UP");
  txtFit(b, 80, 22, 4, T->txt, 150, MC_DATUM);
  struct tm tm; localNow(tm); fmtHM(b, sizeof b, tm.tm_hour, tm.tm_min, S.h24);
  txtGlow(b, 80, 72, 6, COL_WHITE, bgAt(72));
  if (ring == RING_ALARM && R.snoozeCount) { snprintf(b, sizeof b, "snoozed %ux", R.snoozeCount); txt(b, 80, 102, 1, T->acc, MC_DATUM); }
  txt(ring == RING_ALARM ? "tap snooze \x07 hold stop" : "tap or hold to stop", 80, 118, 1, T->sub, MC_DATUM);
}
void drawOtaScreen() {
  txtGlow("UPDATING", 80, 40, 4, T->txt, bgAt(40));
  txt("don't power off", 80, 62, 1, T->sub, MC_DATUM);
  spr.fillSmoothRoundRect(16, 78, 128, 10, 5, T->card);
  if (otaPct) spr.fillSmoothRoundRect(16, 78, max(10, 128 * otaPct / 100), 10, 5, T->pri);
  char b[8]; snprintf(b, sizeof b, "%u%%", otaPct); txt(b, 80, 100, 2, T->txt, MC_DATUM);
}

// ═══ Full-screen web-panel / Wi-Fi-setup pages (with QR) ════════════════════
extern volatile bool netPortalReq;   // defined in s_actions.h
extern char wifiSsid[33];
extern bool servicesUp;               // defined in s_net.h
void drawPanelScreen() {
  char b[64];
  bool online = netState == NET_ONLINE && ipStr[0] && servicesUp;   // QR only once the server is really listening
  uint32_t left = (uint32_t)((int32_t)(otaWindowUntil - millis()) / 1000); if ((int32_t)left < 0) left = 0;
  txtGlow("WEB PANEL", 80, 9, 2, T->txt, bgAt(9));
  if (online) {
    snprintf(b, sizeof b, "http://%s/", ipStr);
    int side = qrDraw(b, 4, 20, 3);
    int rx = 4 + side + 6;
    txt("scan with", rx, 28, 1, T->sub);  txt("your phone", rx, 38, 1, T->sub);
    txt("(same Wi-Fi)", rx, 48, 1, T->dim);
    snprintf(b, sizeof b, "%lu:%02lu", (unsigned long)(left / 60), (unsigned long)(left % 60)); txt(b, rx, 66, 4, T->pri);
    txt("tap = close", rx, 100, 1, T->dim);
    snprintf(b, sizeof b, "%s  or  " HOSTNAME ".local", ipStr); txt(b, 80, 118, 1, T->acc, MC_DATUM);
  } else {
    int dots = (millis() / 350) % 4; char d[5] = "";
    for (int i = 0; i < dots; i++) strcat(d, ".");
    if (netState == NET_FAIL) { txt("Wi-Fi not reachable", 80, 58, 2, COL_WARN, MC_DATUM); txt("tap to close", 80, 82, 1, T->sub, MC_DATUM); }
    else { snprintf(b, sizeof b, "Connecting%s", d); txt(b, 80, 58, 2, T->txt, MC_DATUM); txt(wifiSsid, 80, 80, 1, T->sub, MC_DATUM); txt("tap = cancel", 80, 112, 1, T->dim, MC_DATUM); }
  }
}
void drawPortalScreen() {
  txtGlow("WI-FI SETUP", 80, 9, 2, T->txt, bgAt(9));
  int side = qrDraw("WIFI:S:" AP_NAME ";T:nopass;;", 4, 20, 3);
  int rx = 4 + side + 6;
  txt("1 scan or join", rx, 26, 1, T->sub); txt("2 pick your", rx, 38, 1, T->sub); txt("  Wi-Fi", rx, 48, 1, T->sub);
  txt("3 password", rx, 60, 1, T->sub);
  txt("tap = cancel", rx, 100, 1, T->dim);
  txt(AP_NAME, 80, 118, 1, T->acc, MC_DATUM);
}

// ═══ Wake light: a full-screen colour scene for the 3 minutes before an alarm ═══
// The backlight is on/off only, so instead of dimming up the screen shows a scene that matches the time of day
// of the alarm: sunrise, blue sky, golden hour or moonrise.
enum { WK_MORNING, WK_DAY, WK_EVENING, WK_NIGHT };
uint32_t wakePrevStart = 0; int wakePrevHour = 7;               // 20 s preview (web panel / console)
static int wakeMode(int hour) { return (hour >= 4 && hour < 10) ? WK_MORNING : (hour >= 10 && hour < 16) ? WK_DAY : (hour >= 16 && hour < 20) ? WK_EVENING : WK_NIGHT; }
struct WakePal { uint8_t t0[3], m0[3], h0[3], t1[3], m1[3], h1[3]; };   // sky top / middle / horizon at start and end
static const WakePal WK_PAL[4] = {
  {{4,6,24},{14,10,48},{40,14,60},       {90,150,230},{250,170,110},{255,214,120}},   // morning: night purple -> pale gold
  {{30,70,150},{80,150,220},{170,210,240},{40,120,235},{110,190,250},{210,235,255}},  // day: dawn blue -> bright sky
  {{30,20,70},{120,50,90},{230,100,60},   {90,50,120},{240,120,70},{255,190,90}},     // evening: dusk -> golden hour
  {{2,3,12},{6,10,30},{14,24,60},         {6,12,40},{14,34,80},{40,80,120}} };        // night: deep blue -> moonlit
static const char* const WK_GREET[4] = {"Good morning", "Time to get up", "Good evening", "Wake up"};
static uint16_t wkc(const uint8_t* c) { return C565(c[0], c[1], c[2]); }
// true while a wake scene should be on screen; fills progress 0..1, mode, seconds left, alarm index (255 = preview)
bool wakeScene(float& p, int& mode, int32_t& left, uint8_t& ai) {
  if (wakePrevStart) {
    uint32_t el = millis() - wakePrevStart;
    if (el < 20000) { p = el / 20000.f; mode = wakeMode(wakePrevHour); left = 20 - (int32_t)(el / 1000); ai = 255; return true; }
    wakePrevStart = 0;
  }
  if (sunriseActive(&p)) {
    uint32_t n = nowS(), a = alarmNext(n, &ai); time_t ae = a; struct tm tt; localtime_r(&ae, &tt);
    mode = wakeMode(tt.tm_hour); left = (int32_t)(a - n); return true;
  }
  return false;
}
void drawWakeScene(float p, int mode, int32_t left, uint8_t ai) {
  const WakePal& P = WK_PAL[mode]; p = constrain(p, 0.f, 1.f);
  float e = p * p * (3.f - 2.f * p); uint8_t ea = (uint8_t)(e * 255);
  uint16_t top = mixc(wkc(P.t1), wkc(P.t0), ea), mid = mixc(wkc(P.m1), wkc(P.m0), ea), hor = mixc(wkc(P.h1), wkc(P.h0), ea);
  for (int y = 0; y < H; y++) {
    float t = y / (float)(H - 1);
    spr.drawFastHLine(0, y, W, t < .55f ? mixc(mid, top, (uint8_t)(t / .55f * 255)) : mixc(hor, mid, (uint8_t)((t - .55f) / .45f * 255)));
  }
  uint32_t ms = millis();
  if (mode == WK_NIGHT || mode == WK_MORNING) {                              // stars, fading out as the sun comes up
    float vis = mode == WK_NIGHT ? 1.f : 1.f - e;
    for (int i = 0; i < 20; i++) {
      int x = (i * 53 + 11) % W, y = (i * 37 + 5) % (H * 6 / 10);
      float tw = .5f + .5f * sinf(wave(ms, 450.f) + i * 1.9f);
      spr.drawPixel(x, y, mixc(COL_WHITE, bgAt(y), (uint8_t)(200 * vis * tw)));
    }
  }
  float pulse = .5f + .5f * sinf(wave(ms, 700.f));
  if (mode == WK_NIGHT) {
    int cy = (int)(H + 12 - e * (H + 12 - 34)); uint16_t bg = bgAt(constrain(cy, 0, H - 1));
    spr.fillSmoothCircle(112, cy, 17 + pulse * 2, mixc(C565(120,150,210), bg, 40), bg);
    moonShape(112, cy, 1.1f, mid);
  } else {
    int cx = 112, cy, r; uint16_t col;
    if (mode == WK_MORNING)      { cy = (int)(H + 16 - e * (H + 16 - 74)); r = 14; col = C565(255,226,140); cx = 80; }
    else if (mode == WK_DAY)     { cy = 32; r = 10; col = C565(255,246,200); }
    else                         { cy = (int)(104 - e * 14); r = 16; col = C565(255,170,70); cx = 80; }
    uint16_t bg = bgAt(constrain(cy, 0, H - 1));
    spr.fillSmoothCircle(cx, cy, r + 12 + pulse * 3, mixc(col, bg, 28), bg);
    spr.fillSmoothCircle(cx, cy, r + 6, mixc(col, bg, 70), bg);
    spr.fillSmoothCircle(cx, cy, r, col, bg);
  }
  char b[40]; struct tm tm; localNow(tm); fmtHM(b, sizeof b, tm.tm_hour, tm.tm_min, S.h24);
  txtGlow(b, 80, 44, 6, COL_WHITE, mid);
  const char* label = (ai < ALARM_N && alName[ai][0]) ? alName[ai] : WK_GREET[mode];
  txtFit(label, 80, 84, 2, COL_WHITE, 148, MC_DATUM);
  if (left > 0) { char d[20]; fmtDur(d, sizeof d, left); snprintf(b, sizeof b, "%s %s", ai == 255 ? "preview" : "alarm in", d); txt(b, 80, 116, 1, mixc(COL_WHITE, mid, 170), MC_DATUM); }
}

// ═══ Doodle: a drawing sent from the web panel, shown full screen ═══════════
uint8_t  doodleBits[W * H / 8];                        // 1 bit per pixel, rows of 20 bytes, MSB = left
uint16_t doodleCol = 0xFFFF; volatile uint32_t doodleAt = 0; volatile bool doodleShow = false;
#define DOODLE_MS 60000
bool doodleOn() { return doodleShow && millis() - doodleAt < DOODLE_MS; }
void drawDoodle() {
  uint32_t e = millis() - doodleAt;
  spr.fillRectVGradient(0, 0, W, H, mixc(doodleCol, COL_BLACK, 26), COL_BLACK);
  uint16_t sh = mixc(doodleCol, COL_BLACK, 60);
  int reveal = e < 700 ? (int)(e * H / 700) : H;         // wipes in from the top
  for (int y = 0; y < reveal; y++) for (int xb = 0; xb < W / 8; xb++) {
    uint8_t v = doodleBits[y * (W / 8) + xb]; if (!v) continue;
    for (int k = 0; k < 8; k++) if (v & (0x80 >> k)) { int x = xb * 8 + k; spr.drawPixel(x + 1, y + 1, sh); spr.drawPixel(x, y, doodleCol); }
  }
  if (e < 3000) txt("tap to close", 80, H - 6, 1, mixc(COL_WHITE, COL_BLACK, (uint8_t)(200 - e * 200 / 3000)), MC_DATUM);
}

// ═══ Compositor ═════════════════════════════════════════════════════════════
void pageRadar();                                    // s_radar.h
void drawPageAt(uint8_t p, int dx) {
  if (dx <= -W || dx >= W) return;
  curDX = dx;
  vpSet(dx, SB, W, CH);
  switch (p) {
    case P_CLOCK: pageClock(); break;         case P_WEATHER: pageWeather(); break;
    case P_SKY: pageSky(); break;             case P_FOCUS: pageFocus(); break;
    case P_TIMER: pageTimer(); break;         case P_STOPWATCH: pageStopwatch(); break;
    case P_ALARMS: pageAlarms(); break;       case P_WORLD: pageWorld(); break;
    case P_CALENDAR: pageCalendar(); break;   case P_BREATHE: pageBreathe(); break;
    case P_GAME: pageGame(); break;           case P_POWER: pagePower(); break;
    case P_SYSTEM: pageSystem(); break;       case P_SETTINGS: pageSettings(); break;
    case P_RADAR: pageRadar(); break;
    default: pageAbout(); break;
  }
  vpReset();
}
uint8_t transSlow = 1;                                   // console "slowmo <n>": page slides n times slower (for screenshots)
void renderFrame() {
  if (!spriteOk) return;
  uint32_t n = millis(); fdt = (n - lastFrameMs) / 1000.f; if (fdt > .1f) fdt = .1f; lastFrameMs = n;
  if (fdt > 0) fps = fps * .9f + (1.f / max(fdt, .001f)) * .1f;
  frameCount++;
  uint32_t tf0 = micros();
  spr.fillRectVGradient(0, 0, W, H, T->bgTop, T->bgBot);
  if (otaActive) { drawOtaScreen(); pushFrame(); return; }
  if (ring)      { drawRingScreen(); pushFrame(); return; }
  { float wp; int wm; int32_t wl; uint8_t wa; if (wakeScene(wp, wm, wl, wa)) { drawWakeScene(wp, wm, wl, wa); pushFrame(); return; } }
  if (doodleOn()) { drawDoodle(); pushFrame(); return; }
  if (netState == NET_PORTAL || netPortalReq) { drawPortalScreen(); pushFrame(); return; }
  if (otaWindowOpen() && !panelSeen) { drawPanelScreen(); pushFrame(); return; }
  drawParticles();
  float tp = transDir ? (n - transT0) / (float)(TRANS_MS * transSlow) : 1.f;
  if (transDir && tp < 1.f) {
    int off = (int)(W * easeOut(tp));
    drawPageAt(prevPage, transDir > 0 ? -off : off);
    drawPageAt(page, transDir > 0 ? W - off : off - W);
    buddyPull(transDir > 0 ? W - off : off, transDir);   // the worker gets shoved along by the incoming page
  } else { transDir = 0; drawPageAt(page, 0); }
  drawStatusBar();
  drawToast();
  drawHoldRing();
  buddyErrandDraw();                                      // Buddy on an errand flies over everything
  { uint32_t te = millis() - tapFxAt;                        // soft edge pulse = tap feedback
    if (te < 260) { uint8_t al = (uint8_t)(255 - 255 * te / 260); uint16_t eb = bgAt(64); spr.drawRoundRect(0, 0, W, H, 7, mixc(T->pri, eb, al)); spr.drawRoundRect(1, 1, W - 2, H - 2, 6, mixc(T->pri, eb, al / 2)); } }
  uint32_t tf1 = micros();
  pushFrame();
  uint32_t tf2 = micros();
  frameRenderUs += ((float)(tf1 - tf0) - frameRenderUs) * .1f; framePushUs += ((float)(tf2 - tf1) - framePushUs) * .1f;
}
bool pageVisible(int p) { return S.pageMask >> p & 1; }
void goPage(int p, int dir) {
  for (int i = 0; i < P_COUNT && !pageVisible((p + P_COUNT) % P_COUNT); i++) p += dir;
  p = (p + P_COUNT) % P_COUNT;
  if (p == page) return;
  prevPage = page; page = p; R.page = p; transDir = dir; transT0 = millis();
  editMode = false;
  if (page == P_CALENDAR) calOffset = 0;
  if (page == P_GAME) flReset();
  toast(PAGE_HINT[page], 1700);
  if (dir > 0) SFX(SFX_PAGE); else SFX(SFX_BACK);
}

// ═══ Boot animation (power-on only — wakes never see it) ════════════════════
void bootAnimation() {
  struct St { float a, r, v; } st[48];
  for (auto& s : st) { s.a = random(6283) / 1000.f; s.r = random(5, 60); s.v = 40 + random(120); }
  uint32_t t0 = millis(); bool chimed = false;
  blTarget = BL_LEVELS[S.bright];
  while (millis() - t0 < 2100) {
    float t = (millis() - t0) / 1000.f;
    uint32_t n = millis(); fdt = (n - lastFrameMs) / 1000.f; if (fdt > .1f) fdt = .1f; lastFrameMs = n;
    blUpdate(); sndUpdate();
    uint8_t k = (uint8_t)min(255.f, t * 200);
    spr.fillRectVGradient(0, 0, W, H, mixc(T->bgTop, COL_BLACK, k), mixc(T->bgBot, COL_BLACK, k));
    float warp = t < .9f ? 1.f : max(0.f, 1.f - (t - .9f) * 2.f);
    for (auto& s : st) {
      s.r += s.v * fdt * (.4f + warp * 2.5f); if (s.r > 110) s.r = random(3, 15);
      float x = 80 + cosf(s.a) * s.r, y = 64 + sinf(s.a) * s.r * .8f, l = 1 + warp * s.r * .12f;
      spr.drawLine((int)x, (int)y, (int)(x + cosf(s.a) * l), (int)(y + sinf(s.a) * l * .8f), mixc(COL_WHITE, COL_BLACK, (uint8_t)min(255.f, s.r * 3)));
    }
    if (t > .7f) {
      float a = min(1.f, (t - .7f) / .5f);
      spr.fillSmoothCircle(80, 34, 34, mixc(T->pri, T->bgTop, (uint8_t)(a * 40)));
      drawLogo(48, 10, (uint8_t)(a * 255));
      if (!chimed) { chimed = true; JINGLE(SFX_BOOT); }
    }
    if (t > 1.1f) {
      const char* word = "SULPHON"; int nch = min(7, (int)((t - 1.1f) / .07f) + 1);
      char b[8]; memcpy(b, word, nch); b[nch] = 0;
      int fw = spr.textWidth(word, 4);
      txt(b, 80 - fw / 2, 74, 4, T->txt);
      if (t > 1.6f) txt("OS v" FW_VERSION, 80, 108, 1, mixc(T->acc, COL_BLACK, (uint8_t)min(255.f, (t - 1.6f) * 500)), MC_DATUM);
    }
    ledSet(FX_SOLID, 255, 110, 0); ledUpdate(min(1.f, t / 2));
    pushFrame();
  }
}
