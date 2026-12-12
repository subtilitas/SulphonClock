#pragma once
/* ═══════════════════════════════════════════════════════════════════════════
   s_qr.h — tiny QR encoder: versions 1-4 (up to 78 bytes), byte mode, ECC level L, single block.
   Enough for "http://<ip>/" and "WIFI:S:<name>;T:nopass;;". Verified against OpenCV's decoder
   (the same algorithm in Python decodes every test string) — keep the two in sync.
   ═══════════════════════════════════════════════════════════════════════════ */
#define QR_MAXN 33
static const uint8_t QR_CAP[5] = {0, 19, 34, 55, 80};     // data codewords per version (ECC L)
static const uint8_t QR_ECC[5] = {0, 7, 10, 15, 20};      // ecc codewords per version
uint8_t qrM[QR_MAXN][QR_MAXN];                             // module values  [y][x]
uint8_t qrF[QR_MAXN][QR_MAXN];                             // function-module flags
uint8_t qrT[QR_MAXN][QR_MAXN];                             // scratch for mask trials
uint8_t qrBest[QR_MAXN][QR_MAXN];
uint8_t qrN = 0;                                           // size of the current code (0 = none)
char qrText[80] = "";                                      // text the current code encodes

static uint8_t qrMul(uint8_t a, uint8_t b) {               // GF(256), polynomial 0x11D
  uint8_t r = 0;
  while (b) { if (b & 1) r ^= a; a = (uint8_t)((a << 1) ^ ((a & 0x80) ? 0x1D : 0)); b >>= 1; }
  return r;
}
static void qrEcc(const uint8_t* data, int nd, uint8_t* rem, int n) {
  uint8_t g[21]; int gl = 1; g[0] = 1;
  uint8_t root = 1;
  for (int i = 0; i < n; i++) {                            // g = g * (x - alpha^i), high order first
    uint8_t ng[21] = {0};
    for (int j = 0; j < gl; j++) { ng[j] ^= g[j]; ng[j + 1] ^= qrMul(g[j], root); }
    gl++; memcpy(g, ng, gl); root = qrMul(root, 2);
  }
  for (int i = 0; i < n; i++) rem[i] = 0;
  for (int k = 0; k < nd; k++) {
    uint8_t f = data[k] ^ rem[0];
    for (int i = 0; i < n - 1; i++) rem[i] = rem[i + 1];
    rem[n - 1] = 0;
    for (int i = 0; i < n; i++) rem[i] ^= qrMul(g[i + 1], f);
  }
}
static void qrSetF(int x, int y, bool v) { qrM[y][x] = v ? 1 : 0; qrF[y][x] = 1; }
static bool qrMask(int m, int x, int y) {
  switch (m) {
    case 0: return (x + y) % 2 == 0;
    case 1: return y % 2 == 0;
    case 2: return x % 3 == 0;
    case 3: return (x + y) % 3 == 0;
    case 4: return (x / 3 + y / 2) % 2 == 0;
    case 5: return (x * y) % 2 + (x * y) % 3 == 0;
    case 6: return ((x * y) % 2 + (x * y) % 3) % 2 == 0;
    default: return ((x + y) % 2 + (x * y) % 3) % 2 == 0;
  }
}
static void qrWriteFmt(uint8_t g[QR_MAXN][QR_MAXN], int n, int m) {
  uint32_t d = (1u << 3) | (uint32_t)m, r = d;             // ECC level L = 01, then 3 mask bits
  for (int i = 0; i < 10; i++) r = (r << 1) ^ ((r >> 9) * 0x537u);
  uint32_t f = ((d << 10) | r) ^ 0x5412u;
  for (int i = 0; i <= 5; i++) g[i][8] = (f >> i) & 1;
  g[7][8] = (f >> 6) & 1; g[8][8] = (f >> 7) & 1; g[8][7] = (f >> 8) & 1;
  for (int i = 9; i < 15; i++) g[8][14 - i] = (f >> i) & 1;
  for (int i = 0; i < 8; i++) g[8][n - 1 - i] = (f >> i) & 1;
  for (int i = 8; i < 15; i++) g[n - 15 + i][8] = (f >> i) & 1;
  g[n - 8][8] = 1;
}
static int qrPenalty(uint8_t g[QR_MAXN][QR_MAXN], int n) {
  int p = 0;
  for (int dir = 0; dir < 2; dir++) {
    for (int a = 0; a < n; a++) {
      uint8_t line[QR_MAXN];
      for (int b = 0; b < n; b++) line[b] = dir == 0 ? g[a][b] : g[b][a];
      int run = 1;
      for (int i = 1; i < n; i++) {
        if (line[i] == line[i - 1]) run++;
        else { if (run >= 5) p += 3 + run - 5; run = 1; }
      }
      if (run >= 5) p += 3 + run - 5;
      static const uint8_t P1[11] = {1,0,1,1,1,0,1,0,0,0,0}, P2[11] = {0,0,0,0,1,0,1,1,1,0,1};
      for (int i = 0; i + 11 <= n; i++) {
        bool a1 = true, a2 = true;
        for (int k = 0; k < 11; k++) { if (line[i + k] != P1[k]) a1 = false; if (line[i + k] != P2[k]) a2 = false; }
        if (a1 || a2) p += 40;
      }
    }
  }
  for (int y = 0; y < n - 1; y++) for (int x = 0; x < n - 1; x++)
    if (g[y][x] == g[y][x + 1] && g[y][x] == g[y + 1][x] && g[y][x] == g[y + 1][x + 1]) p += 3;
  int dark = 0, total = n * n;
  for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) dark += g[y][x];
  int k = (abs(dark * 20 - total * 10) + total - 1) / total - 1;
  return p + k * 10;
}
// Encode `text` into qrM. Returns false (and qrN = 0) when it does not fit in version 4.
bool qrBuild(const char* text) {
  if (qrN && strncmp(text, qrText, sizeof qrText) == 0) return true;      // cached
  int len = strlen(text), ver = 0;
  for (int v = 1; v <= 4; v++) if (len <= QR_CAP[v] - 2) { ver = v; break; }
  if (!ver || len >= (int)sizeof qrText) { qrN = 0; return false; }
  int n = 17 + 4 * ver, cap = QR_CAP[ver];
  uint8_t data[80]; memset(data, 0, sizeof data);
  int nb = 0;
  auto put = [&](uint32_t val, int bits) { for (int i = bits - 1; i >= 0; i--) { if ((val >> i) & 1) data[nb >> 3] |= 0x80 >> (nb & 7); nb++; } };
  put(4, 4); put(len, 8);
  for (int i = 0; i < len; i++) put((uint8_t)text[i], 8);
  put(0, min(4, cap * 8 - nb));
  while (nb & 7) nb++;
  for (int k = 0; nb < cap * 8; k++) put((k & 1) ? 0x11 : 0xEC, 8);
  uint8_t cw[100]; memcpy(cw, data, cap); qrEcc(data, cap, cw + cap, QR_ECC[ver]);
  memset(qrM, 0, sizeof qrM); memset(qrF, 0, sizeof qrF);
  auto finder = [&](int cx, int cy) {
    for (int dy = -4; dy <= 4; dy++) for (int dx = -4; dx <= 4; dx++) {
      int x = cx + dx, y = cy + dy;
      if (x >= 0 && x < n && y >= 0 && y < n) { int d = max(abs(dx), abs(dy)); qrSetF(x, y, d != 2 && d != 4); }
    }
  };
  finder(3, 3); finder(n - 4, 3); finder(3, n - 4);
  for (int i = 8; i < n - 8; i++) { qrSetF(i, 6, i % 2 == 0); qrSetF(6, i, i % 2 == 0); }
  if (ver >= 2) { int ax = n - 7; for (int dy = -2; dy <= 2; dy++) for (int dx = -2; dx <= 2; dx++) qrSetF(ax + dx, ax + dy, max(abs(dx), abs(dy)) != 1); }
  qrSetF(8, 4 * ver + 9, true);
  for (int i = 0; i < 9; i++) { qrF[8][i] = 1; qrF[i][8] = 1; }
  for (int i = 0; i < 8; i++) { qrF[8][n - 1 - i] = 1; qrF[n - 1 - i][8] = 1; }
  int idx = 0; bool up = true;                                              // data in the zigzag
  for (int x = n - 1; x > 0; x -= 2) {
    if (x == 6) x--;
    for (int s = 0; s < n; s++) {
      int y = up ? n - 1 - s : s;
      for (int dx = 0; dx < 2; dx++) {
        int xx = x - dx;
        if (!qrF[y][xx]) {
          uint8_t bit = 0;
          if (idx < (cap + QR_ECC[ver]) * 8) bit = (cw[idx >> 3] >> (7 - (idx & 7))) & 1;
          idx++; qrM[y][xx] = bit;
        }
      }
    }
    up = !up;
  }
  int bestPen = 1 << 30, bestMask = 0;
  for (int m = 0; m < 8; m++) {
    for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) qrT[y][x] = qrM[y][x] ^ ((!qrF[y][x] && qrMask(m, x, y)) ? 1 : 0);
    qrWriteFmt(qrT, n, m);
    int pen = qrPenalty(qrT, n);
    if (pen < bestPen) { bestPen = pen; bestMask = m; memcpy(qrBest, qrT, sizeof qrT); }
  }
  (void)bestMask;
  memcpy(qrM, qrBest, sizeof qrM);
  qrN = n; strncpy(qrText, text, sizeof qrText - 1); qrText[sizeof qrText - 1] = 0;
  return true;
}
// Draw the code with a white quiet zone of 2 modules. (x, y) = top-left of the white square.
int qrDraw(const char* text, int x, int y, int scale) {
  if (!qrBuild(text)) return 0;
  int side = (qrN + 4) * scale;
  spr.fillRect(x, y, side, side, 0xFFFF);
  for (int j = 0; j < qrN; j++) for (int i = 0; i < qrN; i++)
    if (qrM[j][i]) spr.fillRect(x + (i + 2) * scale, y + (j + 2) * scale, scale, scale, 0x0000);
  return side;
}
