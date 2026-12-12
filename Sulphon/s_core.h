#pragma once
/* ═══════════════════════════════════════════════════════════════════════════
   s_core.h — data model: themes, settings (NVS), runtime state (RTC RAM),
   time helpers, event log, shared flags.
   ═══════════════════════════════════════════════════════════════════════════ */

#define W   160
#define H   128
#define SB   16          // status bar
#define CH  (H - SB)     // content height 112

// ─── Colour ─────────────────────────────────────────────────────────────────
static constexpr uint16_t C565(uint8_t r, uint8_t g, uint8_t b) {
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}
#define COL_OK    C565(60, 230, 120)
#define COL_WARN  C565(255, 180, 40)
#define COL_BAD   C565(255, 70, 70)
#define COL_BLACK 0x0000
#define COL_WHITE 0xFFFF

struct Theme {
  const char* name;
  uint16_t bgTop, bgBot, card, cardHi, pri, acc, txt, sub, dim;
  uint8_t  lr, lg, lb;                        // ambient LED colour
};
const Theme THEMES[] = {
  {"Aurora", C565(6,10,30),  C565(22,6,44),  C565(24,30,62), C565(44,52,96),  C565(0,220,255),  C565(200,120,255), COL_WHITE, C565(150,165,205), C565(60,70,110),  25,170,255},
  {"Ember",  C565(22,6,4),   C565(44,12,6),  C565(58,26,20), C565(92,42,30),  C565(255,122,40), C565(255,214,90),  COL_WHITE, C565(215,172,150), C565(104,62,50),  255,50,0},
  {"Mint",   C565(2,20,18),  C565(4,34,26),  C565(14,52,44), C565(26,82,68),  C565(40,240,170), C565(180,255,90),  COL_WHITE, C565(150,208,192), C565(50,92,82),   30,255,90},
  {"Sakura", C565(28,8,22),  C565(42,12,36), C565(66,28,54), C565(102,46,82), C565(255,112,182),C565(140,205,255), COL_WHITE, C565(222,172,202), C565(102,62,92),  255,40,120},
  {"Mono",   C565(8,8,10),   C565(22,22,26), C565(36,36,42), C565(62,62,72),  C565(236,236,242),C565(255,182,60),  COL_WHITE, C565(152,152,162), C565(72,72,82),   170,150,140},
  {"Solar",  C565(0,0,6),    C565(4,4,20),   C565(18,18,38), C565(38,38,66),  C565(255,198,30), C565(70,192,255),  COL_WHITE, C565(142,152,192), C565(50,56,88),   255,110,0},
  {"Ocean",  C565(0,12,28),  C565(0,30,52),  C565(8,40,70),  C565(16,64,104), C565(60,200,255), C565(0,255,200),   COL_WHITE, C565(140,190,220), C565(40,80,110),  10,150,255},
};
#define THEME_N (sizeof(THEMES) / sizeof(THEMES[0]))
const Theme NIGHT_THEME =
  {"Night",  C565(4,0,0),    C565(10,0,0),   C565(26,4,4),   C565(44,8,8),    C565(200,30,20),  C565(150,40,10),   C565(190,40,30), C565(120,30,20), C565(60,12,10), 40,0,0};
const Theme* T = &THEMES[0];

// ─── Pages ──────────────────────────────────────────────────────────────────
enum Page : uint8_t { P_CLOCK, P_WEATHER, P_SKY, P_FOCUS, P_TIMER, P_STOPWATCH, P_ALARMS,
                      P_WORLD, P_CALENDAR, P_BREATHE, P_GAME, P_POWER, P_SYSTEM, P_SETTINGS,
                      P_ABOUT, P_RADAR, P_COUNT };
const char* const PAGE_TITLE[P_COUNT] = {"CLOCK","WEATHER","SKY","FOCUS","TIMER","STOPWATCH","ALARMS",
  "WORLD","CALENDAR","BREATHE","FLAPPY","POWER","SYSTEM","SETTINGS","ABOUT","WI-FI SCOPE"};
