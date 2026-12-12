#pragma once
/* ═══════════════════════════════════════════════════════════════════════════
   s_gfx.h — render engine primitives: full-frame sprite, viewport-relative
   drawing, anti-aliased shapes, icons, animated weather, moon, particles
   ═══════════════════════════════════════════════════════════════════════════ */
bool spriteOk = false;                 // tft and spr live in s_canvas.h

uint8_t page = P_CLOCK, prevPage = P_CLOCK;
bool autoRepArm = false;             // arm the loop's one-shot display repair on cold boots
int8_t  transDir = 0; uint32_t transT0 = 0;
#define TRANS_MS 260
int     curDX = 0;
float   frameRenderUs = 0, framePushUs = 0;      // smoothed per-frame cost (status command)
float   fdt = 0.03f; uint32_t lastFrameMs = 0, frameCount = 0; float fps = 0;

bool otaWindowOpen();                  // defined in s_net.h
volatile int8_t webTapReq = 0;         // web panel touch pad: 1-3 taps, -1 next page, -2 previous page (handled in loop)
enum NetState : uint8_t { NET_OFF, NET_CONNECTING, NET_ONLINE, NET_FAIL, NET_PORTAL };
volatile uint8_t netState = NET_OFF;
char ipStr[16] = "";

static inline uint16_t mixc(uint16_t fg, uint16_t bg, uint8_t a) { return spr.alphaBlend(a, fg, bg); }
// Animation phase for sinf/cosf from a millisecond clock: ms / div, wrapped to one period with integer maths.
// Why: the C3 has no FPU, and the software sinf takes a ~20x slower path once its argument passes ~200, which
// sinf(millis() / 400.f) does about 80 s after boot; frames then crept from 4-12 ms to 25 ms. Wrapping also
// avoids the float losing precision after days of uptime (millis() as a float steps in 64 ms after 10 days).
static inline float wave(uint32_t ms, float div) { uint32_t p = (uint32_t)(div * 6.2831853f + .5f); return (float)(ms % p) / div; }
static inline uint16_t bgAt(int yAbs) { return mixc(T->bgBot, T->bgTop, (uint8_t)constrain(yAbs * 255 / (H - 1), 0, 255)); }
static inline uint16_t bgv(int y) { return bgAt(y + SB); }

