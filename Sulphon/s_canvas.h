#pragma once
/* ═══════════════════════════════════════════════════════════════════════════
   s_canvas.h — the frame buffer and the layout transform.

   Pages are laid out on a 160 x 128 grid (W x H, "layout units"). The frame
   buffer has the panel's own resolution (NW x NH). On a 160 x 128 panel both
   are the same and `spr` is the TFT_eSPI sprite itself. On a larger panel
   `spr` is a Canvas: it takes layout units and draws at panel resolution.
     • positions map through nX()/nY() (2.0 and 1.875 on 320 x 240)
     • rectangles map edge to edge, so neighbours never gap or overlap
     • circles, arcs, corner radii and line widths scale by KS = min(KX, KY)
       and stay round
     • text uses a larger font, not a magnified one (see fontFor)
   Code that writes the frame buffer directly (Builder, Life, Window faces)
   uses FBW/FBH and the same mapping functions.
   ═══════════════════════════════════════════════════════════════════════════ */
#define UI_SCALED (NW != W || NH != H)
#define FBW NW
#define FBH NH
static constexpr float KX = (float)NW / W, KY = (float)NH / H, KS = KX < KY ? KX : KY;

static inline int nX(int x) { int t = x * NW; return t >= 0 ? t / W : -((-t + W - 1) / W); }
static inline int nY(int y) { int t = y * NH * 2 + H; return t >= 0 ? t / (2 * H) : -((-t + 2 * H - 1) / (2 * H)); }

TFT_eSPI tft;
#if !UI_SCALED
TFT_eSprite spr(&tft);
#else
#include <Fonts/GFXFF/gfxfont.h>
TFT_eSprite sprN(&tft);
class Canvas {
  int ox = 0, oy = 0;                       // viewport origin in layout units (0 while the datum is off)
  int vx = 0, vy = 0, vw = W, vh = H; bool vd = false;
  uint8_t font = 1, datum = TL_DATUM;
  inline int X(int x) const { return nX(ox + x) - nX(ox); }
  inline int Y(int y) const { return nY(oy + y) - nY(oy); }
  inline float FX(float x) const { return (ox + x) * KX - nX(ox); }     // continuous coordinates
  inline float FY(float y) const { return (oy + y) * KY - nY(oy); }
  inline float CX(float x) const { return FX(x + .5f) - .5f; }          // centre of layout pixel x, as a native pixel index
  inline float CY(float y) const { return FY(y + .5f) - .5f; }
  static inline int R(float r) { return (int)lroundf((r + .5f) * KS - .5f); }   // a radius-r disc is 2r+1 px wide
  static inline int T(float t) { int v = (int)lroundf(t * KS); return v < 1 ? 1 : v; }
  // The wedge-line family of TFT_eSPI ignores the viewport datum: switch it off for the call and add the origin here.
  template <class F> void absNative(F f) {
    sprN.setViewport(nX(vx), nY(vy), nX(vx + vw) - nX(vx), nY(vy + vh) - nY(vy), false);
    f(vd ? nX(vx) : 0, vd ? nY(vy) : 0);
    sprN.setViewport(nX(vx), nY(vy), nX(vx + vw) - nX(vx), nY(vy + vh) - nY(vy), vd);
  }
  // Layout font -> native font. 1 (8 px) -> 2 (16 px), 2 (16 px) -> 4 (26 px), 4 (26 px) -> FreeSans 24 pt,
  // 6 (48 px digits) -> 8 (75 px digits), 7 (48 px seven-segment) -> 7 at twice the size.
  static int layoutH(uint8_t f) { return f == 1 ? 8 : f == 2 ? 16 : f == 4 ? 26 : 48; }
  int useFont(uint8_t f) {                  // selects the native font, returns its height
    sprN.setTextSize(1); sprN.setFreeFont(nullptr);
    switch (f) {
      case 1: sprN.setTextFont(2); return 16;
      case 2: sprN.setTextFont(4); return 26;
      case 4: sprN.setFreeFont(&FreeSans24pt7b); return 40;
      case 6: sprN.setTextFont(8); return 75;
      case 7: sprN.setTextFont(7); sprN.setTextSize(2); return 96;
      default: sprN.setTextFont(f); return sprN.fontHeight();
    }
  }
 public:
  void setColorDepth(int8_t b) { sprN.setColorDepth(b); }
  void* createSprite(int16_t, int16_t) { return sprN.createSprite(NW, NH); }
  void* getPointer() { return sprN.getPointer(); }
  void pushSprite(int32_t x, int32_t y) { sprN.pushSprite(x, y); }
  uint16_t alphaBlend(uint8_t a, uint16_t fg, uint16_t bg) { return sprN.alphaBlend(a, fg, bg); }

  void setViewport(int x, int y, int w, int h, bool d = true) {
    vx = x; vy = y; vw = w; vh = h; vd = d; ox = d ? x : 0; oy = d ? y : 0;
    sprN.setViewport(nX(x), nY(y), nX(x + w) - nX(x), nY(y + h) - nY(y), d);
  }
  void resetViewport() { vx = vy = ox = oy = 0; vw = W; vh = H; vd = false; sprN.resetViewport(); }

