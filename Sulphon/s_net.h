#pragma once
/* ═══════════════════════════════════════════════════════════════════════════
   s_net.h — network task (own FreeRTOS task, never blocks the UI):
   Wi-Fi with fast reconnect · NTP with sleep-drift learning · Open-Meteo
   weather + air quality · setup portal · web control panel · OTA
   ═══════════════════════════════════════════════════════════════════════════ */
#include <WiFiUdp.h>

MiniServer server(80);   // own non-blocking server (see s_http.h): WebServer stalls on idle browser connections
WiFiManager wm;
bool servicesUp = false, netStarted = false;
// RTC RAM: once per power-on, not once per deep-sleep wake (every wake is a reboot,
// so a plain global re-opened the setup AP / re-started the radio on every touch wake)
RTC_DATA_ATTR bool portalAutoDone = false, migrateDone = false;
uint32_t netFailAt = 0, portalT0 = 0;

bool otaWindowOpen() { return otaWindowUntil && (int32_t)(otaWindowUntil - millis()) > 0; }
bool radarWant();                                    // s_radar.h: the radar page keeps the radio up while it is open
bool netWantStay() { return otaActive || otaWindowOpen() || radarWant() || (S.wifiMode == WM_AWAKE && pw == PW_ON); }

// ─── Credentials (own NVS namespace; migrates the ones v10 saved) ──────────
void credsLoad() {
  Preferences np; np.begin("sulphonw", true);
  strlcpy(wifiSsid, np.getString("ssid", "").c_str(), sizeof wifiSsid); strlcpy(wifiPass, np.getString("pass", "").c_str(), sizeof wifiPass);
  np.end();
}
void credsSave(const String& s, const String& p) {
  strlcpy(wifiSsid, s.c_str(), sizeof wifiSsid); strlcpy(wifiPass, p.c_str(), sizeof wifiPass);
  Preferences np; np.begin("sulphonw", false); np.putString("ssid", s); np.putString("pass", p); np.end();
}
void credsMigrate() {
  if (wifiSsid[0] || migrateDone) return;
  migrateDone = true;
  WiFi.mode(WIFI_STA);
  wifi_config_t c; memset(&c, 0, sizeof(c));
  if (esp_wifi_get_config(WIFI_IF_STA, &c) == ESP_OK && c.sta.ssid[0]) {
    credsSave(String((const char*)c.sta.ssid), String((const char*)c.sta.password));
    slog("Wi-Fi migrated: %s", (const char*)c.sta.ssid);
  }
  WiFi.mode(WIFI_OFF);
}

// ─── Services ───────────────────────────────────────────────────────────────
void servicesStart() {
  MDNS.begin(HOSTNAME); MDNS.addService("http", "tcp", 80);
  server.begin();
  ArduinoOTA.setHostname(HOSTNAME); ArduinoOTA.setPassword(OTA_PASSWORD); ArduinoOTA.begin();
  servicesUp = true;
}
void servicesDown() {
  if (!servicesUp) return;
  ArduinoOTA.end(); server.stop(); MDNS.end();
  servicesUp = false;
}
void servicesLoop() {
  server.handleClient();
  ArduinoOTA.handle();
}
void netShutdown() {
  servicesDown();
  if (netState == NET_PORTAL) wm.stopConfigPortal();
  WiFi.disconnect(true); WiFi.mode(WIFI_OFF);
  netState = NET_OFF; ipStr[0] = 0;
}

// ─── Connect (cached BSSID + channel => ~1 s instead of ~4 s) ───────────────
bool waitConn(uint32_t ms) {
  uint32_t t = millis();
  while (millis() - t < ms) { if (WiFi.status() == WL_CONNECTED) return true; if (netOffReq) return false; vTaskDelay(pdMS_TO_TICKS(40)); }
  return false;
}
bool netConnect() {
  if (!wifiSsid[0]) return false;                     // no network saved: the setup portal opens only when asked (Settings > Wi-Fi setup)
  netState = NET_CONNECTING;
  uint32_t t0 = millis();
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.setHostname(HOSTNAME);
  WiFi.setTxPower(WIFI_POWER_8_5dBm);                       // known C3-SuperMini antenna fix
  bool fast = R.fastOk;
  if (fast) WiFi.begin(wifiSsid, wifiPass, R.chan, R.bssid, true);
  else      WiFi.begin(wifiSsid, wifiPass);
  WiFi.setTxPower(WIFI_POWER_8_5dBm);
  if (!waitConn(fast ? 4000 : 12000)) {
    if (!fast || netOffReq) { slog("Wi-Fi failed"); return false; }
    R.fastOk = false; WiFi.disconnect(); vTaskDelay(pdMS_TO_TICKS(100));
    WiFi.begin(wifiSsid, wifiPass); WiFi.setTxPower(WIFI_POWER_8_5dBm);
    if (!waitConn(12000)) { slog("Wi-Fi failed"); return false; }
  }
  { const uint8_t* bs = WiFi.BSSID(); if (bs) { R.fastOk = true; memcpy(R.bssid, bs, 6); R.chan = WiFi.channel(); } else R.fastOk = false; }
  strncpy(ipStr, WiFi.localIP().toString().c_str(), sizeof(ipStr) - 1);
  slog("Wi-Fi up %lums %ddBm", (unsigned long)(millis() - t0), WiFi.RSSI());
  return true;
}

// ─── NTP + drift learning ───────────────────────────────────────────────────
// The C3's RTC slow clock (RC oscillator) drifts during sleep. Each sync
// measures the error accumulated over the time spent asleep and learns a
// ppm correction that the power manager applies after every sleep.
//
// v12.1: uses a raw UDP NTP client instead of polling lwIP sntp status
// (status polling was unreliable and gave zero diagnostics), with an HTTP
// Date-header fallback against the weather host in case UDP/123 is
// blocked or lost on a marginal link.

// days-from-civil (Howard Hinnant) — avoids depending on newlib's timegm
static time_t utcFromCivil(int y, int m, int d, int hh, int mi, int ss) {
  y -= (m <= 2);
  int era = (y >= 0 ? y : y - 399) / 400;
  int yoe = y - era * 400;
  int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  int64_t days = (int64_t)era * 146097 + doe - 719468;
  return (time_t)(days * 86400LL + hh * 3600 + mi * 60 + ss);
}

// One SNTP v4 exchange. The reply is accepted only if it is a server reply (mode 4) from a synchronised server
// (leap indicator != 3, stratum 1..15) and echoes the random transmit timestamp of the request in its origin field.
// Result: Unix seconds and the 32-bit binary fraction. NTP era 1 (after 7 Feb 2036) is unfolded.
char ntpLastSrc[48] = "";                             // server that answered the last successful sync
#define TIME_MIN_S 1700000000LL                        // 2023-11-14: anything earlier is not a valid clock
#define TIME_MAX_S 4102444800LL                        // 2100-01-01
bool ntpParse(const uint8_t* b, int n, const uint8_t* nonce, int64_t* unixOut, uint32_t* fracOut) {
  if (n < 48) return false;
  uint8_t li = b[0] >> 6, mode = b[0] & 7, stratum = b[1];
  if (mode != 4 || li == 3 || stratum < 1 || stratum > 15) return false;
  if (memcmp(b + 24, nonce, 8) != 0) return false;                 // not the answer to this request
  uint32_t sec  = ((uint32_t)b[40] << 24) | ((uint32_t)b[41] << 16) | ((uint32_t)b[42] << 8) | b[43];
  uint32_t frac = ((uint32_t)b[44] << 24) | ((uint32_t)b[45] << 16) | ((uint32_t)b[46] << 8) | b[47];
  int64_t ntpS = sec;
  if (!(sec & 0x80000000u)) ntpS += 0x100000000LL;                 // era 1: 2036-02-07 .. 2104
  int64_t unixS = ntpS - 2208988800LL;
  if (unixS < TIME_MIN_S || unixS > TIME_MAX_S) return false;
  *unixOut = unixS; *fracOut = frac;
  return true;
}
bool ntpUdpOnce(const char* host, int64_t* unixOut, uint32_t* fracOut, uint32_t msTimeout) {
  IPAddress ip;
  if (!wifiHostByName(host, ip, 4000)) { slog("NTP dns fail %s", host); return false; }
  WiFiUDP udp;
  if (!udp.begin(1234 + (esp_random() & 0x3FFF))) return false;
  uint8_t pkt[48]; memset(pkt, 0, sizeof pkt);
  pkt[0] = 0x23;                                       // LI=0 VN=4 Mode=3 client
  uint8_t nonce[8]; esp_fill_random(nonce, sizeof nonce); memcpy(pkt + 40, nonce, 8);
  udp.beginPacket(ip, 123);
  bool sent = udp.write(pkt, 48) == 48 && udp.endPacket();
  bool ok = false;
  if (sent) {
    uint32_t t = millis();
    while (millis() - t < msTimeout && !ok) {
      int n = udp.parsePacket();
      if (n > 0) {
        uint8_t b[64]; int got = n > 64 ? 64 : n; got = udp.read(b, got);
        ok = ntpParse(b, got, nonce, unixOut, fracOut);
        if (!ok) slog("NTP reject %s len %d li-vn-mode %02X stratum %d", host, n, got > 0 ? b[0] : 0, got > 1 ? b[1] : 0);
        continue;                                      // a rejected datagram does not end the wait
      }
      vTaskDelay(pdMS_TO_TICKS(20));
    }
    if (!ok) slog("NTP no reply %s", host);
  } else slog("NTP udp fail %s", host);
  udp.stop();
  return ok;
}

