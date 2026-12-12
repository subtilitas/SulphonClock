#pragma once
/* ═══════════════════════════════════════════════════════════════════════════
   s_radar.h — Wi-Fi scope: the radio's view of the room, live.
   Top: channel state information (CSI), the strength of 52 sub-carriers of
   one device's frames, drawn as a waterfall. Bottom: the router's signal.
   Motion sensing experiment: both a signal-wobble score and a CSI-change score
   are computed (console "radar log"). Tested 2026-11-17 with a person walking:
   at this clock's spot (-84 dBm, CSI from a third device at ~2.5/s) neither
   score changed, so the page does not claim to detect motion. Worth retrying
   closer to the router or on new hardware. The C3 on core 2.0.12 only makes
   CSI for legacy (non-11n) frames, so the router's ping replies give none.
   Only runs while switched on with a tap (the radio costs ~75 mA).
   ═══════════════════════════════════════════════════════════════════════════ */
#include "ping/ping_sock.h"

#define RD_HIST 150
#define RD_WIN  20
int8_t   rdR[RD_HIST];                          // signal strength history (dBm), newest at rdHead-1
float    rdScore[RD_HIST];
volatile uint32_t rdHead = 0;
float    rdMotion = 0, rdBase = 0, rdMean = -70;
uint8_t  rdBssid[6];
bool     rdActive = false; esp_ping_handle_t rdPing = nullptr;
uint32_t rdRateT = 0, rdRateN = 0, csRateN = 0; float rdRate = 0, csRate = 0;
uint32_t rdMoveAt = 0, rdStartAt = 0;
volatile uint32_t rdPingOk = 0, rdPingTo = 0, rdProm = 0;

#define RD_MAX_MS (10UL * 60 * 1000)                   // the radio costs ~75 mA: stop after 10 minutes, a tap restarts
uint32_t rdEnterAt = 0; uint8_t rdLastPage = 255; bool rdArmed = false;   // starts only on a tap, not when the page opens
bool radarWant() { return rdArmed && page == P_RADAR && pw == PW_ON && millis() - rdEnterAt < RD_MAX_MS; }
void radarTap(uint8_t n) {
  if (rdArmed && millis() - rdEnterAt < RD_MAX_MS) { rdArmed = false; toast("Scope off"); return; }
  rdArmed = true; rdEnterAt = millis(); rdBase = 0; rdStartAt = millis(); toast("Listening to the radio");
}
static inline float rdThresh() { return rdBase * 1.5f + .7f; }
bool radarMotion() { return rdActive && rdHead > RD_WIN * 3 && rdMotion > rdThresh(); }

static void rdPromCb(void* buf, wifi_promiscuous_pkt_type_t) {
  const wifi_promiscuous_pkt_t* p = (const wifi_promiscuous_pkt_t*)buf;
  rdProm++;
  if (memcmp(p->payload + 10, rdBssid, 6)) return;            // keep only frames the router transmitted (addr2)
  uint32_t h = rdHead;
  rdR[h % RD_HIST] = p->rx_ctrl.rssi;
  float s = 0, s2 = 0; int n = 0;                              // spread of the last RD_WIN samples
  for (int i = 0; i < RD_WIN && i <= (int)h; i++) { float v = rdR[(h - i) % RD_HIST]; s += v; s2 += v * v; n++; }
  float m = s / n, sd = sqrtf(max(0.f, s2 / n - m * m));
  rdMean += (m - rdMean) * .05f;
  rdMotion += (sd - rdMotion) * .3f;
  if (h > RD_WIN * 2) {                                        // baseline learns fast while quiet, barely during motion
    if (rdBase <= 0) rdBase = rdMotion;
    else rdBase += (rdMotion - rdBase) * (rdMotion < rdBase * 1.4f + .3f ? .01f : .0005f);
  }
  rdScore[h % RD_HIST] = rdMotion;
  rdHead = h + 1;
}