  // ── rectangles: edge to edge ──
  void fillRect(int x, int y, int w, int h, uint32_t c) {
    if (w <= 0 || h <= 0) return;
    int x0 = X(x), y0 = Y(y); sprN.fillRect(x0, y0, X(x + w) - x0, Y(y + h) - y0, c);
  }
  void drawPixel(int x, int y, uint32_t c) { fillRect(x, y, 1, 1, c); }
  void drawFastHLine(int x, int y, int w, uint32_t c) { fillRect(x, y, w, 1, c); }
  void drawFastVLine(int x, int y, int h, uint32_t c) { fillRect(x, y, 1, h, c); }
  void fillRectVGradient(int x, int y, int w, int h, uint32_t c1, uint32_t c2) {
    if (w <= 0 || h <= 0) return;
    int x0 = X(x), y0 = Y(y); sprN.fillRectVGradient(x0, y0, X(x + w) - x0, Y(y + h) - y0, c1, c2);
  }
  void drawRect(int x, int y, int w, int h, uint32_t c) {
    fillRect(x, y, w, 1, c); fillRect(x, y + h - 1, w, 1, c); fillRect(x, y, 1, h, c); fillRect(x + w - 1, y, 1, h, c);
  }
  uint16_t readPixel(int x, int y) { return sprN.readPixel((int)CX(x), (int)CY(y)); }

  // ── rounded rectangles ──
  void fillRoundRect(int x, int y, int w, int h, int r, uint32_t c) {
    if (w <= 0 || h <= 0) return;
    int x0 = X(x), y0 = Y(y), nw = X(x + w) - x0, nh = Y(y + h) - y0, nr = min((int)lroundf(r * KS), min(nw, nh) / 2);
    sprN.fillRoundRect(x0, y0, nw, nh, nr, c);
  }
  void fillSmoothRoundRect(int x, int y, int w, int h, int r, uint32_t c, uint32_t bg = 0x00FFFFFF) {
    if (w <= 0 || h <= 0) return;
    int x0 = X(x), y0 = Y(y), nw = X(x + w) - x0, nh = Y(y + h) - y0, nr = min((int)lroundf(r * KS), (min(nw, nh) - 1) / 2);
    if (nr < 1) { sprN.fillRect(x0, y0, nw, nh, c); return; }
    sprN.fillSmoothRoundRect(x0, y0, nw, nh, nr, c, bg);
  }
  void drawRoundRect(int x, int y, int w, int h, int r, uint32_t c) {
    if (w <= 0 || h <= 0) return;
    int x0 = X(x), y0 = Y(y), nw = X(x + w) - x0, nh = Y(y + h) - y0, nr = min((int)lroundf(r * KS), min(nw, nh) / 2);
    for (int i = 0; i < T(1) && nw - 2 * i > 0 && nh - 2 * i > 0; i++) sprN.drawRoundRect(x0 + i, y0 + i, nw - 2 * i, nh - 2 * i, max(0, nr - i), c);
  }
  void drawSmoothRoundRect(int x, int y, int r, int ir, int w, int h, uint32_t fg, uint32_t bg = 0x00FFFFFF, uint8_t q = 0xF) {
    int x0 = X(x), y0 = Y(y), nr = (int)lroundf(r * KS), nir = max(0, nr - T(r - ir));
    absNative([&](int ax, int ay) { sprN.drawSmoothRoundRect(x0 + ax, y0 + ay, nr, nir, X(x + w) - x0, Y(y + h) - y0, fg, bg, q); });   // w, h are the outer box; the library subtracts the corners
  }

  // ── round shapes: centre mapped, radius scaled by KS ──
  void fillSmoothCircle(int x, int y, float r, uint32_t c, uint32_t bg = 0x00FFFFFF) {
    if (r < 0) return;
    sprN.fillSmoothCircle((int)lroundf(CX(x)), (int)lroundf(CY(y)), R(r), c, bg);
  }
  void drawCircle(int x, int y, int r, uint32_t c) {
    int cx = (int)lroundf(CX(x)), cy = (int)lroundf(CY(y)), nr = R(r);
    for (int i = 0; i < T(1) && nr - i >= 0; i++) sprN.drawCircle(cx, cy, nr - i, c);
    if (T(1) > 1 && nr > 1) sprN.drawCircle(cx + 1, cy, nr - 1, c);   // closes the pinholes between two concentric midpoint circles
  }
  void drawSmoothCircle(int x, int y, int r, uint32_t fg, uint32_t bg) {
    int nr = R(r);
    absNative([&](int ax, int ay) { sprN.drawSmoothArc((int)lroundf(CX(x)) + ax, (int)lroundf(CY(y)) + ay, nr + 1, max(0, nr - T(1) + 1), 0, 360, fg, bg, false); });
  }
  void drawEllipse(int x, int y, int rx, int ry, uint32_t c) {
    int cx = (int)lroundf(CX(x)), cy = (int)lroundf(CY(y));
    for (int i = 0; i < T(1); i++) sprN.drawEllipse(cx, cy, max(0, (int)lroundf((rx + .5f) * KX - .5f) - i), max(0, (int)lroundf((ry + .5f) * KY - .5f) - i), c);
  }
  void drawSmoothArc(int x, int y, int r, int ir, uint32_t sa, uint32_t ea, uint32_t fg, uint32_t bg, bool roundEnds = false) {
    int nr = (int)lroundf((r + .5f) * KS), nir = max(0, (int)lroundf((ir + .5f) * KS) - 1);
    absNative([&](int ax, int ay) { sprN.drawSmoothArc((int)lroundf(CX(x)) + ax, (int)lroundf(CY(y)) + ay, nr, nir, sa, ea, fg, bg, roundEnds); });
  }
  void drawSpot(float x, float y, float r, uint32_t fg, uint32_t bg = 0x00FFFFFF) {
    absNative([&](int ax, int ay) { sprN.drawSpot(CX(x) + ax, CY(y) + ay, r * KS, fg, bg); });
  }