// Coarse fallback when UDP port 123 is blocked: the Date header of an HTTP reply (1 s resolution). Result: Unix seconds.
bool httpTimeFallback(int64_t* unixOut) {
  WiFiClient cli;
  cli.setTimeout(5000);
  if (!cli.connect("api.open-meteo.com", 80, 5000)) { slog("HTTPFB connect fail"); return false; }
  cli.print("HEAD /v1/air-quality?latitude=0&longitude=0 HTTP/1.1\r\nHost: api.open-meteo.com\r\nConnection: close\r\n\r\n");
  String hdr; hdr.reserve(700);
  uint32_t t = millis();
  while (millis() - t < 6000) {
    int nc = cli.available();
    if (nc > 0) {
      for (int i = 0; i < nc && hdr.length() < 1500; i++) hdr += (char)cli.read();
      if (hdr.indexOf("\r\n\r\n") >= 0) break;
    } else if (!cli.connected()) {
      if (hdr.indexOf("\r\n\r\n") >= 0 || hdr.indexOf("ate:") >= 0) break;   // server FIN'd: take what we have
      break;
    } else vTaskDelay(pdMS_TO_TICKS(3));
  }
  cli.stop();
  const char* dp = strstr(hdr.c_str(), "ate:");        // Date: or date:
  if (!dp) { slog("HTTPFB hdrs %.64s", hdr.c_str()); return false; }
  dp += 3;                                             // dp now points at the colon the format starts with
  int day, yr, hh, mi, ss; char mon[4] = { 0 };
  // e.g. ": Sun, 18 Oct 2026 21:59:49 GMT"
  int conv = sscanf(dp, ":%*[^,], %d %3s %d %d:%d:%d", &day, mon, &yr, &hh, &mi, &ss);
  if (conv != 6) { slog("HTTPFB parse %d @ %.48s", conv, dp); return false; }
  static const char* MON[12] = { "Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec" };
  int mo = -1;
  for (int i = 0; i < 12; i++) if (!strncmp(mon, MON[i], 3)) mo = i;
  if (mo < 0 || day < 1 || day > 31 || yr < 2020 || yr > 2099 || hh > 23 || mi > 59 || ss > 60) { slog("HTTPFB bad date"); return false; }
  time_t u = utcFromCivil(yr, mo + 1, day, hh, mi, ss);
  if ((int64_t)u < TIME_MIN_S) { slog("HTTPFB past date"); return false; }
  *unixOut = (int64_t)u;
  return true;
}

// Sets the clock from the configured time server (ntpHost), then the fallback servers, then the HTTP Date header.
void doNtp() {
  R.lastNtpTry = nowS();
  int64_t sys0 = nowMs(), mono0 = esp_timer_get_time();
  const char* SRV[4] = { ntpHost, NTP_FALLBACK_1, NTP_FALLBACK_2, NTP_FALLBACK_3 };
  int64_t unixS = 0; uint32_t frac = 0; bool ok = false, viaHttp = false;
  for (uint8_t i = 0; i < 4 && !ok; i++) {
    bool dup = false;
    for (uint8_t k = 0; k < i; k++) if (!strcasecmp(SRV[k], SRV[i])) dup = true;
    if (!dup && SRV[i][0]) { ok = ntpUdpOnce(SRV[i], &unixS, &frac, 2500); if (ok) strlcpy(ntpLastSrc, SRV[i], sizeof ntpLastSrc); }
  }
  if (!ok && httpTimeFallback(&unixS)) { frac = 0; ok = true; viaHttp = true; strlcpy(ntpLastSrc, "http date", sizeof ntpLastSrc); }
  if (ok) {
    int64_t mono1 = esp_timer_get_time();
    // true time at the moment the answer arrived (ms)
    int64_t trueMs = unixS * 1000 + ((int64_t)frac * 1000 >> 32);
    int64_t errMs = trueMs - (sys0 + (mono1 - mono0) / 1000);  // how far the clock was off
    int64_t shiftS = errMs / 1000;
    if (shiftS > INT32_MAX) shiftS = INT32_MAX; if (shiftS < INT32_MIN) shiftS = INT32_MIN;
    shiftAdd((int32_t)shiftS);                                 // queued before the clock jumps, so no deadline is compared unshifted
    struct timeval tv;
    tv.tv_sec = (time_t)unixS;
    tv.tv_usec = (suseconds_t)(((int64_t)frac * 1000000 >> 32));
    settimeofday(&tv, nullptr);
    if (R.timeSynced) {
      float sleptS = R.sleepUsSinceSync / 1e6f;
      // The drift is learned only between two millisecond-resolution syncs.
      if (!viaHttp && R.syncPrecise && sleptS > 1800 && llabs(errMs) < 3600000) {
        float resid = errMs / 1000.f / sleptS * 1e6f;
        R.ppm = constrain(R.ppm + 0.7f * resid, -60000.f, 60000.f);
        slog("NTP %s err %lldms ppm %+.0f", ntpLastSrc, (long long)errMs, R.ppm);
      } else slog("NTP %s err %lldms", ntpLastSrc, (long long)errMs);
    } else slog("Time synced (%s)", ntpLastSrc);
    R.sleepUsSinceSync = 0;
    R.syncPrecise = !viaHttp;
    R.timeSynced = true; R.lastNtp = nowS();
  } else slog("NTP timeout");
}

// ─── Weather (Open-Meteo, no key) ───────────────────────────────────────────
bool httpGetJson(const String& url, JsonDocument& doc) {
  HTTPClient http; http.useHTTP10(true); http.setConnectTimeout(5000); http.setTimeout(7000);
  if (!http.begin(url)) return false;
  bool ok = false; int code = http.GET();
  if (code == HTTP_CODE_OK) ok = !deserializeJson(doc, http.getStream());
  else slog("HTTP %d", code);
  http.end();
  return ok;
}
void fetchWeather() {
  Wx w = wxCopy(); if (!w.valid) w.aqi = -1;
  String ll = String("latitude=") + String(S.lat, 3) + "&longitude=" + String(S.lon, 3);
  bool ok;
  {
    JSON_DOC(doc, 8192);
    String u = String("http://api.open-meteo.com/v1/forecast?") + ll +
      "&current=temperature_2m,relative_humidity_2m,apparent_temperature,weather_code,wind_speed_10m,is_day,uv_index,cloud_cover"
      "&hourly=temperature_2m,precipitation_probability&forecast_hours=12"
      "&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max&forecast_days=4&timezone=auto";
    ok = httpGetJson(u, doc);
    if (ok) {
      JsonObject c = doc["current"];
      w.t = c["temperature_2m"] | 0.0f; w.feels = c["apparent_temperature"] | 0.0f;
      w.hum = c["relative_humidity_2m"] | 0; w.code = c["weather_code"] | 0;
      w.wind = c["wind_speed_10m"] | 0.0f; w.day = (c["is_day"] | 1) == 1; w.uv = (uint8_t)lroundf(c["uv_index"] | 0.0f);
      w.cloud = (uint8_t)constrain((int)(c["cloud_cover"] | 0), 0, 100);
      JsonArray ht = doc["hourly"]["temperature_2m"], hp = doc["hourly"]["precipitation_probability"], tm = doc["hourly"]["time"];
      for (int i = 0; i < 12; i++) {
        float v = i < (int)ht.size() ? (ht[i] | w.t) : w.t;
        w.hT[i] = (int16_t)lroundf(v * 10); w.hP[i] = i < (int)hp.size() ? (uint8_t)(hp[i] | 0) : 0;
      }
      const char* t0 = tm[0] | ""; if (strlen(t0) >= 13) w.h0 = atoi(t0 + 11);
      JsonObject d = doc["daily"];
      for (int i = 0; i < 4; i++) {
        w.dMax[i] = (int16_t)lroundf((d["temperature_2m_max"][i] | w.t) * 10);
        w.dMin[i] = (int16_t)lroundf((d["temperature_2m_min"][i] | w.t) * 10);
        w.dCode[i] = d["weather_code"][i] | 0; w.dRain[i] = d["precipitation_probability_max"][i] | 0;
      }
      w.valid = true; w.ep = nowS();
    }
  }
  {
    JSON_DOC(doc, 1024);
    if (httpGetJson(String("http://air-quality-api.open-meteo.com/v1/air-quality?") + ll + "&current=us_aqi,pm2_5", doc)) {
      w.aqi = doc["current"]["us_aqi"] | -1; w.pm25 = doc["current"]["pm2_5"] | 0.0f;
    }
  }
  if (ok) {
    taskENTER_CRITICAL(&wxMux); R.wx = w; taskEXIT_CRITICAL(&wxMux);
    R.lastWx = nowS(); slog("Weather %.1fC AQI %d", w.t, w.aqi);
    if (netWxForced) netToastMsg = "Weather updated";
  } else if (netWxForced) netToastMsg = "Weather fetch failed";
  netWxForced = false;
}

