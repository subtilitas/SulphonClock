// Test suite for the simulated firmware (see main.cpp for the helpers). Every test starts from a cold boot.
struct TestCase { const char* name; void (*fn)(); };

static time_t utc(int y, int mo, int d, int h = 0, int mi = 0, int s = 0) { return (time_t)(tzCivilDays(y, mo, d) * 86400LL + h * 3600 + mi * 60 + s); }

// ── time zones ───────────────────────────────────────────────────────────────
static void t_tz_known() {
  const char* CET = "CET-1CEST,M3.5.0,M10.5.0/3";
  CHECK_EQ(tzOffsetFor(CET, utc(2026, 1, 15, 12)), 3600);
  CHECK_EQ(tzOffsetFor(CET, utc(2026, 7, 15, 12)), 7200);
  CHECK_EQ(tzOffsetFor(CET, utc(2026, 3, 29, 0, 59, 59)), 3600);      // change at 01:00 UTC on the last Sunday of March
  CHECK_EQ(tzOffsetFor(CET, utc(2026, 3, 29, 1, 0, 0)), 7200);
  CHECK_EQ(tzOffsetFor(CET, utc(2026, 10, 25, 0, 59, 59)), 7200);
  CHECK_EQ(tzOffsetFor(CET, utc(2026, 10, 25, 1, 0, 0)), 3600);
  CHECK_EQ(tzOffsetFor("IST-5:30", T0), 19800);
  CHECK_EQ(tzOffsetFor("<+0530>-5:30", T0), 19800);
  CHECK_EQ(tzOffsetFor("EST5EDT", utc(2026, 7, 1)), -4 * 3600);       // no rule: US default
  CHECK_EQ(tzOffsetFor("EST5EDT,M3.2.0,M11.1.0", utc(2026, 12, 1)), -5 * 3600);
  CHECK_EQ(tzOffsetFor("AEST-10AEDT,M10.1.0,M4.1.0/3", utc(2026, 1, 1)), 11 * 3600);   // southern hemisphere: DST over new year
  CHECK_EQ(tzOffsetFor("AEST-10AEDT,M10.1.0,M4.1.0/3", utc(2026, 7, 1)), 10 * 3600);
  CHECK_EQ(tzOffsetFor("UTC0", T0), 0);
  CHECK_EQ(tzOffsetFor("", T0), 0);
  CHECK_EQ(tzOffsetFor("garbage", T0), 0);
  CHECK_EQ(tzOffsetFor("CET-1CEST,J60,J300", utc(2026, 7, 1)), 3600); // unsupported rule form: standard time
}
// The parser agrees with the C library for every built-in city, sampled every 6 hours over two years.
static void t_tz_matches_libc() {
  int bad = 0;
  for (auto& c : CITIES) {
    setenv("TZ", c.tz, 1); tzset();
    for (time_t n = utc(2026, 1, 1); n < utc(2028, 1, 1); n += 6 * 3600 + 17) {
      struct tm l; localtime_r(&n, &l);
      if (tzOffsetFor(c.tz, n) != (int32_t)l.tm_gmtoff) { if (!bad) printf("  tz mismatch %s at %lld\n", c.tz, (long long)n); bad++; }
    }
  }
  setenv("TZ", "UTC0", 1); tzset();
  CHECK_EQ(bad, 0);
}
static void t_tz_cache_follows_setting() {
  boot();
  strcpy(S.tz, "UTC0"); CHECK_EQ(localOffsetS(), 0);
  strcpy(S.tz, "IST-5:30"); CHECK_EQ(localOffsetS(), 19800);          // no 300 s stale value
  strcpy(S.tz, "UTC0");
}
static void t_iso_week() {
  auto wk = [](int y, int m, int d) { time_t n = utc(y, m, d, 12); struct tm t; gmtime_r(&n, &t); return isoWeek(t); };
  CHECK_EQ(wk(2026, 12, 11), 50);
  CHECK_EQ(wk(2027, 1, 1), 53);
  CHECK_EQ(wk(2027, 1, 4), 1);
  CHECK_EQ(wk(2024, 12, 30), 1);
  CHECK_EQ(wk(2021, 1, 3), 53);
  CHECK_EQ(wk(2026, 1, 1), 1);
  int bad = 0;                                                        // against strftime %V for 12 years
  for (time_t n = utc(2020, 1, 1, 12); n < utc(2032, 1, 1); n += 86400) { struct tm t; gmtime_r(&n, &t); char b[4]; strftime(b, sizeof b, "%V", &t); if (atoi(b) != isoWeek(t)) bad++; }
  CHECK_EQ(bad, 0);
}