struct VPRect { int x, y, w, h; } vpCur = {0, 0, W, H};
template <class F> static void absDraw(F f);
// Text goes through absDraw too: TFT_eSPI's smooth (RLE) fonts 2/4/6/7 clip against the viewport height without the
// datum offset, so big text in the bottom SB (16) px of a page lost its lower half (timer end time, last alarm card).
int16_t txt(const char* s, int x, int y, uint8_t font, uint16_t col, uint8_t datum = TL_DATUM) {
  spr.setTextFont(font); spr.setTextDatum(datum); spr.setTextColor(col);
  int16_t w = 0; absDraw([&](int ox, int oy) { w = spr.drawString(s, x + ox, y + oy); });
  return w;
}
void txtGlow(const char* s, int x, int y, uint8_t font, uint16_t col, uint16_t bg, uint8_t datum = MC_DATUM) {
  txt(s, x + 1, y + 1, font, mixc(col, bg, 50), datum);
  txt(s, x - 1, y, font, mixc(col, bg, 28), datum);
  txt(s, x, y, font, col, datum);
}
// text clipped to a max width with "..." if needed
void txtFit(const char* s, int x, int y, uint8_t font, uint16_t col, int maxW, uint8_t datum = TL_DATUM) {
  if (spr.textWidth(s, font) <= maxW) { txt(s, x, y, font, col, datum); return; }
  char b[48]; strncpy(b, s, sizeof b - 1); b[sizeof b - 1] = 0;
  int n = strlen(b);
  while (n > 1) { b[--n] = 0; b[n - 1] = '.'; if (n > 2) b[n - 2] = '.'; if (spr.textWidth(b, font) <= maxW) break; }
  txt(b, x, y, font, col, datum);
}
// Current viewport (absolute sprite coords). TFT_eSPI's wedge-line family (drawWideLine / drawWedgeLine / drawSpot, and the
// anti-aliased ends of drawSmoothArc) IGNORES the viewport datum: they drew SB (=16) px too high and got clipped, which broke the
// analog hands/ticks and the ring end caps. So those calls go through the wrappers below, which switch the datum off for the call,
// add the offset themselves, and switch it back on. Always set the viewport with vpSet(), never spr.setViewport() directly.
void vpSet(int x, int y, int w, int h) { vpCur = {x, y, w, h}; spr.setViewport(x, y, w, h, true); }
void vpReset() { vpCur = {0, 0, W, H}; spr.resetViewport(); }
template <class F> static void absDraw(F f) {
  spr.setViewport(vpCur.x, vpCur.y, vpCur.w, vpCur.h, false);   // datum off, clip rect unchanged
  f(vpCur.x, vpCur.y);
  spr.setViewport(vpCur.x, vpCur.y, vpCur.w, vpCur.h, true);
}
void wLine(float ax, float ay, float bx, float by, float wd, uint32_t fg, uint32_t bg) {
  absDraw([&](int ox, int oy) { spr.drawWideLine(ax + ox, ay + oy, bx + ox, by + oy, wd, fg, bg); });
}
void wSpot(float cx, float cy, float r, uint32_t fg, uint32_t bg) {
  absDraw([&](int ox, int oy) { spr.drawSpot(cx + ox, cy + oy, r, fg, bg); });
}
void wArc(int cx, int cy, int r, int ir, uint32_t sa, uint32_t ea, uint32_t fg, uint32_t bg, bool round) {
  absDraw([&](int ox, int oy) { spr.drawSmoothArc(cx + ox, cy + oy, r, ir, sa, ea, fg, bg, round); });
}
void clipBegin(int x, int y, int w, int h) { vpSet(curDX + x, SB + y, w, h); }
void clipEnd() { vpSet(curDX, SB, W, CH); }
void card(int x, int y, int w, int h, int r, uint16_t c) { spr.fillSmoothRoundRect(x, y, w, h, r, c); }
void pill(int x, int y, int w, int h, uint16_t bg, const char* s, uint16_t fg) {
  spr.fillSmoothRoundRect(x, y, w, h, h / 2, bg); txt(s, x + w / 2, y + h / 2 + 1, 1, fg, MC_DATUM);
}

void arcFrac(int cx, int cy, int r, int ir, float f, uint16_t fg, uint16_t bg) {
  f = constrain(f, 0.f, 1.f); if (f < 0.004f) return;
  uint32_t deg = (uint32_t)(f * 360.f + .5f);
  if (deg >= 360) { wArc(cx, cy, r, ir, 0, 360, fg, bg, false); return; }
  uint32_t e = 180 + deg;                                   // TFT_eSPI arcs: 0° = 6 o'clock
  if (e <= 360) wArc(cx, cy, r, ir, 180, e, fg, bg, false);
  else { wArc(cx, cy, r, ir, 180, 360, fg, bg, false); if (e > 361) wArc(cx, cy, r, ir, 0, e - 360, fg, bg, false); }
  float rm = (r + ir) / 2.f, hw = (r - ir) / 2.f, a = f * 6.28318f;
  wSpot(cx, cy - rm, hw, fg, bg);
  wSpot(cx + rm * sinf(a), cy - rm * cosf(a), hw, fg, bg);
}
void drawDeg(int x, int y, int r, uint16_t c) { spr.drawCircle(x, y, r, c); if (r > 2) spr.drawCircle(x, y, r - 1, c); }
int degText(const char* s, int x, int y, uint8_t font, uint16_t col, uint8_t datum) {   // "23°"
  int w = txt(s, x, y, font, col, datum);
  int fh = font == 1 ? 8 : font == 2 ? 16 : font == 4 ? 26 : 48;
  int left = (datum == TC_DATUM || datum == MC_DATUM) ? x - w / 2 : (datum == TR_DATUM || datum == MR_DATUM) ? x - w : x;
  int top = (datum == MC_DATUM || datum == ML_DATUM || datum == MR_DATUM) ? y - fh / 2 : y;
  int r = font >= 4 ? 3 : font == 2 ? 2 : 1;                 // font 1: a small ring, not a letter-sized "o"
  drawDeg(left + w + r + 1, top + r + 2, r, col);
  return w + 2 * r + 2;
}