const char* const PAGE_HINT[P_COUNT] = {
  "tap play \x07 2x 12/24h \x07 3x face",
  "tap view \x07 2x refresh",
  "sun & moon for your city",
  "tap start \x07 2x reset \x07 3x skip",
  "tap +1m \x07 2x +5m \x07 3x go",
  "tap run \x07 2x reset \x07 3x lap",
  "tap select \x07 2x on/off \x07 3x edit",
  "tap change cities",
  "tap prev \x07 2x next \x07 3x today",
  "tap start/stop \x07 2x pattern",
  "tap to flap!",
  "tap measure now",
  "live diagnostics",
  "tap next \x07 2x change \x07 3x back",
  "hold for next page",
  "tap start/stop",
};

// ─── Settings (NVS) ─────────────────────────────────────────────────────────
#define ALARM_N 4
struct Alarm { bool on; int8_t h, m; uint8_t days; };     // days bit0 = Sunday; 0 = once
#define SET_MAGIC 0x53554C0Cu
struct Settings {
  uint32_t magic;
  uint8_t  theme, bright, face, tone, timeoutIdx, deepIdx, wifiMode, citySet;
  bool     h24, sunrise, clicks, leds, chime, nightAuto, autoBright;
  uint8_t  nightFrom, nightTo, ledLevel, volume;
  Alarm    al[ALARM_N];
  uint8_t  pomWork, pomShort, pomLong, breathPat;
  uint16_t pageMask;
  uint16_t gameBest;
  float    lat, lon;
  char     tz[40], city[24], note[48];
};
Settings S;
char ntpHost[48] = DEFAULT_NTP;                     // Internet time server, own NVS key ("ntp")
char alName[ALARM_N][13] = {{0}};                    // alarm names, own NVS key so older saves stay valid

const uint16_t TIMEOUTS[]    = {10, 20, 30, 60, 0};
const char* const TIMEOUT_TXT[] = {"10 s", "20 s", "30 s", "60 s", "Never"};
const uint16_t DEEP_AFTER[]  = {40, 120, 900, 1800, 0};   // SECONDS of light sleep before deep
const char* const DEEP_TXT[] = {"40 s", "2 min", "15 min", "30 min", "Never"};
const char* const WIFI_TXT[] = {"Off", "Smart", "Awake"};
enum { WM_OFF = 0, WM_SMART, WM_AWAKE };
const char* const FACE_TXT[] = {"Neon", "Analog", "Orbit", "Retro", "Rings", "Words", "Matrix", "Window", "Sand", "Life", "Day", "Builder"};
#define FACE_N 12

void settingsDefaults() {
  memset(&S, 0, sizeof(S));
  S.magic = SET_MAGIC; S.theme = 0; S.bright = 3; S.face = 0; S.tone = 2;
  S.timeoutIdx = 1; S.deepIdx = 4; S.wifiMode = WM_SMART; S.citySet = 0;   // deepIdx 4 = "Never": light sleep only (bench: deep sleep drew ~84 mA on this build, light sleep 2 mA)
  S.h24 = false; S.sunrise = true; S.clicks = true; S.leds = true; S.chime = false;
  S.nightAuto = true; S.autoBright = true; S.nightFrom = 23; S.nightTo = 7; S.ledLevel = 2; S.volume = 2;
  S.al[0] = {false, 7, 0, 0x3E};                       // weekdays 07:00
  S.al[1] = {false, 9, 0, 0x41};                       // weekends 09:00
  S.al[2] = {false, 6, 30, 0x7F};
  S.al[3] = {false, 12, 0, 0};
  S.pomWork = 25; S.pomShort = 5; S.pomLong = 15; S.breathPat = 0;
  S.pageMask = 0xFFFF; S.gameBest = 0;
  S.lat = DEFAULT_LAT; S.lon = DEFAULT_LON;
  strncpy(S.tz, DEFAULT_TZ, sizeof(S.tz) - 1);
  strncpy(S.city, DEFAULT_CITY, sizeof(S.city) - 1);
}