// ── Internet time ────────────────────────────────────────────────────────────
static std::vector<uint8_t> ntpReply(const std::vector<uint8_t>& req, int64_t unixS, uint8_t liVnMode = 0x24, uint8_t stratum = 2) {
  std::vector<uint8_t> r(48, 0);
  r[0] = liVnMode; r[1] = stratum;
  if (req.size() >= 48) memcpy(&r[24], &req[40], 8);                  // origin = the client's transmit timestamp
  uint32_t s = (uint32_t)(unixS + 2208988800LL);
  r[40] = s >> 24; r[41] = s >> 16; r[42] = s >> 8; r[43] = s; r[44] = 0x80;   // + 0.5 s
  return r;
}
static void t_ntp_parse() {
  uint8_t nonce[8] = {1, 2, 3, 4, 5, 6, 7, 8}; std::vector<uint8_t> req(48, 0); memcpy(&req[40], nonce, 8);
  int64_t u = 0; uint32_t f = 0;
  auto ok = ntpReply(req, T0);
  CHECK(ntpParse(ok.data(), 48, nonce, &u, &f)); CHECK_EQ(u, T0); CHECK_EQ(f, 0x80000000u);
  CHECK(!ntpParse(ok.data(), 47, nonce, &u, &f));                     // short datagram
  auto bad = ok; bad[24] ^= 1; CHECK(!ntpParse(bad.data(), 48, nonce, &u, &f));          // not the answer to this request
  auto li3 = ntpReply(req, T0, 0xE4); CHECK(!ntpParse(li3.data(), 48, nonce, &u, &f));   // server not synchronised
  auto kod = ntpReply(req, T0, 0x24, 0); CHECK(!ntpParse(kod.data(), 48, nonce, &u, &f));// kiss-of-death (stratum 0)
  auto s16 = ntpReply(req, T0, 0x24, 16); CHECK(!ntpParse(s16.data(), 48, nonce, &u, &f));
  auto cli = ntpReply(req, T0, 0x23); CHECK(!ntpParse(cli.data(), 48, nonce, &u, &f));   // a client packet, not a reply
  auto old = ntpReply(req, 1000000000); CHECK(!ntpParse(old.data(), 48, nonce, &u, &f)); // 2001: before the firmware existed
  int64_t y2040 = utc(2040, 6, 1, 12);                                // NTP era 1
  auto era = ntpReply(req, y2040); CHECK(ntpParse(era.data(), 48, nonce, &u, &f)); CHECK_EQ(u, y2040);
}
static void t_ntp_sets_clock() {
  boot(); sim::wifiAvailable = true; R.timeSynced = false;
  sim::setWallClock(1000);                                            // clock unset, as after power-on
  sim::udpHandler = [](const std::string&, const std::vector<uint8_t>& q) { return ntpReply(q, T0 + 777); };
  R.tmrState = TS_RUN; R.tmrEnd = nowS() + 60;                        // a running timer keeps its remaining time
  doNtp(); applyShift();
  CHECK(R.timeSynced); CHECK(R.syncPrecise);
  CHECK(llabs((long long)nowS() - (T0 + 777)) <= 1);
  CHECK(llabs((long long)R.tmrEnd - (long long)nowS() - 60) <= 2);
  CHECK(!strcmp(ntpLastSrc, DEFAULT_NTP));
  CHECK(sim::dnsLog.size() == 1 && sim::dnsLog[0] == DEFAULT_NTP);
}
static void t_ntp_configured_server_and_fallback() {
  boot(); sim::wifiAvailable = true;
  strcpy(ntpHost, "time.example.org");
  sim::udpHandler = [](const std::string& host, const std::vector<uint8_t>& q) {       // only the second fallback answers
    return host == NTP_FALLBACK_2 ? ntpReply(q, T0 + 5000) : std::vector<uint8_t>(); };
  doNtp(); applyShift();
  CHECK(sim::dnsLog.size() == 3);
  CHECK(sim::dnsLog.size() >= 1 && sim::dnsLog[0] == "time.example.org");            // the configured server is asked first
  CHECK(!strcmp(ntpLastSrc, NTP_FALLBACK_2));
  CHECK(llabs((long long)nowS() - (T0 + 5000)) <= 12);
  // a server listed twice is asked once
  sim::dnsLog.clear(); strcpy(ntpHost, NTP_FALLBACK_1); sim::udpHandler = nullptr;
  doNtp();
  CHECK_EQ(sim::dnsLog.size(), 3);
}
static void t_ntp_rejects_spoofed_reply() {
  boot(); sim::wifiAvailable = true; uint32_t before = nowS();
  sim::udpHandler = [](const std::string&, const std::vector<uint8_t>& q) { auto r = ntpReply(q, T0 + 90000); r[30] ^= 0xFF; return r; };
  uint32_t last = R.lastNtp;
  doNtp();
  CHECK_EQ(R.lastNtp, last);                                          // no sync happened
  CHECK(nowS() - before < 120);
}
static void t_http_date_fallback() {
  boot(); sim::wifiAvailable = true; R.timeSynced = false; sim::setWallClock(1000);
  sim::tcpReply = "HTTP/1.1 200 OK\r\nDate: Sun, 18 Oct 2026 21:59:49 GMT\r\nContent-Length: 0\r\n\r\n";
  doNtp(); applyShift();
  CHECK(R.timeSynced); CHECK(!R.syncPrecise);
  CHECK(llabs((long long)nowS() - (long long)utc(2026, 10, 18, 21, 59, 49)) <= 2);     // Unix seconds, no second epoch shift
  CHECK(!strcmp(ntpLastSrc, "http date"));
}
static void t_ntp_no_network() {
  boot(); sim::wifiAvailable = false; uint32_t n0 = nowS();
  doNtp();
  CHECK(nowS() - n0 < 5); CHECK_EQ(R.lastNtp, 0);
}
static void t_ntp_host_setting() {
  boot();
  CHECK(!strcmp(ntpHost, DEFAULT_NTP));
  CHECK(ntpHostValid("ptbtime1.ptb.de")); CHECK(ntpHostValid("192.168.1.1"));
  CHECK(!ntpHostValid("")); CHECK(!ntpHostValid("bad host")); CHECK(!ntpHostValid("a/b")); CHECK(!ntpHostValid("0123456789012345678901234567890123456789012345678"));
  console("ntp ptbtime1.ptb.de");
  CHECK(!strcmp(ntpHost, "ptbtime1.ptb.de")); CHECK(netNeedNtp);
  console("ntp bad/host"); CHECK(!strcmp(ntpHost, "ptbtime1.ptb.de")); CHECK(has(sim::serialOut, "bad host name"));
  saveSettingsNow(); strcpy(ntpHost, "x"); loadSettings();
  CHECK(!strcmp(ntpHost, "ptbtime1.ptb.de"));                         // survives a restart
}