void drawLogo(int x, int y, uint8_t alpha) {
  for (int j = 0; j < LOGO_HEIGHT; j++) for (int i = 0; i < LOGO_WIDTH; i++) {
    uint16_t c = pgm_read_word(&logo_data[j * LOGO_WIDTH + i]);
    if (!c) continue;
    if (alpha < 255) c = mixc(c, spr.readPixel(x + i, y + j), alpha);
    spr.drawPixel(x + i, y + j, c);
  }
}


// ═══ Dirty-span frame push ═════════════════════════════════════════════════
// The full sprite is 40 KB = ~16 ms on a 20 MHz bus. Most frames only change a few pixels (second hand, particles,
// a slider), so compare against the previous frame and send just the changed run of every row.
uint16_t* prevFrame = nullptr; bool prevValid = false; uint32_t lastFullPush = 0;
// Live mirror (web panel): the web task asks, and the render loop copies the frame it just finished, so the image never tears
// It goes in 8-row strips (a 40 KB copy does not fit next to Wi-Fi): each strip comes from a finished frame.
uint16_t mirrorStrip[FBW * 8]; volatile int mirrorRow = 0; volatile bool mirrorWant = false, mirrorReady = false;
static inline void mirrorService() { if (mirrorWant && spr.getPointer()) { memcpy(mirrorStrip, (uint16_t*)spr.getPointer() + mirrorRow * FBW, sizeof mirrorStrip); mirrorReady = true; mirrorWant = false; } }
void frameInvalidate() { prevValid = false; }                 // panel was re-initialised / woken: next push is a full one
void pushFrame() {
  mirrorService();
  uint16_t* cur = (uint16_t*)spr.getPointer();
  if (!cur) { spr.pushSprite(0, 0); return; }
  if (!prevFrame) prevFrame = (uint16_t*)malloc(FBW * FBH * sizeof(uint16_t));
  uint32_t n = millis();
  if (!prevFrame || !prevValid || n - lastFullPush > 5000) {   // full push (first frame, after re-init, and every 5 s as a self-heal)
    spr.pushSprite(0, 0);
    if (prevFrame) { memcpy(prevFrame, cur, FBW * FBH * sizeof(uint16_t)); prevValid = true; }
    lastFullPush = n; return;
  }
  bool oldSwap = tft.getSwapBytes(); tft.setSwapBytes(false);
  tft.startWrite();
  for (int y = 0; y < FBH; y++) {
    uint16_t* a = cur + y * FBW; uint16_t* b = prevFrame + y * FBW;
    int x0 = 0; while (x0 < FBW && a[x0] == b[x0]) x0++;
    if (x0 == FBW) continue;
    int x1 = FBW - 1; while (a[x1] == b[x1]) x1--;
    tft.pushImage(x0, y, x1 - x0 + 1, 1, a + x0);
    memcpy(b + x0, a + x0, (x1 - x0 + 1) * sizeof(uint16_t));
  }
  tft.endWrite();
  tft.setSwapBytes(oldSwap);
}