  // ── lines and triangles ──
  void drawWideLine(float ax_, float ay_, float bx, float by, float wd, uint32_t fg, uint32_t bg = 0x00FFFFFF) {
    absNative([&](int ax, int ay) { sprN.drawWideLine(CX(ax_) + ax, CY(ay_) + ay, CX(bx) + ax, CY(by) + ay, wd * KS, fg, bg); });
  }
  void drawLine(int x0, int y0, int x1, int y1, uint32_t c) {
    if (y0 == y1) { fillRect(min(x0, x1), y0, abs(x1 - x0) + 1, 1, c); return; }
    if (x0 == x1) { fillRect(x0, min(y0, y1), 1, abs(y1 - y0) + 1, c); return; }
    drawWideLine(x0, y0, x1, y1, 1, c);
  }
  void fillTriangle(int x0, int y0, int x1, int y1, int x2, int y2, uint32_t c) {
    sprN.fillTriangle((int)lroundf(CX(x0)), (int)lroundf(CY(y0)), (int)lroundf(CX(x1)), (int)lroundf(CY(y1)), (int)lroundf(CX(x2)), (int)lroundf(CY(y2)), c);
  }

  // ── text ──
  void setTextFont(uint8_t f) { font = f; }
  void setTextDatum(uint8_t d) { datum = d; sprN.setTextDatum(d); }
  void setTextColor(uint16_t c) { sprN.setTextColor(c); }
  // Fonts 2 and up have no glyph for 0x07, the bullet of the 8 px font: it is drawn as a dot of BULLET_W native px.
  static const int BULLET_W = 10;
  int nativeWidth(const char* s) {
    if (!strchr(s, 7)) return sprN.textWidth(s);
    char b[64]; int w = 0, n = 0;
    for (;; s++) {
      if (*s == 7 || !*s) { b[n] = 0; if (n) w += sprN.textWidth(b); n = 0; if (!*s) break; w += BULLET_W; }
      else if (n < 63) b[n++] = *s;
    }
    return w;
  }
  int16_t textWidth(const char* s, uint8_t f) { useFont(f); return (int16_t)ceilf(nativeWidth(s) / KX); }
  int16_t drawString(const char* s, int x, int y) {
    int nh = useFont(font);
    float box = layoutH(font) * KY;                       // the height the layout reserved for this line
    float ny = FY(y);
    if (datum <= TR_DATUM) ny += (box - nh) / 2;          // top datums: centre the smaller glyphs in the reserved line
    else if (datum >= BL_DATUM && datum <= BR_DATUM) ny -= (box - nh) / 2;
    bool hc = datum == TC_DATUM || datum == MC_DATUM || datum == BC_DATUM, hr = datum == TR_DATUM || datum == MR_DATUM || datum == BR_DATUM;
    float nx = hc ? CX(x) + .5f : hr ? FX(x + 1) : FX(x);
    if (!strchr(s, 7)) return (int16_t)ceilf(sprN.drawString(s, (int)lroundf(nx), (int)lroundf(ny)) / KX);
    // segments between bullets, drawn left to right with the vertical part of the datum kept
    int total = nativeWidth(s), px = (int)lroundf(hc ? nx - total / 2.f : hr ? nx - total : nx), py = (int)lroundf(ny);
    uint8_t vd = datum - datum % 3;                       // TL / ML / BL
    int cy = vd == TL_DATUM ? py + nh / 2 : vd == ML_DATUM ? py : py - nh / 2;
    uint32_t col = sprN.textcolor;
    sprN.setTextDatum(vd);
    char b[64]; int n = 0;
    for (;; s++) {
      if (*s == 7 || !*s) {
        b[n] = 0; if (n) px += sprN.drawString(b, px, py); n = 0;
        if (!*s) break;
        sprN.fillSmoothCircle(px + BULLET_W / 2, cy, 2, col); px += BULLET_W;
      } else if (n < 63) b[n++] = *s;
    }
    sprN.setTextDatum(datum);
    return (int16_t)ceilf(total / KX);
  }
};
Canvas spr;
#endif