// CSI: per sub-carrier strength of the router's legacy frames (~3-4 per second here). Far more sensitive to a moving
// body than plain signal strength: each sample is compared with the previous one after normalising out gain changes.
#define CS_SC 52
uint8_t  csWf[RD_HIST][CS_SC]; float csScore[RD_HIST], csPrev[CS_SC];
volatile uint32_t csHead = 0; float csMotion = 0, csBase = 0; bool csPrevOk = false;
// CSI comes from whichever device sends legacy frames (here not the router itself): lock onto the busiest sender.
uint8_t csMac[4][6]; uint16_t csMacN[4]; uint8_t csMacK = 0; int8_t csLock = -1; uint16_t csSeen = 0; uint8_t csSrc[6];
static void rdCsiCb(void*, wifi_csi_info_t* info) {
  if (!info || !info->buf || info->len < 128) return;
  if (csLock < 0) {
    int m = -1; for (int i = 0; i < csMacK; i++) if (!memcmp(csMac[i], info->mac, 6)) m = i;
    if (m < 0 && csMacK < 4) { m = csMacK++; memcpy(csMac[m], info->mac, 6); csMacN[m] = 0; }
    if (m >= 0) csMacN[m]++;
    if (++csSeen >= 12) { int b = 0; for (int i = 1; i < csMacK; i++) if (csMacN[i] > csMacN[b]) b = i; memcpy(csSrc, csMac[b], 6); csLock = b; }
    return;
  }
  if (memcmp(info->mac, csSrc, 6)) return;
  const int8_t* d = info->buf; float a[CS_SC], sum = 0;
  for (int k = 0; k < 64; k++) {                              // LLTF: sub-carriers 0..31 then -32..-1, pairs of (imag, real)
    int idx = k < 32 ? k : k - 64; if (idx == 0 || idx < -26 || idx > 26) continue;
    float im = d[2 * k], re = d[2 * k + 1], v = sqrtf(im * im + re * re);
    a[idx < 0 ? idx + 26 : idx + 25] = v; sum += v;
  }
  float mean = sum / CS_SC; if (mean < 1) return;
  uint32_t h = csHead; float diff = 0;
  for (int k = 0; k < CS_SC; k++) { float n = a[k] / mean; if (csPrevOk) diff += fabsf(n - csPrev[k]); csPrev[k] = n; csWf[h % RD_HIST][k] = (uint8_t)min(255.f, n * 110.f); }
  diff = csPrevOk ? diff / CS_SC * 100.f : 0; csPrevOk = true;   // % change in the shape between two samples
  csMotion += (diff - csMotion) * .5f;
  if (h > 6) { if (csBase <= 0) csBase = csMotion; else csBase += (csMotion - csBase) * (csMotion < csBase * 1.4f + .5f ? .05f : .003f); }
  csScore[h % RD_HIST] = csMotion; csHead = h + 1;
}
void rdStart() {
  { const uint8_t* bs = WiFi.BSSID(); if (bs) memcpy(rdBssid, bs, 6); else memset(rdBssid, 0, 6); }   // null while not associated
  rdRateN = 0; csRateN = 0; rdRateT = 0; rdRate = 0; csRate = 0;
  csHead = 0; csBase = 0; csMotion = 0; csPrevOk = false; csLock = -1; csMacK = 0; csSeen = 0;
  { wifi_csi_config_t c; memset(&c, 0, sizeof c); c.lltf_en = true; c.htltf_en = true; c.stbc_htltf2_en = true; c.ltf_merge_en = true; c.channel_filter_en = true;
    esp_wifi_set_csi_config(&c); esp_wifi_set_csi_rx_cb(rdCsiCb, nullptr); esp_wifi_set_csi(true); }
  rdHead = 0; rdBase = 0; rdMotion = 0; rdStartAt = millis();
  esp_wifi_set_ps(WIFI_PS_NONE);
  wifi_promiscuous_filter_t pf = {.filter_mask = WIFI_PROMIS_FILTER_MASK_MGMT | WIFI_PROMIS_FILTER_MASK_DATA};
  esp_wifi_set_promiscuous_filter(&pf); esp_wifi_set_promiscuous_rx_cb(rdPromCb); esp_wifi_set_promiscuous(true);
  esp_ping_config_t pc = ESP_PING_DEFAULT_CONFIG();            // ping the router ~30x a second: every reply is one more sample
  IPAddress gw = WiFi.gatewayIP();
  pc.target_addr.type = IPADDR_TYPE_V4; pc.target_addr.u_addr.ip4.addr = (uint32_t)gw;
  pc.count = ESP_PING_COUNT_INFINITE; pc.interval_ms = 30; pc.timeout_ms = 500; pc.data_size = 8; pc.task_stack_size = 3072;
  esp_ping_callbacks_t cb; memset(&cb, 0, sizeof cb);
  cb.on_ping_success = [](esp_ping_handle_t, void*) { rdPingOk++; };
  cb.on_ping_timeout = [](esp_ping_handle_t, void*) { rdPingTo++; };
  if (esp_ping_new_session(&pc, &cb, &rdPing) == ESP_OK) esp_ping_start(rdPing); else rdPing = nullptr;
  rdActive = true;
  slog("radar on, gw %s", gw.toString().c_str());
}
void rdStop() {
  esp_wifi_set_csi(false); esp_wifi_set_promiscuous(false);
  if (rdPing) { esp_ping_stop(rdPing); esp_ping_delete_session(rdPing); rdPing = nullptr; }
  esp_wifi_set_ps(WIFI_PS_MIN_MODEM);
  rdActive = false;
}
// Experiment (console "csitest <mode>"): count CSI callbacks for 8 s with different radio settings
volatile uint32_t csiN = 0, csiLen = 0; volatile int8_t csiSig = -1;
static void csiCountCb(void*, wifi_csi_info_t* info) { csiN++; if (info) { csiLen = info->len; csiSig = info->rx_ctrl.sig_mode; } }
void csiTest(int mode) {
  if (WiFi.status() != WL_CONNECTED) { Serial.println("csitest: not connected (use 'radar on' first)"); return; }
  if (mode & 1) esp_wifi_set_bandwidth(WIFI_IF_STA, WIFI_BW_HT20);
  if (mode & 2) esp_wifi_set_protocol(WIFI_IF_STA, WIFI_PROTOCOL_11B | WIFI_PROTOCOL_11G);      // no 11n: legacy OFDM frames
  wifi_csi_config_t c; memset(&c, 0, sizeof c); c.lltf_en = true; c.htltf_en = true; c.stbc_htltf2_en = true; c.ltf_merge_en = true; c.channel_filter_en = true;
  esp_wifi_set_csi_config(&c); esp_wifi_set_csi_rx_cb(csiCountCb, nullptr); esp_wifi_set_csi(true);
  csiN = 0; uint32_t f0 = rdProm, t0 = millis();
  while (millis() - t0 < 8000) { vTaskDelay(pdMS_TO_TICKS(50)); }
  esp_wifi_set_csi(false);
  wifi_bandwidth_t bw; esp_wifi_get_bandwidth(WIFI_IF_STA, &bw); uint8_t pr = 0; esp_wifi_get_protocol(WIFI_IF_STA, &pr);
  Serial.printf("csitest mode %d: csi %lu in 8 s (%.1f/s), frames %lu, last len %lu sig %d, bw %d proto 0x%x\n", mode, (unsigned long)csiN, csiN / 8.f,
    (unsigned long)(rdProm - f0), (unsigned long)csiLen, (int)csiSig, (int)bw, pr);
}
void radarPrint() {
  Serial.printf("radar active %d samples %lu rate %.0f/s mean %.1fdBm motion %.2f base %.2f thresh %.2f %s | ping ok %lu timeout %lu | frames %lu\n",
    rdActive, (unsigned long)rdHead, rdRate, rdMean, rdMotion, rdBase, rdThresh(), radarMotion() ? "MOTION" : "still",
    (unsigned long)rdPingOk, (unsigned long)rdPingTo, (unsigned long)rdProm);
  Serial.printf("csi samples %lu motion %.2f base %.2f lock %d\n", (unsigned long)csHead, csMotion, csBase, csLock);
  for (int i = 0; i < csMacK; i++) Serial.printf("  csi src %02x:%02x:%02x:%02x:%02x:%02x  %u\n", csMac[i][0], csMac[i][1], csMac[i][2], csMac[i][3], csMac[i][4], csMac[i][5], csMacN[i]);
}
uint32_t rdLogUntil = 0, rdLogAt = 0;                 // console "radar log <s>": stream samples for tuning
void radarService() {
  if (rdLogUntil && millis() < rdLogUntil && millis() - rdLogAt >= 100) {
    rdLogAt = millis();
    Serial.printf("R %lu %d %.2f %.2f %.2f %d %.2f %.2f %lu\n", (unsigned long)millis(), rdHead ? rdR[(rdHead - 1) % RD_HIST] : 0, rdMotion, rdBase, rdThresh(), radarMotion(),
      csMotion, csBase, (unsigned long)csHead);
  }
  if (page != rdLastPage) { if (rdLastPage == P_RADAR) rdArmed = false; rdLastPage = page; }   // leaving the page switches it off
  bool ok = radarWant() && WiFi.status() == WL_CONNECTED;
  if (ok && !rdActive) rdStart();
  else if (!ok && rdActive) rdStop();
  uint32_t n = millis();
  if (n - rdRateT >= 1000) {
    float dt = max((uint32_t)1, n - rdRateT) / 1000.f;
    rdRate = (rdHead - rdRateN) / dt; rdRateN = rdHead;
    csRate += ((csHead - csRateN) / dt - csRate) * .3f; csRateN = csHead; rdRateT = n;
  }
  if (radarMotion()) rdMoveAt = n;
}