// ─── Setup portal (non-blocking WiFiManager) ────────────────────────────────
void netPortalLoop() {
  if (netPortalCancel) { netPortalCancel = false; netPortalReq = false; netShutdown(); return; }
  if (netState != NET_PORTAL) {
    servicesDown(); WiFi.disconnect(true); vTaskDelay(pdMS_TO_TICKS(100));
    wm.setConfigPortalBlocking(false); wm.setConfigPortalTimeout(180); wm.setTitle("Sulphon OS");
    wm.setCustomHeadElement("<style>body{background:radial-gradient(circle at 15% 0%,#1d2550,#06071a 65%)!important;color:#e8ecff!important;font-family:system-ui,sans-serif!important;min-height:100vh}"
      "h1,h2,h3{color:#00dcff!important;letter-spacing:.12em}a{color:#00dcff!important}div,form{color:#e8ecff}"
      "button,input[type=submit]{background:linear-gradient(90deg,#00dcff,#c878ff)!important;color:#05061a!important;border:0!important;border-radius:12px!important;font-weight:700!important;padding:12px!important}"
      "input,select{background:#0d1030!important;color:#fff!important;border:1px solid #2a3170!important;border-radius:10px!important;padding:9px!important}"
      ".msg{background:rgba(255,255,255,.06)!important;border-radius:14px!important;color:#e8ecff!important}.q{filter:invert(1)}</style>");
    wm.startConfigPortal(AP_NAME);
    netState = NET_PORTAL; portalT0 = millis(); slog("Portal started");
  }
  bool done = wm.process();
  if (done || (WiFi.status() == WL_CONNECTED && WiFi.SSID().length())) {
    credsSave(WiFi.SSID(), WiFi.psk());
    wm.stopConfigPortal();
    R.fastOk = false; netPortalReq = false; netState = NET_OFF;
    WiFi.disconnect(true); WiFi.mode(WIFI_OFF);
    netNeedNtp = netNeedWx = true; netToastMsg = "Wi-Fi saved"; slog("Wi-Fi saved");
    return;
  }
  if (!wm.getConfigPortalActive() || millis() - portalT0 > 190000) { netPortalReq = false; netShutdown(); netToastMsg = "Wi-Fi setup timed out"; }
}

// ─── The task ───────────────────────────────────────────────────────────────
void netTask(void*) {
  if (!wifiSsid[0]) credsLoad();
  credsMigrate();
  for (;;) {
    bool portal = netPortalReq || netState == NET_PORTAL;
    bool want = !netOffReq && (portal || ((S.wifiMode != WM_OFF || otaWindowOpen() || radarWant()) && (netNeedNtp || netNeedWx || netWantStay())));
    if (!want) {
      if (netState != NET_OFF && netState != NET_FAIL) netShutdown();
      if (netOffReq && netState == NET_FAIL) netState = NET_OFF;
      vTaskDelay(pdMS_TO_TICKS(40)); continue;
    }
    if (portal) { netPortalLoop(); vTaskDelay(pdMS_TO_TICKS(5)); continue; }
    if (WiFi.status() != WL_CONNECTED) {
      if (netState == NET_FAIL && millis() - netFailAt < 60000) {
        if (netWxForced) { netToastMsg = "Wi-Fi not reachable"; netWxForced = false; }   // a forced fetch inside the 60 s back-off is answered, not dropped silently
        netNtpForced = false; netNeedNtp = netNeedWx = false; vTaskDelay(pdMS_TO_TICKS(100)); continue; }
      servicesDown();
      if (!netConnect()) {
        netFailAt = millis(); netNeedNtp = netNeedWx = false;
        if (netWxForced) { netToastMsg = "Wi-Fi not reachable"; netWxForced = false; }
        WiFi.disconnect(true); WiFi.mode(WIFI_OFF);
        netState = netPortalReq ? NET_OFF : NET_FAIL; continue;
      }
      netState = NET_ONLINE;
    }
    if (netWantStay() && !servicesUp) servicesStart();       // bring the web panel up first: NTP/weather below block this task
    bool defer = otaWindowOpen() && !netWxForced && !netNtpForced;             // while the panel is open keep it responsive: background lookups wait
    netBusy = true;
    if (netNeedNtp && !defer) { doNtp(); netNeedNtp = false; netNtpForced = false; }
    if (netNeedWx && !defer)  { fetchWeather(); netNeedWx = false; }
    netBusy = false;
    if (netWantStay()) { if (!servicesUp) servicesStart(); servicesLoop(); vTaskDelay(pdMS_TO_TICKS(4)); }
    else netShutdown();
  }
}
void startNetTask() { if (!netStarted) { netStarted = true; xTaskCreate(netTask, "net", 10240, nullptr, 1, nullptr); } }

// ═══ Web control panel — http://sulphon.local ═══════════════════════════════
static void sc(const String& s) { server.sendContent(s); }
static void sc(const char* s) { server.sendContent(s); }
static String esc(const char* s) { String o; for (; *s; s++) { if (*s == '"') o += "&quot;"; else if (*s == '<') o += "&lt;"; else if (*s == '&') o += "&amp;"; else o += *s; } return o; }
static String opt(int v, int cur, const char* label) { return String("<option value=") + v + (v == cur ? " selected>" : ">") + label + "</option>"; }