// ── web panel ────────────────────────────────────────────────────────────────
static void t_web_guard() {
  boot();
  uint8_t theme = S.theme;
  CHECK(has(http("/set?theme=3&ajax=1", false), " 403 "));             // no X-Sulphon header: refused, nothing changes
  CHECK_EQ(S.theme, theme);
  CHECK(has(http("/set?theme=3&ajax=1"), " 200 ")); CHECK_EQ(S.theme, 3);
  CHECK(has(http("/set?theme=1", true, "OPTIONS"), " 405 "));          // CORS preflight
  CHECK(has(http("/set?theme=1", true, "POST"), " 405 ")); CHECK_EQ(S.theme, 3);
  CHECK(has(http("/find", false), " 403 ")); CHECK(has(http("/act?wx=1", false), " 403 ")); CHECK(has(http("/settime?ep=1797000100", false), " 403 "));
  CHECK(has(http("/nope"), " 404 "));
  CHECK(has(http("/api", false), "\"fw\""));                           // read-only endpoints need no header
}
static void t_web_root_page() {
  boot();
  std::string p = http("/", false);
  CHECK(has(p, " 200 ")); CHECK(has(p, "Internet time")); CHECK(has(p, "name=ntp")); CHECK(has(p, DEFAULT_NTP)); CHECK(has(p, "X-Sulphon"));
  CHECK(p.size() > 8000);
}
static void t_web_ntp_setting() {
  boot();
  CHECK(has(http("/set?ntp=time.example.org&ajax=1"), " 200 ")); CHECK(!strcmp(ntpHost, "time.example.org")); CHECK(netNeedNtp);
  CHECK(has(http("/set?ntp=bad%20host&ajax=1"), " 400 ")); CHECK(!strcmp(ntpHost, "time.example.org"));
  CHECK(has(http("/set?ntp=&ajax=1"), " 200 ")); CHECK(!strcmp(ntpHost, DEFAULT_NTP));   // empty restores the default
  netNeedNtp = false; http("/act?ntp=1"); CHECK(netNeedNtp);
}
static void t_web_alarm_form_all_fields() {
  boot();
  std::string q = "/set?ajax=1";                                       // 4 alarms x (a, n, t, o, 7 days) = 44 pairs + ajax
  for (int i = 0; i < 4; i++) {
    char b[160]; snprintf(b, sizeof b, "&a%d=1&n%d=Al%d&t%d=0%d%%3A1%d&o%d=1", i, i, i, i, 6 + i, i, i); q += b;
    for (int d = 0; d < 7; d++) { snprintf(b, sizeof b, "&d%d%d=on", i, d); q += b; }
  }
  CHECK(has(http(q), " 200 "));
  CHECK(S.al[3].on); CHECK_EQ(S.al[3].h, 9); CHECK_EQ(S.al[3].m, 13); CHECK_EQ(S.al[3].days, 0x7F);   // the last alarm arrives complete
  CHECK(!strcmp(alName[3], "Al3"));
  std::string many = "/set?ajax=1"; for (int i = 0; i < 70; i++) many += "&x" + std::to_string(i) + "=1";
  CHECK(has(http(many), " 400 "));
}
static void t_web_settime_range() {
  boot(); uint32_t n = nowS();
  CHECK(has(http("/settime?ep=-5"), " 400 ")); CHECK(has(http("/settime?ep=99999999999"), " 400 ")); CHECK(has(http("/settime?ep=abc"), " 400 "));
  CHECK(nowS() - n < 5);
  CHECK(has(http("/settime?ep=1797003600"), " 200 ")); CHECK(llabs((long long)nowS() - 1797003600LL) <= 1); CHECK(!R.syncPrecise);
}
static void t_web_location_partial() {
  boot(); float la = S.lat, lo = S.lon;
  http("/set?lat=48.7&ajax=1"); CHECK(S.lat == la && S.lon == lo);     // latitude alone changes nothing
  http("/set?lat=nan&lon=nan&ajax=1"); CHECK(S.lat == la && S.lon == lo);
  http("/set?lat=48.78&lon=9.18&ajax=1"); CHECK(fabsf(S.lat - 48.78f) < .001f && fabsf(S.lon - 9.18f) < .001f);
  http("/set?lat=123&lon=-999&ajax=1"); CHECK(S.lat == 90 && S.lon == -180);
  uint8_t sh = S.pomShort; http("/set?pw=30&ajax=1"); CHECK_EQ(S.pomWork, 30); CHECK_EQ(S.pomShort, sh);
}
static void t_web_screen_mirror() {
  boot();
  std::string r = http("/screen.bmp", false);
  size_t body = r.find("\r\n\r\n");
  CHECK(body != std::string::npos);
  if (body != std::string::npos) { CHECK_EQ(r.size() - body - 4, 66 + (size_t)NW * NH * 2); CHECK(r[body + 4] == 'B' && r[body + 5] == 'M'); }
}