// ─── Runtime (RTC RAM — survives deep sleep, lost on power loss) ────────────
struct Wx {
  bool     valid, day;
  float    t, feels, wind, pm25;
  uint8_t  hum, code, h0, uv;
  int16_t  aqi;
  int16_t  hT[12]; uint8_t hP[12];                    // hourly temp (0.1 °C) & rain %
  int16_t  dMax[4], dMin[4]; uint8_t dCode[4], dRain[4];
  uint32_t ep;
  uint8_t  cloud;                                      // cloud cover % (Window face)
};
#define RT_MAGIC 0x52544D10u
struct Runtime {
  uint32_t magic;
  uint8_t  page;
  bool     timeSynced;
  uint32_t lastNtp, lastNtpTry, lastWx;
  // Wi-Fi fast reconnect
  bool     fastOk; uint8_t bssid[6]; uint8_t chan;
  // alarms
  uint32_t alarmFired[ALARM_N], snoozeUntil; uint8_t snoozeIdx, snoozeCount;
  // focus
  uint8_t  pomState, pomPhase, pomCycle, pomToday; int16_t pomYday; uint16_t pomMinutesToday;
  uint32_t pomEnd; int32_t pomRemain;
  // timer
  uint8_t  tmrState; uint32_t tmrEnd; int32_t tmrRemain, tmrSet;
  // stopwatch
  bool     swRun; uint8_t lapN; int64_t swStart, swAcc, laps[3];
  // battery
  float    vLive, vRest, soc, anchorSoc, rate;          // rate = %/h learned
  uint32_t lastSample, anchorEp;
  uint8_t  hist[48], histN; bool charging, hasBatt, lowWarned;
  float    iAvg;                                         // usage-model average current (mA)
  uint32_t bmAwake, bmLight, bmWifi;                     // time counters at the last model sample
  // clock drift learning (RTC slow clock during sleep)
  float    ppm; uint64_t sleepUsSinceSync; int64_t sleepStartUs; float driftFrac;
  bool     syncPrecise;                                  // last sync came from an NTP reply (ms resolution), not HTTP Date / phone (1 s)
  // panel state for fast resume
  bool     panelAsleep, panelValid;
  // stats
  uint32_t boots, wakes, lightSleeps, deepSleeps, touchWakes;
  uint32_t awakeS, lightS, deepS;
  uint8_t  lastChimeHour;
  Wx       wx;
};
RTC_DATA_ATTR Runtime R;

void runtimeDefaults() {
  memset(&R, 0, sizeof(R));
  R.magic = RT_MAGIC; R.page = P_CLOCK; R.soc = -1; R.vRest = -1; R.pomYday = -1;
  R.tmrSet = 5 * 60; R.tmrRemain = R.tmrSet; R.pomRemain = 25 * 60; R.wx.aqi = -1; R.lastChimeHour = 255;
}