void webKeepAlive() { if (otaWindowOpen() && otaWindowUntil - millis() < 4UL * 60 * 1000) otaWindowUntil = millis() + 5UL * 60 * 1000; }   // active use keeps the panel open
static String hx565(uint16_t c) {
  char b[8]; snprintf(b, sizeof b, "#%02x%02x%02x", ((c >> 11) & 31) * 255 / 31, ((c >> 5) & 63) * 255 / 63, (c & 31) * 255 / 31); return String(b);
}
// segmented radio group: name, current value, labels
static String seg(const char* name, int cur, std::initializer_list<const char*> labels) {
  String o = "<div class=seg>"; int i = 0;
  for (const char* l : labels) { o += String("<label><input type=radio name=") + name + " value=" + i + (i == cur ? " checked" : "") + "><span>" + l + "</span></label>"; i++; }
  return o + "</div>";
}
static const char WEB_CSS[] = R"CSS(
:root{--bg:#060714;--g:rgba(255,255,255,.05);--bd:rgba(255,255,255,.09);--tx:#e9ecff;--mu:#8e97c9;--a:#00dcff;--b:#c878ff;--ok:#38e08c}
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
html{background:var(--bg)}
body{margin:0;font:15px/1.5 system-ui,-apple-system,"Segoe UI",Roboto,sans-serif;color:var(--tx);min-height:100vh;background:radial-gradient(70% 38% at 12% 0,rgba(0,220,255,.20),transparent 70%),radial-gradient(60% 40% at 100% 6%,rgba(200,120,255,.18),transparent 70%),var(--bg)}
.w{max-width:600px;margin:auto;padding:20px 16px 110px}
.top{display:flex;align-items:center;justify-content:space-between;gap:12px;margin-bottom:6px}
.logo{font-weight:800;letter-spacing:.22em;font-size:20px;background:linear-gradient(90deg,var(--a),var(--b));-webkit-background-clip:text;background-clip:text;color:transparent}
.ver{font-size:12px;color:var(--mu)}
.card{background:var(--g);border:1px solid var(--bd);border-radius:22px;padding:18px;margin:14px 0;box-shadow:0 10px 40px rgba(0,0,0,.25)}
h2{margin:0 0 4px;font-size:16px;font-weight:700;letter-spacing:.01em}
.sub{margin:0 0 14px;font-size:13px;color:var(--mu)}
.hero{padding:22px 20px}
.clk{font-size:56px;font-weight:800;letter-spacing:-.02em;line-height:1;background:linear-gradient(90deg,#fff,#b9c4ff);-webkit-background-clip:text;background-clip:text;color:transparent}
.dt{color:var(--mu);margin:6px 0 16px}
.st{display:grid;grid-template-columns:repeat(3,1fr);gap:10px}
.st div{background:rgba(255,255,255,.045);border-radius:14px;padding:10px 12px}
.st b{display:block;font-size:20px}.st span{font-size:11.5px;color:var(--mu)}
.qa{display:grid;grid-template-columns:1fr 1fr;gap:10px}
button,.btn{font:inherit;font-weight:650;border:0;border-radius:14px;padding:13px 14px;color:var(--tx);background:rgba(255,255,255,.07);cursor:pointer;transition:.15s}
button:active{transform:scale(.97)}
.pri{background:linear-gradient(90deg,var(--a),var(--b));color:#04061a;width:100%;margin-top:16px}
.gh{padding:9px 14px;font-size:13px;background:rgba(255,255,255,.07)}
label.l{display:block;font-size:12.5px;color:var(--mu);margin:14px 0 6px}
input[type=text],input[type=time],input[type=number],select{width:100%;font:inherit;color:var(--tx);background:rgba(8,10,34,.7);border:1px solid #2a3170;border-radius:12px;padding:11px 12px;outline:0}
input:focus,select:focus{border-color:var(--a);box-shadow:0 0 0 3px rgba(0,220,255,.15)}
input[type=time]{color-scheme:dark}
.seg{display:flex;flex-wrap:wrap;gap:6px}
.seg input,.ch input,.dp input,.sw input{position:absolute;opacity:0;pointer-events:none}
.seg label{position:relative}
.seg span{display:block;padding:9px 14px;border-radius:12px;background:rgba(255,255,255,.06);border:1px solid transparent;font-size:14px;cursor:pointer}
.seg input:checked+span{background:rgba(0,220,255,.16);border-color:var(--a);color:#fff}
.themes{display:grid;grid-template-columns:repeat(auto-fill,minmax(104px,1fr));gap:8px}
.ch{position:relative}
.ch span{display:flex;align-items:center;gap:9px;padding:9px 11px;border-radius:14px;background:rgba(255,255,255,.05);border:1px solid transparent;font-size:13.5px;cursor:pointer}
.ch span:before{content:"";width:22px;height:22px;border-radius:50%;background:linear-gradient(135deg,var(--c1),var(--c2));box-shadow:0 0 12px var(--c1)}
.ch input:checked+span{border-color:var(--a);background:rgba(0,220,255,.12)}
.al{border:1px solid var(--bd);border-radius:18px;padding:14px;margin:0 0 12px;background:rgba(255,255,255,.03)}
.alt{display:flex;gap:12px;align-items:center}
.nm{background:transparent!important;border:0!important;border-bottom:1px dashed #3a4390!important;border-radius:0!important;padding:6px 2px!important;font-weight:650}
.sw{position:relative;flex:none}
.sw i{display:block;width:50px;height:30px;border-radius:15px;background:#2a3170;position:relative;transition:.2s;cursor:pointer}
.sw i:after{content:"";position:absolute;left:3px;top:3px;width:24px;height:24px;border-radius:50%;background:#fff;transition:.2s}
.sw input:checked+i{background:linear-gradient(90deg,var(--a),var(--b))}
.sw input:checked+i:after{left:23px}
.alb{display:flex;gap:12px;align-items:center;margin-top:12px;flex-wrap:wrap}
.alb input[type=time]{width:auto;font-size:26px;font-weight:700;padding:8px 12px}
.days{display:flex;gap:5px}
.dp{position:relative}
.dp span{display:grid;place-items:center;width:34px;height:34px;border-radius:50%;background:rgba(255,255,255,.06);font-size:13px;font-weight:650;cursor:pointer;color:var(--mu)}
.dp input:checked+span{background:linear-gradient(135deg,var(--a),var(--b));color:#04061a}
.pre{display:flex;gap:6px;margin-top:10px;flex-wrap:wrap}
.pre button{padding:6px 11px;font-size:12px;font-weight:600;background:rgba(255,255,255,.05);color:var(--mu)}
.row2{display:grid;grid-template-columns:1fr 1fr;gap:12px}
.row4{display:grid;grid-template-columns:repeat(4,1fr);gap:8px}
.hint{font-size:12px;color:var(--mu);margin:6px 0 0}
details{margin-top:12px}summary{cursor:pointer;color:var(--a);font-size:13.5px;padding:6px 0}
.pg{display:flex;flex-wrap:wrap;gap:6px;margin-top:8px}.pg span{padding:7px 11px}
pre{font-size:11.5px;color:var(--mu);white-space:pre-wrap;margin:8px 0 0}
.foot{text-align:center;font-size:12px;color:var(--mu);margin-top:20px}
#t{position:fixed;left:50%;bottom:26px;transform:translate(-50%,90px);background:#141a46;border:1px solid var(--a);padding:12px 20px;border-radius:30px;font-weight:650;opacity:0;transition:.3s;z-index:9;box-shadow:0 10px 40px rgba(0,0,0,.5)}
#t.s{transform:translate(-50%,0);opacity:1}#t.e{border-color:#ff5c7a}
)CSS";
static const char WEB_JS[] = R"JS(
const $=s=>document.querySelector(s);let tt;
{const f0=window.fetch.bind(window);window.fetch=(u,o)=>f0(u,Object.assign({headers:{'X-Sulphon':'1'}},o||{}))}
function toast(m,bad){const t=$('#t');t.textContent=m;t.className='s'+(bad?' e':'');clearTimeout(tt);tt=setTimeout(()=>t.className='',2200)}
document.querySelectorAll('form[data-save]').forEach(f=>f.addEventListener('submit',e=>{e.preventDefault();
 const q=new URLSearchParams(new FormData(f));q.set('ajax',1);
 fetch('/set?'+q).then(r=>r.ok?toast('Saved to your clock'):toast('Could not save',1)).catch(()=>toast('No connection',1))}));
document.querySelectorAll('[data-a]').forEach(b=>b.addEventListener('click',()=>{let u=b.dataset.a;if(u.includes('settime'))u+=Math.floor(Date.now()/1000);
 fetch(u).then(()=>toast(b.dataset.m||'Done')).catch(()=>toast('No connection',1))}));
$('#cl').addEventListener('click',()=>fetch('/act?close=1').then(()=>{document.body.innerHTML='<div style="padding:80px 24px;text-align:center;font:16px system-ui;color:#cfd6ff">Panel closed.<br>Open it again on the clock: Settings, Web panel.</div>'}));
document.querySelectorAll('.pre button').forEach(b=>b.addEventListener('click',e=>{e.preventDefault();const al=b.closest('.al'),m=b.dataset.d?b.dataset.d.split(',').map(Number):[];
 al.querySelectorAll('.days input').forEach((c,i)=>c.checked=m.includes(+c.dataset.b))}));
const C=[["Pune",18.52,73.86,"IST-5:30"],["Mumbai",19.08,72.88,"IST-5:30"],["Delhi",28.61,77.21,"IST-5:30"],["Bengaluru",12.97,77.59,"IST-5:30"],["Hyderabad",17.39,78.49,"IST-5:30"],["Chennai",13.08,80.27,"IST-5:30"],["Kolkata",22.57,88.36,"IST-5:30"],["Kathmandu",27.72,85.32,"<+0545>-5:45"],["Colombo",6.93,79.86,"<+0530>-5:30"],["Dhaka",23.81,90.41,"<+06>-6"],["Karachi",24.86,67.01,"PKT-5"],["Dubai",25.2,55.27,"<+04>-4"],["Riyadh",24.71,46.68,"<+03>-3"],["Tehran",35.69,51.39,"<+0330>-3:30"],["Istanbul",41.01,28.98,"<+03>-3"],["Moscow",55.76,37.62,"MSK-3"],["Cairo",30.04,31.24,"EET-2EEST,M4.5.5/0,M10.5.4/24"],["Nairobi",-1.29,36.82,"EAT-3"],["Lagos",6.52,3.38,"WAT-1"],["Johannesburg",-26.2,28.05,"SAST-2"],["London",51.51,-0.13,"GMT0BST,M3.5.0/1,M10.5.0"],["Paris",48.86,2.35,"CET-1CEST,M3.5.0,M10.5.0/3"],["Berlin",52.52,13.41,"CET-1CEST,M3.5.0,M10.5.0/3"],["Madrid",40.42,-3.7,"CET-1CEST,M3.5.0,M10.5.0/3"],["Rome",41.9,12.5,"CET-1CEST,M3.5.0,M10.5.0/3"],["Bangkok",13.76,100.5,"<+07>-7"],["Jakarta",-6.21,106.85,"WIB-7"],["Singapore",1.35,103.82,"<+08>-8"],["Hong Kong",22.32,114.17,"HKT-8"],["Manila",14.6,120.98,"PST-8"],["Tokyo",35.68,139.69,"JST-9"],["Seoul",37.57,126.98,"KST-9"],["Sydney",-33.87,151.21,"AEST-10AEDT,M10.1.0,M4.1.0/3"],["Auckland",-36.85,174.76,"NZST-12NZDT,M9.5.0,M4.1.0/3"],["Honolulu",21.31,-157.86,"HST10"],["Los Angeles",34.05,-118.24,"PST8PDT,M3.2.0,M11.1.0"],["Vancouver",49.28,-123.12,"PST8PDT,M3.2.0,M11.1.0"],["Denver",39.74,-104.99,"MST7MDT,M3.2.0,M11.1.0"],["Chicago",41.88,-87.63,"CST6CDT,M3.2.0,M11.1.0"],["Mexico City",19.43,-99.13,"CST6"],["New York",40.71,-74.01,"EST5EDT,M3.2.0,M11.1.0"],["Toronto",43.65,-79.38,"EST5EDT,M3.2.0,M11.1.0"],["Sao Paulo",-23.55,-46.63,"<-03>3"],["Buenos Aires",-34.6,-58.38,"<-03>3"]];
const cs=$('#city');if(cs){C.forEach((c,i)=>cs.add(new Option(c[0],i)));const cur=cs.dataset.cur;const k=C.findIndex(c=>c[0]===cur);cs.value=k>=0?k:'';
 cs.addEventListener('change',()=>{const c=C[cs.value];if(!c)return;$('#cn').value=c[0];$('#la').value=c[1];$('#lo').value=c[2];$('#tz').value=c[3]})}
(()=>{const v=$('#lv');if(!v)return;let busy=false;const nx=()=>{if(document.hidden||busy)return;busy=true;const i=new Image();i.onload=()=>{v.src=i.src;busy=false};i.onerror=()=>busy=false;i.src='/screen.bmp?'+Date.now()};setInterval(nx,1200)})();
(()=>{const c=$('#dc');if(!c)return;const g=c.getContext('2d');let col='#ffffff',sz=3,down=false,lx=0,ly=0;
 g.fillStyle='#000';g.fillRect(0,0,160,128);g.lineCap=g.lineJoin='round';
 const pt=e=>{const r=c.getBoundingClientRect();return[(e.clientX-r.left)*160/r.width,(e.clientY-r.top)*128/r.height]};
 const ln=(x,y)=>{g.strokeStyle=col;g.lineWidth=sz;g.beginPath();g.moveTo(lx,ly);g.lineTo(x,y);g.stroke();lx=x;ly=y};
 c.addEventListener('pointerdown',e=>{down=true;c.setPointerCapture(e.pointerId);[lx,ly]=pt(e);ln(lx+.01,ly)});
 c.addEventListener('pointermove',e=>{if(down){const[x,y]=pt(e);ln(x,y)}});
 ['pointerup','pointercancel'].forEach(k=>c.addEventListener(k,()=>down=false));
 document.querySelectorAll('#dsw [data-c]').forEach(b=>b.addEventListener('click',e=>{e.preventDefault();col=b.dataset.c;document.querySelectorAll('#dsw [data-c]').forEach(x=>x.style.outline='');b.style.outline='2px solid #fff'}));
 $('#dsz').addEventListener('click',e=>{e.preventDefault();sz=sz==3?6:sz==6?1.5:3;e.target.textContent='Brush '+(sz==3?'M':sz==6?'L':'S')});
 $('#dclr').addEventListener('click',e=>{e.preventDefault();g.fillStyle='#000';g.fillRect(0,0,160,128)});
 $('#dsend').addEventListener('click',async e=>{e.preventDefault();const d=g.getImageData(0,0,160,128).data;let cr=0,cg=0,cb=0,n=0;const bits=new Uint8Array(2560);
  for(let i=0;i<160*128;i++){const r=d[i*4],gg=d[i*4+1],b=d[i*4+2];if(r+gg+b>200){bits[i>>3]|=0x80>>(i&7);cr+=r;cg+=gg;cb+=b;n++}}
  if(!n){toast('Draw something first',1);return}
  const c565=(((cr/n)>>3)<<11|((cg/n)>>2)<<5|((cb/n)>>3)).toString(16);
  try{for(let p=0;p<4;p++){let h='';for(let i=p*640;i<p*640+640;i++)h+=bits[i].toString(16).padStart(2,'0');
   const r=await fetch('/doodle?p='+p+'&c='+c565+'&d='+h);if(!r.ok)throw 0}toast('Sent to your clock')}catch(_){toast('Could not send',1)}})})();
$('#tzdev')&&$('#tzdev').addEventListener('click',e=>{e.preventDefault();const o=-new Date().getTimezoneOffset(),s=o>=0?'-':'+',a=Math.abs(o);$('#tz').value='UTC'+s+Math.floor(a/60)+(a%60?':'+String(a%60).padStart(2,'0'):'')})
)JS";

void webRoot() {
  webKeepAlive();
  if (!panelSeen) { panelSeen = true; netToastMsg = "Panel connected"; }
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, "text/html", "");
  char b[200]; struct tm t; localNow(t);
  Wx w = wxCopy(); char e[24]; battEstimate(e, sizeof e);
  sc(F("<!doctype html><html lang=en><head><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'><meta name=theme-color content='#060714'><title>Sulphon OS</title><style>"));
  sc(WEB_CSS);
  sc(F("</style></head><body><div class=w><div class=top><div><div class=logo>SULPHON</div><div class=ver>v" FW_VERSION " &middot; control panel</div></div><button class=gh id=cl>Close panel</button></div>"));
  // ── hero
  char hm[12], dl[32]; strftime(hm, sizeof hm, S.h24 ? "%H:%M" : "%I:%M", &t); strftime(dl, sizeof dl, "%a %d %b", &t);
  sc(String("<section class='card hero'><div class=clk>") + (R.timeSynced ? hm : "--:--") + "</div><div class=dt>" + (R.timeSynced ? dl : "waiting for time") + " &middot; " + esc(S.city) + "</div><div class=st>");
  sc(String("<div><b>") + (R.hasBatt ? String(String(battPct()) + "%") : String("USB")) + "</b><span>battery " + e + "</span></div>");
  sc(String("<div><b>") + (w.valid ? String(String((int)lroundf(w.t)) + "&deg;") : String("--")) + "</b><span>" + (w.valid ? wxText(w.code) : "weather") + "</span></div>");
  sc(String("<div><b>") + (w.valid && w.aqi >= 0 ? String(w.aqi) : String("--")) + "</b><span>air quality</span></div></div></section>");
  // ── live mirror
  sc(F("<section class=card><h2>Live screen</h2><p class=sub>What your clock is showing right now.</p>"
       "<img id=lv src=/screen.bmp alt='clock screen' style='width:100%;aspect-ratio:" STR(NW) "/" STR(NH) ";border-radius:14px;image-rendering:pixelated;background:#000;display:block'>"
       "<div class=pre style='justify-content:center'><button data-a='/act?hold=-1' data-m='Previous page'>&#8592;</button><button data-a='/act?tap=1' data-m='Tap'>Tap</button>"
       "<button data-a='/act?tap=2' data-m='Double tap'>2x</button><button data-a='/act?tap=3' data-m='Triple tap'>3x</button>"
       "<button data-a='/act?hold=1' data-m='Next page'>&#8594;</button></div><p class=hint>The touch pad, from your phone.</p></section>"));
  // ── quick actions
  sc(F("<section class=card><h2>Quick actions</h2><p class=sub>One-tap helpers.</p><div class=qa>"
       "<button data-a='/settime?ep=' data-m='Time synced from this device'>Sync time from this device</button>"
       "<button data-a='/find' data-m='Your clock is flashing and beeping'>Find my clock</button>"
       "<button data-a='/act?wx=1' data-m='Refreshing weather'>Refresh weather</button>"
       "<button data-a='/act?test=1' data-m='Test alarm is ringing'>Test alarm</button></div></section>"));
  // ── doodle
  sc(F("<section class=card><h2>Draw on your clock</h2><p class=sub>Sketch something and it appears on the clock's screen for a minute.</p>"
       "<canvas id=dc width=160 height=128 style='width:100%;aspect-ratio:" STR(NW) "/" STR(NH) ";background:#000;border-radius:14px;touch-action:none;image-rendering:pixelated;cursor:crosshair'></canvas>"
       "<div class=pre id=dsw style='align-items:center'><button data-c='#ffffff' style='background:#fff;width:28px;height:28px;border-radius:50%;padding:0'></button>"
       "<button data-c='#00dcff' style='background:#00dcff;width:28px;height:28px;border-radius:50%;padding:0'></button>"
       "<button data-c='#ff5ca8' style='background:#ff5ca8;width:28px;height:28px;border-radius:50%;padding:0'></button>"
       "<button data-c='#ffd23c' style='background:#ffd23c;width:28px;height:28px;border-radius:50%;padding:0'></button>"
       "<button data-c='#5cff8a' style='background:#5cff8a;width:28px;height:28px;border-radius:50%;padding:0'></button>"
       "<button id=dsz>Brush M</button><button id=dclr>Clear</button></div>"
       "<button class='btn pri' id=dsend style='margin-top:12px'>Send to clock</button></section>"));
  // ── alarms
  sc(F("<section class=card><h2>Alarms</h2><p class=sub>Name them, set the time and pick the days. Pick no days and it rings once.</p><form data-save action=/set>"));
  static const char* DN[7] = {"S", "M", "T", "W", "T", "F", "S"};
  static const int ORDER[7] = {1, 2, 3, 4, 5, 6, 0};
  for (int i = 0; i < ALARM_N; i++) {
    const Alarm& a = S.al[i];
    sc(String("<div class=al><input type=hidden name=a") + i + " value=1><div class=alt><input class=nm type=text name=n" + i + " maxlength=12 placeholder='Alarm " + (i + 1) + "' value=\"" + esc(alName[i]) + "\">"
       "<label class=sw><input type=checkbox name=o" + i + " value=1" + (a.on ? " checked" : "") + "><i></i></label></div><div class=alb>");
    snprintf(b, sizeof b, "<input type=time name=t%d value='%02d:%02d'><div class=days>", i, a.h, a.m); sc(b);
    for (int k = 0; k < 7; k++) { int d = ORDER[k]; snprintf(b, sizeof b, "<label class=dp><input type=checkbox name=d%d%d data-b=%d%s><span>%s</span></label>", i, d, d, (a.days >> d & 1) ? " checked" : "", DN[d]); sc(b); }
    sc(F("</div></div><div class=pre><button data-d='1,2,3,4,5'>Weekdays</button><button data-d='0,1,2,3,4,5,6'>Every day</button><button data-d='0,6'>Weekends</button><button data-d=''>Once</button></div></div>"));
  }
  sc(F("<label class=l>Alarm sound</label><select name=tone>"));
  for (int i = 0; i < TONE_N; i++) sc(opt(i, S.tone, TONES[i].name));
  sc(String("</select><label class=l>Wake-up light</label>") + seg("sunrise", S.sunrise, {"Off", "On"}) + "<p class=hint>For 3 minutes before an alarm the screen fills with a colour scene that matches the time of day: sunrise in the morning, blue sky at midday, golden hour in the evening, moonrise at night. Tap the clock to skip it.</p>"
     "<div class=pre style='margin-top:12px'><button type=button data-a='/act?wake=7' data-m='Morning scene on the clock'>Preview morning</button><button type=button data-a='/act?wake=13' data-m='Day scene on the clock'>Day</button><button type=button data-a='/act?wake=18' data-m='Evening scene on the clock'>Evening</button><button type=button data-a='/act?wake=23' data-m='Night scene on the clock'>Night</button></div>");
  sc(F("<button class='btn pri'>Save alarms</button></form></section>"));
  // ── look & feel
  sc(F("<section class=card><h2>Look &amp; feel</h2><p class=sub>Colours, clock style and sounds.</p><form data-save action=/set><label class=l style='margin-top:0'>Theme</label><div class=themes>"));
  for (int i = 0; i < (int)THEME_N; i++)
    sc(String("<label class=ch><input type=radio name=theme value=") + i + (i == S.theme ? " checked" : "") + "><span style='--c1:" + hx565(THEMES[i].pri) + ";--c2:" + hx565(THEMES[i].acc) + "'>" + THEMES[i].name + "</span></label>");
  sc(F("</div><label class=l>Clock face</label><div class=seg>"));
  for (int i = 0; i < FACE_N; i++) sc(String("<label><input type=radio name=face value=") + i + (i == S.face ? " checked" : "") + "><span>" + FACE_TXT[i] + "</span></label>");
  sc(String("</div><label class=l>Buddy</label>") + seg("buddy", buddyOn, {"Off", "On"}) + "<p class=hint>The little worker from the Builder face lives on the status bar of every page.</p>");
  sc(String("<label class=l>Time format</label>") + seg("h24", S.h24, {"12-hour", "24-hour"}));
  sc(String("<label class=l>Light glow</label>") + seg("led", S.ledLevel, {"Off", "Low", "Mid", "High"}) + "<p class=hint>The little light breathes and blinks with what the clock is doing.</p>");
  sc(String("<label class=l>Volume</label>") + seg("vol", S.volume, {"Mute", "Low", "Mid", "High"}));
  sc(String("<label class=l>Hourly chime</label>") + seg("chime", S.chime, {"Off", "On"}));
  sc(String("<div class=row2><div><label class=l>Chime quiet from (hour)</label><input type=number name=nf min=0 max=23 value=") + S.nightFrom + "></div><div><label class=l>until (hour)</label><input type=number name=nt min=0 max=23 value=" + S.nightTo + "></div></div><p class=hint>No chime during these hours (24-hour clock, e.g. 23 to 7).</p>");
  sc(String("<label class=l>Scrolling message</label><input type=text name=note maxlength=46 value=\"") + esc(S.note) + "\" placeholder='e.g. Drink water'><p class=hint>Shown under the clock. Leave empty to hide.</p>");
  sc(F("<button class='btn pri'>Save</button></form></section>"));
  // ── location
  sc(String("<section class=card><h2>Location</h2><p class=sub>Used for weather, sunrise and the clock's time zone. Right now: <b>") + esc(S.city) + "</b>.</p><form data-save action=/set>"
     "<label class=l style='margin-top:0'>Pick your city</label><select id=city data-cur=\"" + esc(S.city) + "\"><option value=''>Choose a city...</option></select>"
     "<p class=hint>Closest big city is fine, weather only needs about 10 km accuracy. It also sets the time zone and daylight saving.</p>"
     "<details><summary>My city is not listed</summary>"
     "<label class=l>City name (shown on the clock)</label><input type=text id=cn name=city maxlength=22 value=\"" + esc(S.city) + "\">"
     "<div class=row2><div><label class=l>Latitude</label><input type=text id=la name=lat value=" + String(S.lat, 4) + "></div><div><label class=l>Longitude</label><input type=text id=lo name=lon value=" + String(S.lon, 4) + "></div></div>"
     "<p class=hint>Find them: open Google Maps, press and hold on your town, and the two numbers appear at the top (like 18.52, 73.86).</p>"
     "<label class=l>Time zone</label><input type=text id=tz name=tz maxlength=38 value=\"" + esc(S.tz) + "\">"
     "<p class=hint>Written like <b>IST-5:30</b> for India or <b>EST5EDT,M3.2.0,M11.1.0</b> for New York. Note the sign is flipped: UTC+5:30 is written -5:30.</p>"
     "<button class=gh id=tzdev>Use this device's time zone</button></details>"
     "<button class='btn pri'>Save location</button></form></section>");
  // ── internet time
  {
    char when[40] = "never";
    if (R.lastNtp) { time_t te = R.lastNtp; struct tm lt; localtime_r(&te, &lt); strftime(when, sizeof when, "%d %b %H:%M:%S", &lt); }
    sc(String("<section class=card><h2>Internet time</h2><p class=sub>The clock takes its time from a Network Time Protocol (NTP) server. Last sync: <b>") + when + "</b>"
       + (ntpLastSrc[0] ? String(" from <b>") + esc(ntpLastSrc) + "</b>" : String("")) + ".</p><form data-save action=/set>"
       "<label class=l style='margin-top:0'>Time server</label><input type=text name=ntp maxlength=47 value=\"" + esc(ntpHost) + "\">"
       "<p class=hint>Host name or IPv4 address. If it does not answer, the clock asks " NTP_FALLBACK_1 ", " NTP_FALLBACK_2 " and " NTP_FALLBACK_3 ".</p>"
       "<button class='btn pri'>Save time server</button></form>"
       "<div class=qa style='margin-top:10px'><button class=gh data-a='/act?ntp=1' data-m='Sync requested'>Sync now</button></div></section>");
  }
  // ── timer & focus
  sc(String("<section class=card><h2>Timer &amp; focus</h2><p class=sub>Start a countdown now, or change your focus routine.</p><form data-save action=/set><div class=row2><div><label class=l style='margin-top:0'>Start a timer (minutes)</label><input type=number name=timer min=1 max=99 value=10></div><div></div></div><button class='btn pri' style='margin-top:12px'>Start timer</button></form>"
     "<form data-save action=/set style='margin-top:18px'><div class=row4><div><label class=l style='margin-top:0'>Focus</label><input type=number name=pw min=1 max=120 value=") + S.pomWork + "></div><div><label class=l style='margin-top:0'>Break</label><input type=number name=ps min=1 max=60 value=" + S.pomShort +
     "></div><div><label class=l style='margin-top:0'>Long break</label><input type=number name=pl min=1 max=90 value=" + S.pomLong + "></div><div></div></div><p class=hint>Minutes. Focus sessions alternate with short breaks and a long break every few rounds.</p><button class='btn pri'>Save focus times</button></form></section>");
  // ── connectivity & pages
  sc(String("<section class=card><h2>Wi-Fi &amp; pages</h2><p class=sub>Control what the clock does when you are not using this panel.</p><form data-save action=/set><label class=l style='margin-top:0'>Background Wi-Fi</label>") + seg("wifi", S.wifiMode, {"Off", "Smart", "Awake"}) +
     "<p class=hint><b>Smart</b> connects briefly to sync time and weather. <b>Off</b> never connects (this panel still works when you open it from the clock). <b>Awake</b> stays online while the screen is on and uses more battery.</p>"
     "<details><summary>Choose which pages the clock shows</summary><div class='seg pg'>");
  for (int i = 1; i < P_COUNT; i++) { snprintf(b, sizeof b, "<label class=ch><input type=checkbox name=p%d%s><span style='--c1:#00dcff;--c2:#c878ff'>%s</span></label>", i, (S.pageMask >> i & 1) ? " checked" : "", PAGE_TITLE[i]); sc(b); }
  sc(F("<input type=hidden name=pages value=1></div></details><button class='btn pri'>Save</button></form></section>"));
  // ── log
  sc(F("<section class=card><details style='margin:0'><summary>Event log</summary><pre>"));
  taskENTER_CRITICAL(&logMux); uint8_t c = logCount, h = logHead; LogLine l[LOG_N]; memcpy(l, logBuf, sizeof l); taskEXIT_CRITICAL(&logMux);
  for (int i = 0; i < c; i++) {
    const LogLine& x = l[(h + LOG_N - 1 - i) % LOG_N]; time_t te = x.ep; struct tm lt; localtime_r(&te, &lt);
    snprintf(b, sizeof b, "%02d:%02d:%02d ", lt.tm_hour, lt.tm_min, lt.tm_sec); sc(b); sc(esc(x.msg)); sc("\n");
  }
  snprintf(b, sizeof b, "</pre></details></section><div class=foot>%s &middot; boot %lu &middot; heap %u KB<br>display %.0f fps &middot; render %.1f ms + push %.1f ms</div></div><div id=t></div><script>", ipStr, (unsigned long)R.boots, (unsigned)(ESP.getFreeHeap() / 1024), fps, frameRenderUs / 1000.f, framePushUs / 1000.f);
  sc(b); sc(WEB_JS); sc(F("</script></body></html>")); sc("");
}

// Requests that change state must carry the header the panel's own script adds. A page on another origin cannot
// send it without a CORS preflight, which MiniServer refuses, so a foreign web page cannot drive the clock.
bool webGuard() {
  if (server.header("X-Sulphon") == "1") return true;
  server.send(403, "text/plain", "forbidden");
  return false;
}
void webSet() {
  if (!webGuard()) return;
  webKeepAlive();
  for (int i = 0; i < ALARM_N; i++) {
    String k = String("a") + i; if (!server.hasArg(k)) continue;
    Alarm& a = S.al[i]; const Alarm was = a; String tv = server.arg(String("t") + i);
    if (tv.length() >= 5) { a.h = constrain(tv.substring(0, 2).toInt(), 0, 23); a.m = constrain(tv.substring(3, 5).toInt(), 0, 59); }
    a.on = server.arg(String("o") + i) == "1"; a.days = 0;
    if (server.hasArg(String("n") + i)) { String nm = server.arg(String("n") + i); nm.trim(); strncpy(alName[i], nm.c_str(), sizeof(alName[i]) - 1); alName[i][sizeof(alName[i]) - 1] = 0; }
    for (int d = 0; d < 7; d++) if (server.hasArg(String("d") + i + d)) a.days |= 1 << d;
    if (was.on != a.on || was.h != a.h || was.m != a.m || was.days != a.days) alarmRearm(i);   // an unchanged alarm keeps its "already rang" mark
  }
  if (server.hasArg("ntp")) {
    String h = server.arg("ntp"); h.trim();
    if (!h.length()) h = DEFAULT_NTP;
    if (!ntpHostValid(h.c_str())) { server.send(400, "text/plain", "bad time server name"); return; }
    if (strcmp(ntpHost, h.c_str())) { strlcpy(ntpHost, h.c_str(), sizeof ntpHost); netNtpForced = true; netNeedNtp = true; slog("Time server %s", ntpHost); }
  }
  if (server.hasArg("tone"))    S.tone = constrain(server.arg("tone").toInt(), 0, TONE_N - 1);
  if (server.hasArg("sunrise")) S.sunrise = server.arg("sunrise") == "1";
  if (server.hasArg("theme"))   S.theme = constrain(server.arg("theme").toInt(), 0, (int)THEME_N - 1);
  if (server.hasArg("face"))    S.face = constrain(server.arg("face").toInt(), 0, FACE_N - 1);
  if (server.hasArg("h24"))     S.h24 = server.arg("h24") == "1";
  if (server.hasArg("buddy"))   { buddyOn = server.arg("buddy") == "1"; prefs.putUChar("buddy", buddyOn ? 1 : 0); }
  if (server.hasArg("led"))     { S.ledLevel = constrain(server.arg("led").toInt(), 0, 3); S.leds = S.ledLevel > 0; }
  if (server.hasArg("vol"))     S.volume = constrain(server.arg("vol").toInt(), 0, 3);
  if (server.hasArg("chime"))   S.chime = server.arg("chime") == "1";
  if (server.hasArg("night"))   S.nightAuto = server.arg("night") == "1";
  if (server.hasArg("nf"))      S.nightFrom = constrain(server.arg("nf").toInt(), 0, 23);
  if (server.hasArg("nt"))      S.nightTo = constrain(server.arg("nt").toInt(), 0, 23);
  if (server.hasArg("wifi"))    S.wifiMode = constrain(server.arg("wifi").toInt(), 0, 2);
  if (server.hasArg("note"))    { strncpy(S.note, server.arg("note").c_str(), sizeof(S.note) - 1); S.note[sizeof(S.note) - 1] = 0; }
  if (server.hasArg("pages"))   { uint16_t m = 1; for (int i = 1; i < P_COUNT; i++) if (server.hasArg(String("p") + i)) m |= 1 << i; S.pageMask = m; }
  if (server.hasArg("city"))    { strncpy(S.city, server.arg("city").c_str(), sizeof(S.city) - 1); S.city[sizeof(S.city) - 1] = 0; }
  if (server.hasArg("tz") && server.arg("tz").length()) { strncpy(S.tz, server.arg("tz").c_str(), sizeof(S.tz) - 1); S.tz[sizeof(S.tz) - 1] = 0; applyTZ(); }
  if (server.hasArg("lat") && server.hasArg("lon")) {
    float la = server.arg("lat").toFloat(), lo = server.arg("lon").toFloat();
    if (isfinite(la) && isfinite(lo)) { S.lat = constrain(la, -90.f, 90.f); S.lon = constrain(lo, -180.f, 180.f); netNeedWx = true; }
  }
  if (server.hasArg("timer"))   { R.tmrSet = constrain(server.arg("timer").toInt(), 1, 99) * 60; R.tmrRemain = R.tmrSet; R.tmrEnd = nowS() + R.tmrSet; R.tmrState = TS_RUN; }
  if (server.hasArg("pw"))      { S.pomWork = constrain(server.arg("pw").toInt(), 1, 120); if (server.hasArg("ps")) S.pomShort = constrain(server.arg("ps").toInt(), 1, 60); if (server.hasArg("pl")) S.pomLong = constrain(server.arg("pl").toInt(), 1, 90); if (R.pomState == PS_IDLE) R.pomRemain = pomLen(R.pomPhase); }
  nightEvaluate(); applyTheme(); markSettings(); wakeRequest = true;
  if (server.hasArg("ajax")) { server.send(200, "text/plain", "ok"); return; }
  server.sendHeader("Location", "/"); server.send(303);
}
volatile bool findRequest = false, testRingRequest = false;
void webSetup() {
  server.on("/", webRoot);
  server.on("/set", webSet);
  server.on("/settime", []() {
    if (!webGuard()) return;
    long long ep = atoll(server.arg("ep").c_str());
    if (ep <= TIME_MIN_S || ep >= TIME_MAX_S) { server.send(400, "text/plain", "bad time"); return; }
    int32_t d = (int32_t)(ep - (long long)nowS());
    shiftAdd(d);
    struct timeval tv = {(time_t)ep, 0}; settimeofday(&tv, nullptr);
    R.timeSynced = true; R.syncPrecise = false; R.lastNtp = (uint32_t)ep; R.sleepUsSinceSync = 0;
    strlcpy(ntpLastSrc, "phone", sizeof ntpLastSrc);
    slog("Time from phone (%+lds)", (long)d);
    server.send(200, "text/plain", "ok");
  });
  server.on("/find", []() { if (!webGuard()) return; findRequest = true; server.send(200, "text/plain", "ok"); });
  server.on("/screen.bmp", []() {                      // live mirror of the clock's screen (16-bit BMP, top-down)
    webKeepAlive();
    if (!spr.getPointer()) { server.send(503, "text/plain", "no frame"); return; }
    uint8_t HDR[66]; memset(HDR, 0, sizeof HDR);       // BITMAPINFOHEADER + three RGB565 bit masks
    auto le32 = [&](int o, uint32_t v) { HDR[o] = v; HDR[o + 1] = v >> 8; HDR[o + 2] = v >> 16; HDR[o + 3] = v >> 24; };
    const uint32_t pix = (uint32_t)FBW * FBH * 2;
    HDR[0] = 'B'; HDR[1] = 'M'; le32(2, 66 + pix); le32(10, 66); le32(14, 40); le32(18, FBW); le32(22, (uint32_t)(-(int32_t)FBH));
    HDR[26] = 1; HDR[28] = 16; le32(30, 3); le32(34, pix); le32(38, 2835); le32(42, 2835); le32(54, 0xF800); le32(58, 0x07E0); le32(62, 0x001F);
    server.setContentLength(CONTENT_LENGTH_UNKNOWN); server.send(200, "image/bmp", "");
    server.sendBytes(HDR, sizeof HDR);
    static uint8_t row[FBW * 2 * 8];
    for (int y = 0; y < FBH; y += 8) {                   // 8 rows per packet; the sprite stores pixels byte-swapped, BMP wants little-endian
      mirrorReady = false; mirrorRow = y; mirrorWant = true;   // the render loop copies these rows from its next finished frame
      for (int i = 0; i < 40 && !mirrorReady; i++) vTaskDelay(pdMS_TO_TICKS(5));
      mirrorWant = false;
      const uint16_t* src = mirrorReady ? mirrorStrip : (uint16_t*)spr.getPointer() + y * FBW;   // no frames (screen asleep): read directly
      for (int i = 0; i < FBW * 8; i++) { uint16_t v = src[i]; row[i * 2] = v >> 8; row[i * 2 + 1] = v & 0xFF; }
      server.sendBytes(row, sizeof row);
    }
  });
  server.on("/doodle", []() {                          // p=0..3 (32 rows each), d=hex of 640 bytes, c=RGB565 colour
    if (!webGuard()) return;
    webKeepAlive();
    int p = server.arg("p").toInt(); String d = server.arg("d");
    if (p < 0 || p > 3 || d.length() != 1280) { server.send(400, "text/plain", "bad"); return; }
    uint8_t* o = doodleBits + p * 640;
    for (int i = 0; i < 640; i++) o[i] = (uint8_t)strtol(d.substring(i * 2, i * 2 + 2).c_str(), nullptr, 16);
    if (p == 3) {
      doodleCol = (uint16_t)strtol(server.arg("c").c_str(), nullptr, 16); if (!doodleCol) doodleCol = 0xFFFF;
      doodleAt = millis(); doodleShow = true; wakeRequest = true; slog("Doodle received");
    }
    server.send(200, "text/plain", "ok");
  });
  server.on("/act", []() {
    if (!webGuard()) return;
    if (server.hasArg("wx")) { netWxForced = true; netNeedWx = true; }
    if (server.hasArg("ntp")) { netNtpForced = true; netNeedNtp = true; }
    if (server.hasArg("test")) testRingRequest = true;
    if (server.hasArg("close")) otaWindowUntil = 0;
    if (server.hasArg("tap")) { webTapReq = (int8_t)constrain(server.arg("tap").toInt(), 1, 3); wakeRequest = true; }   // remote touch pad
    if (server.hasArg("hold")) { webTapReq = server.arg("hold").toInt() < 0 ? -2 : -1; wakeRequest = true; }
    if (server.hasArg("wake")) { wakePrevHour = constrain(server.arg("wake").toInt(), 0, 23); wakePrevStart = millis() | 1; wakeRequest = true; }
    server.send(200, "text/plain", "ok");
  });
  server.on("/api", []() {
    JSON_DOC(d, 768); char b[24];
    d["fw"] = FW_VERSION; d["battery"] = battPct(); d["volts"] = R.vLive; battEstimate(b, sizeof b); d["estimate"] = b;
    d["avg_mA"] = battAvgMa(); d["boots"] = R.boots; d["wakes"] = R.wakes; d["ppm"] = R.ppm;
    d["night"] = nightNow; d["page"] = PAGE_TITLE[page];
    Wx w = wxCopy(); d["temp"] = w.t; d["aqi"] = w.aqi;
    uint32_t a = alarmNext(nowS()); d["next_alarm"] = a;
    String out; serializeJson(d, out); server.send(200, "application/json", out);
  });
  ArduinoOTA.onStart([]() { otaActive = true; otaPct = 0; wakeRequest = true; });
  ArduinoOTA.onProgress([](unsigned int p, unsigned int t) { otaPct = t ? (uint8_t)(p * 100ULL / t) : 0; });
  ArduinoOTA.onEnd([]() { otaPct = 100; });
  ArduinoOTA.onError([](ota_error_t) { otaActive = false; netToastMsg = "OTA failed"; });
}