// ── alarms, timer ────────────────────────────────────────────────────────────
static void setAlarm(int i, time_t at, uint8_t days = 0x7F) { struct tm t; gmtime_r(&at, &t); S.al[i] = {true, (int8_t)t.tm_hour, (int8_t)t.tm_min, days}; alarmRearm(i); }
static void t_alarm_rings_and_snoozes() {
  boot(); S.sunrise = false;
  setAlarm(0, T0 + 120);
  run(60000); CHECK_EQ(ring, RING_NONE);
  run(70000); CHECK_EQ(ring, RING_ALARM);
  tap(); CHECK_EQ(ring, RING_NONE); CHECK(R.snoozeUntil > nowS());     // a tap snoozes for 5 minutes
  run(301000); CHECK_EQ(ring, RING_ALARM);
  hold(600); CHECK_EQ(ring, RING_NONE); CHECK_EQ(R.snoozeUntil, 0);    // a hold stops it
  run(120000); CHECK_EQ(ring, RING_NONE);                              // and it does not ring again for that minute
}
static void t_two_alarms_close_together() {
  boot(); S.sunrise = false;
  setAlarm(0, T0 + 60); setAlarm(1, T0 + 120);
  run(65000); CHECK_EQ(ring, RING_ALARM); CHECK_EQ(ringAlarm, 0);
  run(90000);                                                          // the second one comes due while the first rings
  hold(600); CHECK_EQ(ring, RING_NONE);
  run(3000); CHECK_EQ(ring, RING_ALARM); CHECK_EQ(ringAlarm, 1);       // it is not lost
  hold(600);
}
static void t_alarm_edit_does_not_ring_late() {
  boot(); S.sunrise = false;
  setAlarm(0, T0 + 60); run(65000); CHECK_EQ(ring, RING_ALARM); hold(600); CHECK_EQ(ring, RING_NONE);
  http("/set?ajax=1&a0=1&t0=20%3A01&o0=1&d00=on&d01=on&d02=on&d03=on&d04=on&d05=on&d06=on");   // the same alarm saved again
  run(5000); CHECK_EQ(ring, RING_NONE);
  S.al[0].on = false; alarmRearm(0); S.al[0].on = true; alarmRearm(0); // switched off and on within the late window
  run(5000); CHECK_EQ(ring, RING_NONE);
}
static void t_one_shot_alarm_switches_off() {
  boot(); S.sunrise = false;
  setAlarm(2, T0 + 60, 0); run(65000); CHECK_EQ(ring, RING_ALARM); CHECK(!S.al[2].on);
  hold(600);
}
static void t_timer_ring_keeps_snooze() {
  boot(); S.sunrise = false;
  R.snoozeUntil = nowS() + 200; R.snoozeIdx = 0; R.snoozeCount = 1;
  R.tmrSet = 10; R.tmrEnd = nowS() + 10; R.tmrState = TS_RUN;
  run(12000); CHECK_EQ(ring, RING_TIMER);
  tap(); CHECK_EQ(ring, RING_NONE); CHECK(R.snoozeUntil != 0);         // stopping the timer tone keeps the snoozed alarm
  run(200000); CHECK_EQ(ring, RING_ALARM); hold(600);
}
static void t_timer_during_alarm_is_deferred() {
  boot(); S.sunrise = false;
  setAlarm(0, T0 + 60); R.tmrSet = 90; R.tmrEnd = nowS() + 90; R.tmrState = TS_RUN;
  run(100000); CHECK_EQ(ring, RING_ALARM); CHECK_EQ(R.tmrState, TS_RUN);
  hold(600); run(2000); CHECK_EQ(ring, RING_TIMER); tap();
}
static void t_next_event() {
  boot(); S.sunrise = true; S.chime = false;
  CHECK_EQ(nextEventS(), 0);
  setAlarm(0, T0 + 3600);
  uint32_t a = alarmNext(nowS());
  CHECK_EQ(nextEventS(), a - SUNRISE_S);                               // wake light starts 180 s earlier
  sunCancelAlarm = a; CHECK_EQ(nextEventS(), a); sunCancelAlarm = 0;   // skipped wake light: no wake-up loop
  S.sunrise = false; CHECK_EQ(nextEventS(), a);
}