// ─── Persistence ────────────────────────────────────────────────────────────
Preferences prefs;
volatile bool settingsDirty = false; volatile uint32_t settingsDirtyAt = 0;
void markSettings() { settingsDirty = true; settingsDirtyAt = millis(); }
void applyTheme();
bool buddyOn = true;                                  // Settings > Buddy: the worker lives on the status bar (own NVS key)
void loadSettings() {
  settingsDefaults();
  if (prefs.getBytesLength("cfg") == sizeof(Settings)) {
    Settings tmp; prefs.getBytes("cfg", &tmp, sizeof(tmp));
    if (tmp.magic == SET_MAGIC) S = tmp;
  }
  if (prefs.getBytesLength("aln") == sizeof(alName)) prefs.getBytes("aln", alName, sizeof(alName));
  if (prefs.getUChar("dpm", 0) != 1) {                  // one-time: older saves have deep sleep at 40 s, switch to "Never"
    S.deepIdx = 4; prefs.putBytes("cfg", &S, sizeof(S)); prefs.putUChar("dpm", 1);
  }
  { extern bool devMute; devMute = prefs.getUChar("dmute", 0) == 1; }
  buddyOn = prefs.getUChar("buddy", 1) == 1;
  { String h = prefs.getString("ntp", DEFAULT_NTP); h.trim(); strlcpy(ntpHost, h.length() ? h.c_str() : DEFAULT_NTP, sizeof ntpHost); }
  if (prefs.getUChar("pm2", 0) != 1) {                  // one-time: show the new Radar page (bit 15) on older saves
    S.pageMask |= 1u << 15; prefs.putBytes("cfg", &S, sizeof(S)); prefs.putUChar("pm2", 1);
  }
  if (S.deepIdx > 4) S.deepIdx = 4;
  if (S.timeoutIdx > 4) S.timeoutIdx = 1;
  if (!S.pomWork) S.pomWork = 25;
  if (!S.pomShort) S.pomShort = 5;
  if (!S.pomLong) S.pomLong = 15;
  if (S.theme >= THEME_N) S.theme = 0;
  if (S.face >= FACE_N) S.face = 0;
  if (S.bright > 4) S.bright = 3;
  if (S.wifiMode > 2) S.wifiMode = WM_SMART;
  if (S.ledLevel > 3) S.ledLevel = 2;
  if (S.volume > 3) S.volume = 2;
  S.pageMask |= 1;                                      // clock can never be hidden
  S.tz[sizeof(S.tz) - 1] = 0; S.city[sizeof(S.city) - 1] = 0; S.note[sizeof(S.note) - 1] = 0;
  if (!S.tz[0]) strcpy(S.tz, DEFAULT_TZ);
  applyTheme();
}
void saveSettingsNow() {
  settingsDirty = false;                                // cleared first: a change made during the writes stays pending
  prefs.putBytes("cfg", &S, sizeof(S));
  prefs.putBytes("aln", alName, sizeof(alName));
  prefs.putFloat("rate", R.rate);
  prefs.putFloat("ppm", R.ppm);
  if (prefs.getString("ntp", DEFAULT_NTP) != ntpHost) prefs.putString("ntp", ntpHost);
}
// Host name check for the time server setting: letters, digits, '.', '-', ':' (IPv6 literals are not resolved), 1..47 chars.
bool ntpHostValid(const char* h) {
  size_t n = strlen(h);
  if (n < 1 || n >= sizeof ntpHost) return false;
  for (size_t i = 0; i < n; i++) if (!isalnum((unsigned char)h[i]) && h[i] != '.' && h[i] != '-') return false;
  return true;
}

// ─── Time helpers ───────────────────────────────────────────────────────────
static inline uint32_t nowS() { return (uint32_t)time(nullptr); }
// ISO 8601 week number (1..53): weeks start on Monday, week 1 holds the first Thursday of the year.
static inline int isoWeek(const struct tm& t) {
  int wd = (t.tm_wday + 6) % 7;                              // Monday = 0
  int w = (t.tm_yday - wd + 10) / 7;
  int y = t.tm_year + 1900;
  auto leap = [](int yr) { return (yr % 4 == 0 && yr % 100 != 0) || yr % 400 == 0; };
  if (w < 1) {                                               // belongs to the last week of the previous year
    int pd = 365 + (leap(y - 1) ? 1 : 0);
    return (t.tm_yday + pd - wd + 10) / 7;
  }
  if (w == 53) {                                             // week 53 exists only if 31 Dec is a Thursday or later
    int dec31wd = (wd + (364 + (leap(y) ? 1 : 0) - t.tm_yday)) % 7;
    if (dec31wd < 3) return 1;
  }
  return w;
}
static int64_t nowMs() { struct timeval tv; gettimeofday(&tv, nullptr); return (int64_t)tv.tv_sec * 1000 + tv.tv_usec / 1000; }
static void localNow(struct tm& t) { time_t n = time(nullptr); localtime_r(&n, &t); }
static void applyTZ() { setenv("TZ", S.tz, 1); tzset(); }
static void fmtHM(char* b, size_t n, int h, int m, bool h24) {
  if (h24) snprintf(b, n, "%02d:%02d", h, m);
  else { int hh = h % 12; if (!hh) hh = 12; snprintf(b, n, "%d:%02d", hh, m); }
}
static void fmtDur(char* b, size_t n, int32_t s) {
  if (s < 0) s = 0;
  if (s >= 3600) snprintf(b, n, "%ld:%02ld:%02ld", (long)(s / 3600), (long)((s / 60) % 60), (long)(s % 60));
  else snprintf(b, n, "%02ld:%02ld", (long)(s / 60), (long)(s % 60));
}
static void fmtAgo(char* b, size_t n, uint32_t s) {
  if (s < 90) snprintf(b, n, "%lus", (unsigned long)s);
  else if (s < 5400) snprintf(b, n, "%lum", (unsigned long)(s / 60));
  else if (s < 172800) snprintf(b, n, "%luh", (unsigned long)(s / 3600));
  else snprintf(b, n, "%lud", (unsigned long)(s / 86400));
}
static float easeOut(float t) { t = constrain(t, 0.f, 1.f); return 1 - (1 - t) * (1 - t) * (1 - t); }
static float easeInOut(float t) { t = constrain(t, 0.f, 1.f); return t < .5f ? 4 * t * t * t : 1 - powf(-2 * t + 2, 3) / 2; }
static void upcase(char* s) { for (; *s; s++) *s = toupper((unsigned char)*s); }