// ═══ Icons ══════════════════════════════════════════════════════════════════
void iconBell(int x, int y, uint16_t c) {
  spr.fillSmoothCircle(x, y - 1, 3, c); spr.fillRect(x - 3, y - 1, 7, 3, c);
  spr.drawFastHLine(x - 4, y + 2, 9, c); spr.fillRect(x - 1, y + 3, 2, 2, c);
}
void iconBattery(int x, int y, uint8_t pct, bool chg, uint16_t frame) {
  uint16_t fc = pct > 40 ? COL_OK : pct > 15 ? COL_WARN : COL_BAD;
  spr.drawRoundRect(x, y, 16, 8, 2, frame); spr.fillRect(x + 16, y + 2, 2, 4, frame);
  int w = max(1, 12 * pct / 100); spr.fillRect(x + 2, y + 2, w, 4, fc);
  if (chg) { spr.drawLine(x + 9, y + 1, x + 6, y + 4, COL_WHITE); spr.drawLine(x + 6, y + 4, x + 10, y + 4, COL_WHITE); spr.drawLine(x + 10, y + 4, x + 7, y + 7, COL_WHITE); }
}
void iconWifi(int x, int y, uint16_t c, uint16_t bg) {
  wArc(x, y, 8, 7, 135, 225, c, bg, false);
  wArc(x, y, 5, 4, 135, 225, c, bg, false);
  spr.fillSmoothCircle(x, y - 1, 1, c, bg);
}
void iconMoonSmall(int x, int y, uint16_t c, uint16_t bg) { spr.fillSmoothCircle(x, y, 4, c, bg); spr.fillSmoothCircle(x + 2, y - 2, 3, bg, bg); }

// ═══ Weather art ════════════════════════════════════════════════════════════
void cloudShape(float cx, float cy, float s, uint16_t c, uint16_t bg) {
  spr.fillSmoothCircle(cx - 8 * s, cy + 2 * s, 7 * s, c, bg);
  spr.fillSmoothCircle(cx + 1 * s, cy - 4 * s, 10 * s, c, bg);
  spr.fillSmoothCircle(cx + 10 * s, cy + 3 * s, 6 * s, c, bg);
  spr.fillSmoothRoundRect(cx - 15 * s, cy + 1 * s, 31 * s, 9 * s, 4 * s, c, bg);
}
void sunShape(float cx, float cy, float s, uint16_t bg, bool rays) {
  uint16_t core = C565(255, 200, 40), glow = mixc(C565(255, 150, 0), bg, 70);
  float rot = wave(millis(), 2600.f);
  if (rays) for (int i = 0; i < 8; i++) {
    float a = rot + i * 0.7854f;
    wLine(cx + cosf(a) * 13 * s, cy + sinf(a) * 13 * s, cx + cosf(a) * 18 * s, cy + sinf(a) * 18 * s, max(1.f, 2.5f * s), core, bg);
  }
  spr.fillSmoothCircle(cx, cy, 11 * s, glow, bg);
  spr.fillSmoothCircle(cx, cy, 9 * s, core, bg);
  spr.fillSmoothCircle(cx - 3 * s, cy - 3 * s, 3 * s, C565(255, 240, 170), core);
}
void moonShape(float cx, float cy, float s, uint16_t bg) {
  spr.fillSmoothCircle(cx, cy, 10 * s, C565(235, 235, 210), bg);
  spr.fillSmoothCircle(cx + 5 * s, cy - 4 * s, 9 * s, bg, bg);
}
void drawWxIcon(WxIcon k, int cx, int cy, float s, bool day, uint16_t bg) {
  uint32_t t = millis();
  uint16_t cw = C565(230, 236, 250), cg = C565(150, 160, 185);
  switch (k) {
    case WI_SUN: if (day) sunShape(cx, cy, s, bg, true); else moonShape(cx, cy, s * 1.2f, bg); break;
    case WI_PARTLY:
      if (day) sunShape(cx - 7 * s, cy - 7 * s, s * .8f, bg, true); else moonShape(cx - 7 * s, cy - 8 * s, s, bg);
      cloudShape(cx + 3 * s + sinf(wave(t, 900.f)) * 1.5f * s, cy + 5 * s, s * .85f, cw, bg); break;
    case WI_CLOUD:
      cloudShape(cx - 6 * s, cy - 5 * s, s * .65f, cg, bg);
      cloudShape(cx + 3 * s + sinf(wave(t, 1100.f)) * 2 * s, cy + 3 * s, s * .9f, cw, bg); break;
    case WI_FOG:
      for (int i = 0; i < 4; i++) { float o = sinf(wave(t, 700.f) + i) * 4 * s;
        wLine(cx - 16 * s + o, cy - 9 * s + i * 7 * s, cx + 16 * s + o, cy - 9 * s + i * 7 * s, 2.5f * s, cg, bg); }
      break;
    case WI_DRIZZLE: case WI_RAIN: case WI_STORM: {
      cloudShape(cx, cy - 6 * s, s * .95f, k == WI_STORM ? cg : cw, bg);
      int drops = k == WI_DRIZZLE ? 3 : 5;
      for (int i = 0; i < drops; i++) {
        float ph = fmodf((t % 500) / 500.f + i * .37f, 1.f);
        float x = cx - 12 * s + i * (24.f * s / (drops - 1)) - ph * 3 * s, y = cy + 6 * s + ph * 14 * s;
        wLine(x, y, x - 2 * s, y + 5 * s, 1.6f * s, mixc(C565(90, 170, 255), bg, (uint8_t)(255 * (1 - ph))), bg);
      }
      if (k == WI_STORM && (t % 2200) < 180) {
        spr.fillTriangle(cx + 1 * s, cy + 2 * s, cx - 6 * s, cy + 14 * s, cx + 1 * s, cy + 12 * s, C565(255, 230, 60));
        spr.fillTriangle(cx + 1 * s, cy + 10 * s, cx + 6 * s, cy + 10 * s, cx - 3 * s, cy + 24 * s, C565(255, 230, 60));
      }
    } break;
    case WI_SNOW:
      cloudShape(cx, cy - 6 * s, s * .95f, cw, bg);
      for (int i = 0; i < 5; i++) { float ph = fmodf((t % 1400) / 1400.f + i * .29f, 1.f);
        spr.fillSmoothCircle(cx - 12 * s + i * 6 * s + sinf(ph * 6 + i) * 2 * s, cy + 6 * s + ph * 15 * s, 1.6f * s, cw, bg); }
      break;
  }
}

