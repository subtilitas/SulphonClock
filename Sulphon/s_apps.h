#pragma once
/* ═══════════════════════════════════════════════════════════════════════════
   s_apps.h — app logic, independent of drawing:
   astronomy · alarms · ringing · focus · timer · stopwatch · world clock ·
   weather codes · hourly chime · night mode · breathe · flappy · scheduler
   ═══════════════════════════════════════════════════════════════════════════ */

// ═══ Time-zone offset helper ════════════════════════════════════════════════
// UTC offset (seconds east) of a POSIX TZ string at time n, computed without touching the process TZ variable,
// so it is safe while another task formats local time. Supports "STD offset [DST [offset] [,Mm.w.d[/time],Mm.w.d[/time]]]"
// with plain or <quoted> names. Julian-day rules (Jn / n) are not supported: such a zone is treated as having no DST.
static const char* tzSkipName(const char* p) {
  if (*p == '<') { while (*p && *p != '>') p++; return *p ? p + 1 : p; }
  while (isalpha((unsigned char)*p)) p++;
  return p;
}
static const char* tzReadTime(const char* p, int32_t* out) {     // [+-]h[h][:mm[:ss]]
  int sign = 1; if (*p == '-') { sign = -1; p++; } else if (*p == '+') p++;
  int32_t v[3] = {0, 0, 0}; int k = 0;
  if (!isdigit((unsigned char)*p)) { *out = 0; return nullptr; }
  for (;;) {
    while (isdigit((unsigned char)*p)) { v[k] = v[k] * 10 + (*p - '0'); if (v[k] > 100000) return nullptr; p++; }
    if (*p == ':' && k < 2 && isdigit((unsigned char)p[1])) { k++; p++; } else break;
  }
  *out = sign * (v[0] * 3600 + v[1] * 60 + v[2]);
  return p;
}
static int64_t tzCivilDays(int y, int m, int d) {                // days since 1970-01-01 (Howard Hinnant)
  y -= (m <= 2);
  int era = (y >= 0 ? y : y - 399) / 400, yoe = y - era * 400;
  int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  return (int64_t)era * 146097 + (yoe * 365 + yoe / 4 - yoe / 100 + doy) - 719468;
}
struct TzRule { int m, w, d; int32_t t; };
static const char* tzReadRule(const char* p, TzRule* r) {        // ,Mm.w.d[/time]
  if (*p != ',' || p[1] != 'M') return nullptr;
  p += 2; char* e;
  r->m = strtol(p, &e, 10); if (e == p || *e != '.') return nullptr; p = e + 1;
  r->w = strtol(p, &e, 10); if (e == p || *e != '.') return nullptr; p = e + 1;
  r->d = strtol(p, &e, 10); if (e == p) return nullptr; p = e;
  r->t = 7200;
  if (*p == '/') { p = tzReadTime(p + 1, &r->t); if (!p) return nullptr; }
  if (r->m < 1 || r->m > 12 || r->w < 1 || r->w > 5 || r->d < 0 || r->d > 6) return nullptr;
  return p;
}
static int64_t tzRuleWall(int year, const TzRule& r) {           // wall-clock seconds (as if UTC) of the rule in that year
  int64_t first = tzCivilDays(year, r.m, 1);
  int wd = (int)(((first + 4) % 7 + 7) % 7);                     // weekday of the 1st, 0 = Sunday
  int day = 1 + (r.d - wd + 7) % 7 + (r.w - 1) * 7;
  static const uint8_t ML[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  int ml = ML[r.m - 1] + ((r.m == 2 && ((year % 4 == 0 && year % 100 != 0) || year % 400 == 0)) ? 1 : 0);
  while (day > ml) day -= 7;                                     // week 5 means "last"
  return (first + day - 1) * 86400LL + r.t;
}
static int32_t tzOffsetFor(const char* tz, time_t n) {
  const char* p = tzSkipName(tz);
  int32_t v;
  if (p == tz || !(p = tzReadTime(p, &v))) return 0;
  int32_t stdOff = -v;                                           // POSIX offsets count west of Greenwich
  const char* q = tzSkipName(p);
  if (q == p) return stdOff;                                     // no daylight-saving name
  p = q;
  int32_t dstOff = stdOff + 3600;
  if (*p && *p != ',') { if (!(p = tzReadTime(p, &v))) return stdOff; dstOff = -v; }
  TzRule a = {3, 2, 0, 7200}, b = {11, 1, 0, 7200};              // no rule given: second Sunday of March .. first Sunday of November
  if (*p == ',') { if (!(p = tzReadRule(p, &a)) || !(p = tzReadRule(p, &b))) return stdOff; }
  time_t ls = n + stdOff; struct tm g; gmtime_r(&ls, &g);
  int64_t start = tzRuleWall(g.tm_year + 1900, a) - stdOff;      // the change to DST happens in standard time
  int64_t end   = tzRuleWall(g.tm_year + 1900, b) - dstOff;      // the change back happens in daylight time
  bool dst = start < end ? ((int64_t)n >= start && (int64_t)n < end) : !((int64_t)n >= end && (int64_t)n < start);
  return dst ? dstOff : stdOff;
}
int32_t localOffsetS() {                                  // cached for 300 s; a changed S.tz drops the cache
  static int32_t off = 0; static uint32_t at = 0; static char forTz[sizeof S.tz] = "";
  uint32_t n = nowS();
  if (!at || n - at > 300 || n < at || strcmp(forTz, S.tz)) { off = tzOffsetFor(S.tz, n); at = n; strlcpy(forTz, S.tz, sizeof forTz); }
  return off;
}

// ═══ Astronomy (offline, from lat/lon) ══════════════════════════════════════
#define DEG2RAD 0.0174532925f
#define RAD2DEG 57.2957795f
// UT hours of sunrise/sunset, or -1 (none) — "Almanac for Computers" algorithm
float sunEventUT(int doy, float lat, float lon, bool rising, float zenith = 90.833f) {
  float lngH = lon / 15.f, t = doy + ((rising ? 6 : 18) - lngH) / 24.f;
  float M = 0.9856f * t - 3.289f;
  float L = fmodf(M + 1.916f * sinf(M * DEG2RAD) + 0.020f * sinf(2 * M * DEG2RAD) + 282.634f + 720, 360);
  float RA = fmodf(atanf(0.91764f * tanf(L * DEG2RAD)) * RAD2DEG + 720, 360);
  RA += floorf(L / 90) * 90 - floorf(RA / 90) * 90; RA /= 15;
  float sinD = 0.39782f * sinf(L * DEG2RAD), cosD = cosf(asinf(sinD));
  float cosH = (cosf(zenith * DEG2RAD) - sinD * sinf(lat * DEG2RAD)) / (cosD * cosf(lat * DEG2RAD));
  if (cosH > 1 || cosH < -1) return -1;
  float Hh = (rising ? 360 - acosf(cosH) * RAD2DEG : acosf(cosH) * RAD2DEG) / 15;
  float Tt = Hh + RA - 0.06571f * t - 6.622f;
  return fmodf(Tt - lngH + 48, 24);
}
struct SunInfo { int16_t rise, set, dawn, dusk; float elev; float dayLen; };  // minutes local
SunInfo sunToday() {
  SunInfo s = {-1, -1, -1, -1, 0, 0};
  if (!R.timeSynced) return s;
  struct tm t; localNow(t);
  float off = localOffsetS() / 3600.f;
  auto loc = [&](float ut) -> int16_t { return ut < 0 ? -1 : (int16_t)(fmodf(ut + off + 48, 24) * 60); };
  s.rise = loc(sunEventUT(t.tm_yday + 1, S.lat, S.lon, true));
  s.set  = loc(sunEventUT(t.tm_yday + 1, S.lat, S.lon, false));
  s.dawn = loc(sunEventUT(t.tm_yday + 1, S.lat, S.lon, true, 96));
  s.dusk = loc(sunEventUT(t.tm_yday + 1, S.lat, S.lon, false, 96));
  if (s.rise >= 0 && s.set >= 0) s.dayLen = ((s.set - s.rise + 1440) % 1440) / 60.f;
  // current solar elevation (NOAA)
  float hr = t.tm_hour + t.tm_min / 60.f - off;
  float g = 2 * PI / 365 * (t.tm_yday + (hr - 12) / 24);
  float eqt = 229.18f * (0.000075f + 0.001868f * cosf(g) - 0.032077f * sinf(g) - 0.014615f * cosf(2 * g) - 0.040849f * sinf(2 * g));
  float decl = 0.006918f - 0.399912f * cosf(g) + 0.070257f * sinf(g) - 0.006758f * cosf(2 * g) + 0.000907f * sinf(2 * g);
  float tst = hr * 60 + eqt + 4 * S.lon;
  float ha = (tst / 4 - 180) * DEG2RAD, la = S.lat * DEG2RAD;
  s.elev = asinf(sinf(la) * sinf(decl) + cosf(la) * cosf(decl) * cosf(ha)) * RAD2DEG;
  return s;
}
// moon age 0..1 (0 = new, .5 = full)
float moonPhase() {
  double days = (nowS() / 86400.0 + 2440587.5) - 2451550.26;
  double p = fmod(days / 29.530588853, 1.0); if (p < 0) p += 1;
  return (float)p;
}
float moonIllum(float p) { return (1 - cosf(p * 2 * PI)) / 2; }
const char* moonName(float p) {
  const char* N[8] = {"New moon", "Waxing crescent", "First quarter", "Waxing gibbous",
                      "Full moon", "Waning gibbous", "Last quarter", "Waning crescent"};
  return N[(int)(p * 8 + .5f) % 8];
}

// ═══ Alarms ═════════════════════════════════════════════════════════════════
enum { RING_NONE = 0, RING_ALARM, RING_TIMER };
uint8_t ring = RING_NONE, ringAlarm = 0; uint32_t ringStartMs = 0;
uint8_t ringKind() { return ring; }
const char* const DAYS_PRESET_TXT[] = {"Once", "Daily", "Weekdays", "Weekend"};
const uint8_t DAYS_PRESET[] = {0x00, 0x7F, 0x3E, 0x41};
const char* daysText(uint8_t d, char* buf, size_t n) {
  for (int i = 0; i < 4; i++) if (DAYS_PRESET[i] == d) { snprintf(buf, n, "%s", DAYS_PRESET_TXT[i]); return buf; }
  const char* L = "SMTWTFS"; int k = 0;
  for (int i = 0; i < 7 && k < (int)n - 1; i++) buf[k++] = (d >> i & 1) ? L[i] : '-';
  buf[k] = 0; return buf;
}
uint32_t alarmNextOne(uint8_t i, uint32_t after) {
  const Alarm& a = S.al[i];
  if (!a.on || !R.timeSynced) return 0;
  time_t x = after; struct tm t; localtime_r(&x, &t);
  for (int d = 0; d < 8; d++) {
    struct tm c = t; c.tm_mday += d; c.tm_hour = a.h; c.tm_min = a.m; c.tm_sec = 0; c.tm_isdst = -1;
    time_t e = mktime(&c);
    if (e > (time_t)after && (a.days == 0 || (a.days >> c.tm_wday & 1))) return (uint32_t)e;
  }
  return 0;
}
uint32_t alarmNext(uint32_t after, uint8_t* idx = nullptr) {
  uint32_t best = 0;
  for (uint8_t i = 0; i < ALARM_N; i++) {
    uint32_t e = alarmNextOne(i, after);
    if (e && (!best || e < best)) { best = e; if (idx) *idx = i; }
  }
  return best;
}
// An alarm rings if its time passed at most ALARM_LATE_S ago (the CPU can be busy or asleep at the exact second).
#define ALARM_LATE_S 600
// First alarm that is due and has not rung for that occurrence. Every alarm is checked, not only the earliest.
bool alarmDue(uint32_t n, uint8_t* idx = nullptr, uint32_t* at = nullptr) {
  if (!R.timeSynced || n < ALARM_LATE_S) return false;
  for (uint8_t i = 0; i < ALARM_N; i++) {
    uint32_t a = alarmNextOne(i, n - ALARM_LATE_S);
    if (a && a <= n && R.alarmFired[i] != a) { if (idx) *idx = i; if (at) *at = a; return true; }
  }
  return false;
}
// After an alarm is edited or switched: an occurrence that already lies in the past counts as done, so it does not ring late.
void alarmRearm(uint8_t i) {
  uint32_t n = nowS(), a = (R.timeSynced && n >= ALARM_LATE_S) ? alarmNextOne(i, n - ALARM_LATE_S) : 0;
  R.alarmFired[i] = (a && a <= n) ? a : 0;
}
uint8_t alarmsOn() { uint8_t c = 0; for (auto& a : S.al) c += a.on; return c; }

// sunrise: screen + LED ramp during the 3 min before the next alarm
#define SUNRISE_S 180
uint32_t sunCancelAlarm = 0;                                  // a tap during the wake light skips it for that alarm
bool sunriseActive(float* prog = nullptr) {
  static uint32_t at = 0; static bool res = false; static float pr = 0;
  if (!at || millis() - at > 250) {
    at = millis() | 1; res = false;
    if (S.sunrise && !ring) {
      uint32_t n = nowS(), a = alarmNext(n);
      if (a && a != sunCancelAlarm && a - n <= SUNRISE_S) { res = true; pr = 1.f - (a - n) / (float)SUNRISE_S; }
    }
  }
  if (ring) res = false;
  if (prog) *prog = pr;
  return res;
}
void startRing(uint8_t kind, uint8_t idx = 0) {
  ring = kind; ringAlarm = idx; ringStartMs = millis(); wakeRequest = true;
  const Tone& tn = TONES[S.tone % TONE_N];
  sndPlay(tn.n, tn.len, true, 6);
  slog(kind == RING_ALARM ? "Alarm %u ringing" : "Timer done", idx + 1);
}
void stopRing() {
  if (ring != RING_TIMER) { R.snoozeUntil = 0; R.snoozeCount = 0; }   // stopping the timer tone keeps a snoozed alarm
  ring = RING_NONE; sndStop(); SFX(SFX_STOP);
}
void snoozeRing() {
  if (ring == RING_ALARM) { R.snoozeUntil = nowS() + 300; R.snoozeIdx = ringAlarm; R.snoozeCount++; toast("Snoozed 5 min"); }
  ring = RING_NONE; sndStop();
}
void ringUpdate() {
  if (!ring) return;
  uint32_t el = millis() - ringStartMs;
  snd.vol = (uint8_t)min<uint32_t>(VOL_LEVEL[max<uint8_t>(S.volume, 1)] * 2, 6 + el / 220);   // gentle -> loud
  if (snd.vol > 128) snd.vol = 128;
  if (remoteStopRing) { remoteStopRing = false; stopRing(); }
  if (el > 3UL * 60 * 1000) {                               // unattended: auto-snooze, max 3 times
    if (ring == RING_ALARM && R.snoozeCount < 3) snoozeRing(); else stopRing();
  }
}

// ═══ Focus (pomodoro) ═══════════════════════════════════════════════════════
enum { PS_IDLE = 0, PS_RUN, PS_PAUSE };
enum { PH_FOCUS = 0, PH_SHORT, PH_LONG };
const char* const PH_TXT[] = {"FOCUS", "BREAK", "LONG BREAK"};
uint32_t pomLen(uint8_t ph) { return 60u * (ph == PH_FOCUS ? S.pomWork : ph == PH_SHORT ? S.pomShort : S.pomLong); }
int32_t pomRemaining() { return R.pomState == PS_RUN ? (int32_t)(R.pomEnd - nowS()) : R.pomRemain; }
void pomRollDay() { struct tm t; localNow(t); if (R.pomYday != t.tm_yday) { R.pomYday = t.tm_yday; R.pomToday = 0; R.pomMinutesToday = 0; } }
void pomToggle() {
  if (R.pomState == PS_RUN) { R.pomRemain = max<int32_t>(0, R.pomEnd - nowS()); R.pomState = PS_PAUSE; SFX(SFX_STOP); }
  else { if (R.pomState == PS_IDLE) R.pomRemain = pomLen(R.pomPhase); R.pomEnd = nowS() + R.pomRemain; R.pomState = PS_RUN; SFX(SFX_START); }
}
void pomReset() { R.pomState = PS_IDLE; R.pomPhase = PH_FOCUS; R.pomCycle = 0; R.pomRemain = pomLen(PH_FOCUS); }
void pomAdvance(bool natural) {
  if (R.pomPhase == PH_FOCUS) {
    if (natural) { pomRollDay(); R.pomToday++; R.pomMinutesToday += S.pomWork; }
    R.pomCycle++;
    R.pomPhase = (R.pomCycle % 4 == 0) ? PH_LONG : PH_SHORT;
  } else R.pomPhase = PH_FOCUS;
  R.pomRemain = pomLen(R.pomPhase); R.pomEnd = nowS() + R.pomRemain; R.pomState = PS_RUN;
  if (natural) { JINGLE(SFX_DONE); wakeRequest = true; toast(R.pomPhase == PH_FOCUS ? "Back to focus" : "Break time!", 2500); }
}

// ═══ Timer / stopwatch ══════════════════════════════════════════════════════
enum { TS_IDLE = 0, TS_RUN, TS_PAUSE };
int32_t tmrRemaining() { return R.tmrState == TS_RUN ? (int32_t)(R.tmrEnd - nowS()) : R.tmrRemain; }
void timerAdd(int32_t d) { R.tmrSet += d; if (R.tmrSet > 99 * 60) R.tmrSet = 0; R.tmrRemain = R.tmrSet; }
void timerStart() { if (R.tmrSet <= 0) return; R.tmrRemain = R.tmrSet; R.tmrEnd = nowS() + R.tmrRemain; R.tmrState = TS_RUN; SFX(SFX_START); }
int64_t swElapsed() { return R.swAcc + (R.swRun ? nowMs() - R.swStart : 0); }

// ═══ World clock ════════════════════════════════════════════════════════════
struct City { const char* name; const char* tz; };
const City CITIES[] = {
  {"Stuttgart", "CET-1CEST,M3.5.0,M10.5.0/3"}, {"London", "GMT0BST,M3.5.0/1,M10.5.0"}, {"New York", "EST5EDT,M3.2.0,M11.1.0"},
  {"Dubai", "<+04>-4"}, {"Singapore", "<+08>-8"}, {"Tokyo", "JST-9"},
  {"San Francisco", "PST8PDT,M3.2.0,M11.1.0"}, {"Sydney", "AEST-10AEDT,M10.1.0,M4.1.0/3"}, {"Moscow", "MSK-3"},
  {"Kolkata", "IST-5:30"}, {"Paris", "CET-1CEST,M3.5.0,M10.5.0/3"}, {"Toronto", "EST5EDT,M3.2.0,M11.1.0"},
};
#define CITYSET_N 4
int32_t cityOff[3] = {0, 0, 0}; uint32_t cityOffAt = 0; uint8_t cityOffSet = 255;
void cityOffsetsRefresh() {
  uint32_t n = nowS();
  if (cityOffSet == S.citySet && n - cityOffAt < 60) return;
  for (int i = 0; i < 3; i++) cityOff[i] = tzOffsetFor(CITIES[(S.citySet % CITYSET_N) * 3 + i].tz, n);
  cityOffAt = n; cityOffSet = S.citySet;
}

// ═══ Weather codes (WMO) ════════════════════════════════════════════════════
enum WxIcon { WI_SUN, WI_PARTLY, WI_CLOUD, WI_FOG, WI_DRIZZLE, WI_RAIN, WI_SNOW, WI_STORM };
WxIcon wxIcon(uint8_t c) {
  if (c == 0) return WI_SUN;
  if (c <= 2) return WI_PARTLY;
  if (c == 3) return WI_CLOUD;
  if (c == 45 || c == 48) return WI_FOG;
  if (c >= 51 && c <= 57) return WI_DRIZZLE;
  if ((c >= 61 && c <= 67) || (c >= 80 && c <= 82)) return WI_RAIN;
  if ((c >= 71 && c <= 77) || c == 85 || c == 86) return WI_SNOW;
  if (c >= 95) return WI_STORM;
  return WI_CLOUD;
}
const char* wxText(uint8_t c) {
  if (c == 0) return "Clear sky";
  if (c == 1) return "Mostly clear";
  if (c == 2) return "Partly cloudy";
  if (c == 3) return "Overcast";
  if (c == 45 || c == 48) return "Fog";
  if (c >= 51 && c <= 57) return "Drizzle";
  if (c >= 61 && c <= 67) return "Rain";
  if (c >= 71 && c <= 77) return "Snow";
  if (c >= 80 && c <= 82) return "Showers";
  if (c == 85 || c == 86) return "Snow showers";
  if (c >= 95) return "Thunderstorm";
  return "--";
}
void aqiInfo(int16_t a, const char** txt, uint16_t* col) {
  if (a < 0)         { *txt = "--";        *col = C565(120, 120, 130); }
  else if (a <= 50)  { *txt = "Good";      *col = COL_OK; }
  else if (a <= 100) { *txt = "Moderate";  *col = C565(255, 215, 0); }
  else if (a <= 150) { *txt = "Sensitive"; *col = C565(255, 140, 0); }
  else if (a <= 200) { *txt = "Unhealthy"; *col = COL_BAD; }
  else if (a <= 300) { *txt = "Very bad";  *col = C565(170, 60, 200); }
  else               { *txt = "Hazardous"; *col = C565(140, 20, 40); }
}

// ═══ Night mode & hourly chime ══════════════════════════════════════════════
void nightEvaluate() {
  // display night mode removed (it blanked the backlight); nightNow stays false.
  // nightFrom/nightTo now only define the hourly-chime quiet hours.
}
uint32_t nextChimeS() {
  if (!S.chime || !R.timeSynced) return 0;
  uint32_t n = nowS();
  uint32_t loc = (uint32_t)((int64_t)n + localOffsetS());
  uint32_t next = n + (3600 - loc % 3600);                    // next local full hour
  for (int i = 0; i < 24; i++, next += 3600) {               // skip quiet (night) hours
    time_t x = next; struct tm t; localtime_r(&x, &t);
    if (!inHourWindow(t.tm_hour, S.nightFrom, S.nightTo)) return next;
  }
  return 0;
}
void chimeService() {
  if (!S.chime || !R.timeSynced || ring) return;
  struct tm t; localNow(t);
  if (t.tm_min == 0 && t.tm_sec < 30 && R.lastChimeHour != t.tm_hour && !inHourWindow(t.tm_hour, S.nightFrom, S.nightTo)) {
    R.lastChimeHour = t.tm_hour; JINGLE(SFX_HOUR);
  }
}

// ═══ Breathe ════════════════════════════════════════════════════════════════
struct BreathPat { const char* name; uint8_t in, hold1, out, hold2; };
const BreathPat BREATH[] = {{"Box 4-4-4-4", 4, 4, 4, 4}, {"Relax 4-7-8", 4, 7, 8, 0}, {"Calm 4-6", 4, 0, 6, 0}};
#define BREATH_N 3
bool breathRun = false; uint32_t breathT0 = 0; uint16_t breathCycles = 0;
// returns phase 0..3, fraction in phase, and lung level 0..1
uint8_t breathState(float& frac, float& level) {
  const BreathPat& p = BREATH[S.breathPat % BREATH_N];
  float cyc = p.in + p.hold1 + p.out + p.hold2;
  float t = fmodf((millis() - breathT0) / 1000.f, cyc);
  if (t < p.in) { frac = t / p.in; level = easeInOut(frac); return 0; }
  t -= p.in;
  if (t < p.hold1) { frac = t / p.hold1; level = 1; return 1; }
  t -= p.hold1;
  if (t < p.out) { frac = t / p.out; level = 1 - easeInOut(frac); return 2; }
  t -= p.out; frac = p.hold2 ? t / p.hold2 : 1; level = 0; return 3;
}

// ═══ Flappy (one-button game) ═══════════════════════════════════════════════
struct Pipe { float x; int8_t gapY; bool scored; };
struct { bool alive, started; float y, v; Pipe p[3]; uint16_t score; uint32_t deadAt; } fl;
void flReset() {
  fl.alive = true; fl.started = false; fl.y = 50; fl.v = 0; fl.score = 0;
  for (int i = 0; i < 3; i++) fl.p[i] = {170.f + i * 62, (int8_t)random(28, 76), false};
}
void flFlap() {
  if (!fl.alive) { if (millis() - fl.deadAt > 600) flReset(); return; }
  fl.started = true; fl.v = -95; SFX(SFX_FLAP);
}
void flStep(float dt) {
  if (!fl.alive || !fl.started) return;
  fl.v += 260 * dt; fl.y += fl.v * dt;
  float sp = 48 + min<int>(fl.score, 30) * 1.2f;
  for (auto& p : fl.p) {
    p.x -= sp * dt;
    if (p.x < -14) { p.x += 186; p.gapY = random(28, 76); p.scored = false; }
    if (!p.scored && p.x + 12 < 36) { p.scored = true; fl.score++; SFX(SFX_SCORE); }
    bool inX = 36 + 5 > p.x && 36 - 5 < p.x + 12;
    if (inX && (fl.y - 4 < p.gapY - 17 || fl.y + 4 > p.gapY + 17)) fl.alive = false;
  }
  if (fl.y > CH - 4 || fl.y < 0) fl.alive = false;
  if (!fl.alive) {
    fl.deadAt = millis(); JINGLE(SFX_DIE);
    if (fl.score > S.gameBest) { S.gameBest = fl.score; markSettings(); toast("New best!"); }
  }
}

// ═══ Scheduler: everything that must happen even while asleep ═══════════════
void serviceEvents() {
  static uint32_t lastN = 0;
  uint32_t n = nowS();
  if (n == lastN) return;
  lastN = n;
  if (shiftPending) applyShift();
  if (!ring && R.timeSynced) {
    uint8_t idx = 0; uint32_t a = 0;
    if (alarmDue(n, &idx, &a)) {
      R.alarmFired[idx] = a; R.snoozeCount = 0; startRing(RING_ALARM, idx);
      if (S.al[idx].days == 0) { S.al[idx].on = false; markSettings(); }
    }
  }
  if (!ring && R.snoozeUntil && n >= R.snoozeUntil) { R.snoozeUntil = 0; startRing(RING_ALARM, R.snoozeIdx); }
  if (!ring && R.tmrState == TS_RUN && (int32_t)(R.tmrEnd - n) <= 0) { R.tmrState = TS_IDLE; R.tmrRemain = R.tmrSet; startRing(RING_TIMER); }   // a timer that ends during an alarm rings after it
  if (R.pomState == PS_RUN && (int32_t)(R.pomEnd - n) <= 0) pomAdvance(true);
  chimeService();
  if (n % 30 == 0) nightEvaluate();
}
// earliest absolute second at which the CPU must be awake (0 = none)
uint32_t nextEventS() {
  uint32_t n = nowS(), best = 0;
  auto take = [&](uint32_t e) { if (e && e > n && (!best || e < best)) best = e; };
  if (alarmDue(n)) return n + 1;                             // an alarm is already waiting to ring
  uint32_t a = alarmNext(n);
  if (a) take((S.sunrise && a != sunCancelAlarm) ? (a > n + SUNRISE_S + 2 ? a - SUNRISE_S : n + 1) : a);
  take(R.snoozeUntil);
  if (R.tmrState == TS_RUN) take(R.tmrEnd);
  if (R.pomState == PS_RUN) take(R.pomEnd);
  take(nextChimeS());
  return best;
}
bool chimeDue() {
  if (!S.chime || !R.timeSynced) return false;
  struct tm t; localNow(t);
  return t.tm_min == 0 && t.tm_sec < 30 && R.lastChimeHour != t.tm_hour && !inHourWindow(t.tm_hour, S.nightFrom, S.nightTo);
}
bool eventDue() {
  uint32_t n = nowS();
  if (alarmDue(n)) return true;
  if (R.snoozeUntil && n >= R.snoozeUntil) return true;
  if (R.tmrState == TS_RUN && (int32_t)(R.tmrEnd - n) <= 0) return true;
  if (R.pomState == PS_RUN && (int32_t)(R.pomEnd - n) <= 0) return true;
  return sunriseActive();
}