// Clock jumps (NTP / phone sync) shift every absolute deadline with them
// (written by the network task, applied by the main loop).
volatile int32_t pendingShift = 0; volatile bool shiftPending = false;
portMUX_TYPE shiftMux = portMUX_INITIALIZER_UNLOCKED;
void shiftAdd(int32_t d) { portENTER_CRITICAL(&shiftMux); pendingShift += d; shiftPending = true; portEXIT_CRITICAL(&shiftMux); }
void applyShift() {
  portENTER_CRITICAL(&shiftMux);
  int32_t d = pendingShift; pendingShift = 0; shiftPending = false;
  portEXIT_CRITICAL(&shiftMux);
  if (!d) return;
  if (R.pomEnd) R.pomEnd += d;
  if (R.tmrEnd) R.tmrEnd += d;
  if (R.snoozeUntil) R.snoozeUntil += d;
  if (R.lastSample) R.lastSample += d;
  if (R.anchorEp) R.anchorEp += d;
  if (R.swRun) R.swStart += (int64_t)d * 1000;
}

// ─── Event log (RAM ring, shown on System page + console + web) ─────────────
#define LOG_N 24
struct LogLine { uint32_t ep; char msg[36]; };
LogLine logBuf[LOG_N]; uint8_t logHead = 0, logCount = 0;
portMUX_TYPE logMux = portMUX_INITIALIZER_UNLOCKED;
void slog(const char* fmt, ...) {
  char b[36]; va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a);
  taskENTER_CRITICAL(&logMux);
  logBuf[logHead].ep = nowS(); memcpy(logBuf[logHead].msg, b, sizeof b);
  logHead = (logHead + 1) % LOG_N; if (logCount < LOG_N) logCount++;
  taskEXIT_CRITICAL(&logMux);
  Serial.printf("[%lu] %s\n", (unsigned long)millis(), b);
}

// ─── Shared flags / UI state ────────────────────────────────────────────────
volatile bool wakeRequest = false, remoteStopRing = false, otaActive = false;
volatile uint8_t otaPct = 0;
bool nightNow = false;
char toastMsg[48] = ""; uint32_t toastAt = 0, toastDur = 0;
void toast(const char* m, uint32_t dur = 1800) {
  strncpy(toastMsg, m, sizeof(toastMsg) - 1); toastMsg[sizeof(toastMsg) - 1] = 0; toastAt = millis(); toastDur = dur;
}
portMUX_TYPE wxMux = portMUX_INITIALIZER_UNLOCKED;
Wx wxCopy() { Wx w; taskENTER_CRITICAL(&wxMux); w = R.wx; taskEXIT_CRITICAL(&wxMux); return w; }

void applyTheme() { T = nightNow ? &NIGHT_THEME : &THEMES[S.theme % THEME_N]; }
bool inHourWindow(int h, uint8_t from, uint8_t to) { return from <= to ? (h >= from && h < to) : (h >= from || h < to); }