// ── gestures ─────────────────────────────────────────────────────────────────
static void t_gestures() {
  boot();
  CHECK_EQ(page, P_CLOCK);
  hold(600); CHECK_EQ(page, P_WEATHER);                                // hold 0.45-1.1 s: next page
  hold(1500); CHECK_EQ(page, P_CLOCK);                                 // hold 1.1-4.5 s: previous page
  bool h24 = S.h24; tap(2); CHECK(S.h24 != h24);                       // double tap on the clock: 12/24 h
  uint8_t f = S.face; tap(3); CHECK_EQ(S.face, (f + 1) % FACE_N);      // triple tap: next face
}
#if HAS_TOUCHSCREEN
static void swipe(int x0, int x1) { sim::touch(x0, 120); run(40); sim::touch((x0 + x1) / 2, 120); run(40); sim::touch(x1, 120); run(40); sim::release(); run(150); }
static void t_swipes_and_key() {
  boot();
  swipe(260, 60); CHECK_EQ(page, P_WEATHER);                           // finger moves left: next page
  swipe(60, 260); CHECK_EQ(page, P_CLOCK);                             // finger moves right: previous page
  swipe(150, 180); CHECK_EQ(page, P_CLOCK);                            // 30 px is a tap, not a swipe
  run(600);
  sim::pinLevel[PIN_KEY] = 0; run(600); sim::pinLevel[PIN_KEY] = 1; run(150); CHECK_EQ(page, P_WEATHER);   // BOOT key acts as the pad
  sim::touchPresent = false; run(300); sim::touchPresent = true;       // controller not answering: no crash, no phantom input
  CHECK_EQ(page, P_WEATHER);
}
static void t_codec_tone() {
  boot(); S.volume = 2; devMute = false;
  int w0 = sim::codecWrites;
  startRing(RING_TIMER); run(300);
  CHECK(sim::codecWrites > w0 || sim::i2sUp);                          // codec configured, I2S running
  if (sim::audioTaskFn) CHECK(sim::i2sUp);
  CHECK_EQ(sim::pinLevel[PIN_AMP_EN], 0);                              // amplifier enabled (active LOW)
  stopRing(); run(AUDIO_IDLE_MS + 2500);
  CHECK_EQ(sim::pinLevel[PIN_AMP_EN], 1);                              // quiet for AUDIO_IDLE_MS: amplifier and I2S off
  CHECK(!sim::i2sUp);
}
static void t_backlight_pwm() {
  boot(); run(1500);
  CHECK(sim::ledcDuty[pwmBL.ch] > 0);
}
#else
static void t_buzzer_tone() {
  boot(); S.volume = 2; devMute = false;
  startRing(RING_TIMER); run(300);
  CHECK(sim::ledcDuty[pwmBZ.ch] > 0);
  stopRing(); run(1500);
}
#endif