// Moon with correct terminator, drawn scanline by scanline
void drawMoon(int cx, int cy, int r, float phase, uint16_t bg) {
  uint16_t lit = C565(236, 232, 210), dark = mixc(C565(60, 62, 80), bg, 200);
  float k = cosf(phase * 2 * PI);
  for (int y = -r; y <= r; y++) {
    float w = sqrtf((float)(r * r - y * y));
    spr.drawFastHLine(cx - (int)w, cy + y, (int)(2 * w) + 1, dark);
    float a, b;
    if (phase < .5f) { a = w * k; b = w; } else { a = -w; b = -w * k; }
    if (b > a) spr.drawFastHLine(cx + (int)roundf(a), cy + y, (int)roundf(b - a) + 1, lit);
  }
  spr.drawSmoothCircle(cx, cy, r, mixc(lit, bg, 90), bg);
  if (moonIllum(phase) > .3f) {                              // a few craters
    spr.fillSmoothCircle(cx - r / 3, cy - r / 4, max(1, r / 6), mixc(C565(180, 176, 160), lit, 120));
    spr.fillSmoothCircle(cx + r / 4, cy + r / 3, max(1, r / 7), mixc(C565(180, 176, 160), lit, 120));
  }
}

// ═══ Ambient particles ══════════════════════════════════════════════════════
struct Pt { float x, y, v; uint8_t b; };
Pt pts[26]; bool ptsInit = false;
void drawParticles() {
  if (!ptsInit) { for (auto& p : pts) { p.x = random(W); p.y = SB + random(CH); p.v = 2 + random(60) / 10.f; p.b = 30 + random(90); } ptsInit = true; }
  bool stars = (S.theme == 5) || nightNow;
  uint32_t t = millis();
  for (int i = 0; i < 26; i++) {
    Pt& p = pts[i];
    if (stars) {
      uint8_t tw = (uint8_t)(p.b * (.55f + .45f * sinf(wave(t, 400.f) + i * 1.7f)));
      spr.drawPixel((int)p.x, (int)p.y, mixc(nightNow ? T->pri : COL_WHITE, bgAt((int)p.y), nightNow ? tw / 3 : tw));
    } else {
      p.y -= p.v * fdt; if (p.y < SB) { p.y = H - 1; p.x = random(W); }
      spr.drawPixel((int)p.x, (int)p.y, mixc(T->pri, bgAt((int)p.y), p.b / 2));
    }
  }
}