static uint16_t csColF(uint8_t v);
static uint16_t csLut[256]; static bool csLutOk = false;  // colour table: no float maths per pixel (no FPU)
static inline uint16_t csCol(uint8_t v) { if (!csLutOk) { for (int i = 0; i < 256; i++) csLut[i] = csColF(i); csLutOk = true; } return csLut[v]; }
static uint16_t csColF(uint8_t v) {                      // deep blue -> teal -> warm white
  float f = v / 255.f;
  if (f < .5f) { float q = f * 2; return C565((uint8_t)(10 + 10 * q), (uint8_t)(24 + 150 * q), (uint8_t)(70 + 140 * q)); }
  float q = (f - .5f) * 2; return C565((uint8_t)(20 + 235 * q), (uint8_t)(174 + 70 * q), (uint8_t)(210 - 50 * q));
}
void pageRadar() {
  if (!wifiSsid[0]) { txt("Set up Wi-Fi first", 80, 50, 2, T->sub, MC_DATUM); return; }
  if (!rdArmed || millis() - rdEnterAt >= RD_MAX_MS) {     // idle screen: a sleeping sweep
    bool paused = rdArmed;
    uint32_t ms = millis(); float a = wave(ms, 500.f);
    const int cx = 80, cy = 46, r = 34; uint16_t bg = bgv(cy), ring = mixc(T->pri, bg, 60);
    for (int k = 1; k <= 3; k++) spr.drawCircle(cx, cy, r * k / 3, ring);
    spr.drawFastHLine(cx - r, cy, 2 * r, ring); spr.drawFastVLine(cx, cy - r, 2 * r, ring);
    for (int k = 0; k < 14; k++) {
      float aa = a - k * .06f;
      wLine(cx, cy, cx + cosf(aa) * r, cy + sinf(aa) * r, 1.5f, mixc(T->acc, bg, (uint8_t)(200 - k * 14)), bg);
    }
    spr.fillSmoothCircle(cx, cy, 3, T->acc, bg);
    txt(paused ? "paused after 10 min" : "Wi-Fi scope", 80, 92, 2, T->txt, MC_DATUM);
    txt(paused ? "tap to listen again" : "tap to see the radio", 80, 106, 1, T->sub, MC_DATUM);
    return;
  }
  if (!rdActive || rdHead < 4) {
    txt("Wi-Fi scope", 80, 34, 4, T->txt, MC_DATUM);
    txt(WiFi.status() == WL_CONNECTED ? "listening..." : "connecting to Wi-Fi...", 80, 62, 2, T->sub, MC_DATUM);
    return;
  }
  const int X0 = 5;
  // CSI waterfall: time left -> right, the 52 sub-carriers top -> bottom
  const int WY = 3;
  card(X0 - 2, WY - 2, RD_HIST + 4, CS_SC + 4, 4, mixc(COL_BLACK, T->card, 120));
  uint32_t ch = csHead, c0 = ch > RD_HIST ? ch - RD_HIST : 0;
  for (uint32_t i = c0; i < ch; i++) {
    int x = X0 + (int)(i - c0) + (RD_HIST - (int)(ch - c0));
    const uint8_t* col = csWf[i % RD_HIST];
    for (int k = 0; k < CS_SC; k++) spr.drawPixel(x, WY + k, csCol((uint8_t)constrain((col[k] - 60) * 3, 0, 255)));   // contrast stretch
  }
  if (ch < 3) txt("waiting for CSI frames...", 80, WY + CS_SC / 2, 1, T->sub, MC_DATUM);
  // router signal, smoothed, around its own average (1 dB = 3 px)
  const int SY = 60, SH = 30, MID = SY + SH / 2;
  card(X0 - 2, SY - 2, RD_HIST + 4, SH + 4, 4, T->card);
  uint32_t head = rdHead, n0 = head > RD_HIST ? head - RD_HIST : 0;
  int px = -1, py = 0; float sm = rdMean;
  for (uint32_t i = n0; i < head; i++) {
    int x = X0 + (int)(i - n0) + (RD_HIST - (int)(head - n0));
    float raw = rdR[i % RD_HIST]; sm += (raw - sm) * .3f;
    int y = constrain(MID - (int)((sm - rdMean) * 3), SY, SY + SH - 1);
    spr.drawPixel(x, constrain(MID - (int)((raw - rdMean) * 3), SY, SY + SH - 1), mixc(T->pri, T->card, 60));
    if (px >= 0) spr.drawLine(px, py, x, y, T->pri);
    px = x; py = y;
  }
  if (px >= 0) spr.fillSmoothCircle(px, py, 2.f, COL_WHITE);
  // signal quality and rates
  int q = constrain((int)((rdMean + 95) * 100 / 45), 0, 100);          // -95 dBm = 0 %, -50 dBm = 100 %
  const char* qs = q > 70 ? "strong" : q > 40 ? "good" : q > 20 ? "weak" : "very weak";
  for (int i = 0; i < 5; i++) { int h = 3 + i * 2; uint16_t c = q > i * 20 ? T->acc : T->dim; spr.fillRect(4 + i * 4, 107 - h, 3, h, c); }
  char b[40]; snprintf(b, sizeof b, "%.0f dBm %s", rdMean, qs); txt(b, 26, 101, 1, T->txt, ML_DATUM);
  snprintf(b, sizeof b, "csi %.1f/s", csRate); txt(b, 156, 101, 1, T->sub, MR_DATUM);
}