static void t_taps_on_every_page() {                                   // every page takes 1, 2 and 3 taps and both holds without a fault
  boot(); sim::wifiAvailable = false;
  for (int p = 0; p < P_COUNT; p++) {
    console((String("page ") + p).c_str()); run(400);
    for (int n = 1; n <= 3; n++) { tap(n); run(900); if (ring) { hold(600); } }
    CHECK(pw == PW_ON);
  }
  page = P_SETTINGS; transDir = 0;
  for (int i = 0; i < SET_N + 2; i++) { tap(1); run(700); tap(2); run(900); }     // walk the settings list, change each entry
  page = P_ALARMS; transDir = 0; run(300);
  for (int i = 0; i < 8; i++) { tap(3); run(500); tap(1); run(500); tap(2); run(500); }   // alarm editor: fields, values
  CHECK(S.al[0].h >= 0 && S.al[0].h < 24 && S.al[0].m >= 0 && S.al[0].m < 60);
}
static void t_qr_code() {
  boot();
  console("qr WIFI:T:nopass;S:Sulphon-Setup;;");
  CHECK(has(sim::serialOut, "QR n=")); CHECK(qrN >= 21);
  int dark = 0; for (int y = 0; y < qrN; y++) for (int x = 0; x < qrN; x++) dark += qrM[y][x] ? 1 : 0;
  CHECK(dark > qrN * qrN / 4 && dark < qrN * qrN * 3 / 4);
  CHECK(qrM[0][0] && qrM[0][6] && qrM[6][0] && !qrM[1][1] && qrM[3][3]);              // finder pattern, top left
  std::string longText(400, 'x'); console((std::string("qr ") + longText.substr(0, 80)).c_str());
}
// ── sleep ────────────────────────────────────────────────────────────────────
static void t_screen_timeout_and_wake() {
  boot(); S.timeoutIdx = 0; S.deepIdx = 4; S.wifiMode = WM_OFF;
  int ls0 = sim::lightSleeps;
  sim::sleepWakePinAfterMs = 20000; sim::onPinWake = [] { press(); };  // a finger lands 20 s into the sleep
  run(15000);                                                          // 10 s timeout: the sleep cycle runs until that touch
  CHECK(sim::lightSleeps > ls0);
  CHECK(R.lightS >= 19);
  run(300); unpress(); run(400);
  CHECK_EQ(pw, PW_ON);                                                 // a touch wakes it
  CHECK_EQ(page, P_CLOCK);                                             // the waking touch is not also an action
}
static void t_alarm_wakes_from_sleep() {
  boot(); S.timeoutIdx = 0; S.deepIdx = 4; S.wifiMode = WM_OFF; S.sunrise = false;
  setAlarm(0, T0 + 300);
  run(310000);
  CHECK_EQ(ring, RING_ALARM); CHECK_EQ(pw, PW_ON);
  hold(600);
}
static void t_critical_battery_keeps_setting() {
  boot(); S.timeoutIdx = 3;
  R.hasBatt = true; R.charging = false; R.soc = 1;
  CHECK(battCritical());
  run(2000);
  CHECK_EQ(S.timeoutIdx, 3);                                           // the saved timeout is not overwritten
}

// ── settings, console ────────────────────────────────────────────────────────
static void t_settings_roundtrip_and_clamps() {
  boot();
  S.theme = 2; S.face = 5; strcpy(S.city, "Stuttgart"); saveSettingsNow();
  S.theme = 0; loadSettings(); CHECK_EQ(S.theme, 2); CHECK_EQ(S.face, 5); CHECK(!strcmp(S.city, "Stuttgart"));
  S.timeoutIdx = 9; S.pomWork = 0; S.deepIdx = 77; S.theme = 200; saveSettingsNow(); loadSettings();
  CHECK_EQ(S.timeoutIdx, 1); CHECK_EQ(S.pomWork, 25); CHECK_EQ(S.deepIdx, 4); CHECK_EQ(S.theme, 0);
  markSettings(); saveSettingsNow(); CHECK(!settingsDirty);
}
static void t_console() {
  boot();
  console("status"); CHECK(has(sim::serialOut, "ntp    server " DEFAULT_NTP));
  float la = S.lat; console("loc 999 0"); CHECK(S.lat == la); CHECK(has(sim::serialOut, "lat -90..90"));
  console("loc 48.78 9.18"); CHECK(fabsf(S.lat - 48.78f) < .001f);
  console("pin 33 1"); CHECK(has(sim::serialOut, "pin not allowed"));
  char b[32]; snprintf(b, sizeof b, "pin %d 1", PIN_BL); console(b); CHECK(has(sim::serialOut, "gpio"));
  console("pin reset");
  console("alarm 2 06:45 on"); CHECK(S.al[1].on); CHECK_EQ(S.al[1].h, 6); CHECK_EQ(S.al[1].m, 45);
  console("bd time 99:99:99");                                         // out of range values are clamped, no crash
  console("page 4"); CHECK_EQ(page, P_TIMER);
  console("nonsense"); CHECK(has(sim::serialOut, "type help"));
  console("snap"); CHECK(has(sim::serialOut, "SNAP ")); CHECK(sim::serialOut.size() > (size_t)NW * NH * 2);
}
static void t_factory_reset_clears_credentials() {
  boot();
  credsSave("HomeNet", "secret"); saveSettingsNow();
  CHECK(sim::nvs.count("sulphonw/ssid") == 1);
  console("factory");
  CHECK(sim::restartRequested);
  int left = 0; for (auto& kv : sim::nvs) if (kv.first.compare(0, 9, "sulphonw/") == 0 || kv.first.compare(0, 8, "sulphon/") == 0) left++;
  CHECK_EQ(left, 0);                                                   // settings and Wi-Fi credentials are gone
}
static void t_deadlines_survive_millis_wrap() {
  boot();
  findUntil = millis() + 6000; run(7000); CHECK_EQ(findUntil, 0);      // cleared, so it cannot match again 49.7 days later
  toast("hello", 500); run(1000); CHECK_EQ(toastMsg[0], 0);
}

// ── rendering ────────────────────────────────────────────────────────────────
static int litPixels() { int n = 0; for (auto p : sim::panel.px) if (p) n++; return n; }
static void t_every_page_and_face_draws() {
  boot();
  CHECK_EQ(sim::panel.w, NW); CHECK_EQ(sim::panel.h, NH);
  for (int p = 0; p < P_COUNT; p++) { page = p; transDir = 0; run(300); CHECK(litPixels() > NW * NH / 20); }
  page = P_CLOCK;
  for (int f = 0; f < FACE_N; f++) { S.face = f; run(400); CHECK(litPixels() > NW * NH / 20); }
  for (int th = 0; th < (int)THEME_N; th++) { S.theme = th; applyTheme(); run(100); }
}
static void t_polar_day_and_night() {                                  // no sunrise or sunset: Sky page and Day face still draw
  boot(); S.lat = 78.2f; S.lon = 15.6f;
  SunInfo si = sunToday(); CHECK(si.rise < 0 || si.set < 0);
  page = P_SKY; transDir = 0; run(300); CHECK(litPixels() > 1000);
  page = P_CLOCK; S.face = 10; run(300); S.face = 7; run(300); S.face = 3; run(300);
  sim::setWallClock(utc(2026, 6, 21, 12)); run(300); page = P_SKY; run(300);
  CHECK(litPixels() > 1000);
}
static void t_sunset_after_midnight() {                                // a zone far ahead of solar time: sunset falls after local midnight
  boot(); strcpy(S.tz, "XXX-12"); applyTZ(); S.lat = 40; S.lon = -60; sim::setWallClock(utc(2026, 6, 21, 12));
  SunInfo si = sunToday();
  CHECK(si.rise >= 0 && si.set >= 0); CHECK(si.set < si.rise);
  page = P_SKY; transDir = 0; run(300); page = P_CLOCK; S.face = 10; run(300);
  CHECK(litPixels() > 1000);
  strcpy(S.tz, "UTC0"); applyTZ();
}
static void t_overlays_and_wake_scene() {
  boot();
  toast("Saved"); run(300);
  wakePrevHour = 7; wakePrevStart = millis() | 1; run(1000); CHECK(wakePrevStart != 0);
  run(21000); CHECK_EQ(wakePrevStart, 0);
  otaWindowUntil = millis() + 60000; run(500);
  netPortalReq = false;
}

static const TestCase TESTS[] = {
  {"time zone: known offsets and transitions", t_tz_known},
  {"time zone: parser matches the C library", t_tz_matches_libc},
  {"time zone: offset cache follows the setting", t_tz_cache_follows_setting},
  {"calendar: ISO 8601 week number", t_iso_week},
  {"ntp: reply validation", t_ntp_parse},
  {"ntp: sync sets the clock and shifts deadlines", t_ntp_sets_clock},
  {"ntp: configured server first, then fallbacks", t_ntp_configured_server_and_fallback},
  {"ntp: reply with a wrong origin is ignored", t_ntp_rejects_spoofed_reply},
  {"ntp: HTTP Date fallback", t_http_date_fallback},
  {"ntp: no network", t_ntp_no_network},
  {"ntp: server setting (console, storage)", t_ntp_host_setting},
  {"web: state changes need the panel header", t_web_guard},
  {"web: main page", t_web_root_page},
  {"web: time server setting", t_web_ntp_setting},
  {"web: alarm form with all fields", t_web_alarm_form_all_fields},
  {"web: /settime range", t_web_settime_range},
  {"web: location and focus, partial input", t_web_location_partial},
  {"web: screen mirror size", t_web_screen_mirror},
  {"alarm: rings, snoozes, stops", t_alarm_rings_and_snoozes},
  {"alarm: two alarms one minute apart", t_two_alarms_close_together},
  {"alarm: editing does not ring late", t_alarm_edit_does_not_ring_late},
  {"alarm: one-shot switches itself off", t_one_shot_alarm_switches_off},
  {"timer: stopping it keeps a snoozed alarm", t_timer_ring_keeps_snooze},
  {"timer: ending during an alarm is deferred", t_timer_during_alarm_is_deferred},
  {"scheduler: next wake-up time", t_next_event},
  {"gestures: tap, double, triple, holds", t_gestures},
#if HAS_TOUCHSCREEN
  {"touch screen: swipes, BOOT key, missing controller", t_swipes_and_key},
  {"audio: codec tone and amplifier enable", t_codec_tone},
  {"backlight: PWM", t_backlight_pwm},
#else
  {"audio: buzzer tone", t_buzzer_tone},
#endif
  {"gestures: taps and holds on every page", t_taps_on_every_page},
  {"qr: code matrix", t_qr_code},
  {"sleep: screen timeout and wake by touch", t_screen_timeout_and_wake},
  {"sleep: alarm wakes the clock", t_alarm_wakes_from_sleep},
  {"battery: critical level keeps the timeout setting", t_critical_battery_keeps_setting},
  {"settings: storage round trip and clamps", t_settings_roundtrip_and_clamps},
  {"console: commands and input checks", t_console},
  {"console: factory reset clears credentials", t_factory_reset_clears_credentials},
  {"uptime: expired deadlines are cleared", t_deadlines_survive_millis_wrap},
  {"render: every page, face and theme", t_every_page_and_face_draws},
  {"render: polar day and night", t_polar_day_and_night},
  {"render: sunset after midnight", t_sunset_after_midnight},
  {"render: overlays and wake scene", t_overlays_and_wake_scene},
};
