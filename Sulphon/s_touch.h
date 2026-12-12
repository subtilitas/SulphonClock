#pragma once
/* ═══════════════════════════════════════════════════════════════════════════
   s_touch.h — gesture engine for one pad: a TTP223 (interrupt driven) or the
   whole FT6336G touch screen plus the BOOT key (polled)
     tap / double / triple           -> onTap(n)
     hold 0.45-1.1 s                 -> onHold(+1)   next page
     hold 1.1-4.5 s                  -> onHold(-1)   previous page
     hold >= 4.5 s                   -> onRepair()   re-init display, home
     every press edge (no delay)     -> onPress()    used by the game
     touch screen only: swipe left   -> onHold(+1), swipe right -> onHold(-1)
   ═══════════════════════════════════════════════════════════════════════════ */
volatile uint32_t tqT[16]; volatile uint8_t tqL[16]; volatile uint8_t tqHead = 0, tqTail = 0;
bool touchAttached = false;
#if HAS_TOUCHSCREEN
// ─── FT6336G capacitive touch screen (I2C 0x38) + BOOT key ───────────────────
// The whole screen is one pad. The controller is polled every TS_POLL_MS; PIN_TP_INT is only the wake source.
// Registers: 0x02 = number of touch points, 0x03..0x06 = point 1 X high/low, Y high/low (panel portrait, 240 x 320),
// 0xA4 = interrupt mode (0: INT stays LOW while a finger is down).
#define FT6336_ADDR 0x38
#define TS_POLL_MS  8
struct { bool ready, down; int16_t x, y, x0; uint32_t lastPoll, downAt; int8_t swipe; } TS = {false, false, 0, 0, 0, 0, 0, 0};
bool touchLevelMode();
void touchHwInit() {
  pinMode(PIN_TP_INT, INPUT_PULLUP); pinMode(PIN_KEY, INPUT_PULLUP);
  gpio_hold_dis((gpio_num_t)PIN_TP_RST);
  i2cBegin(); TS.ready = false; TS.down = false;
  pinMode(PIN_TP_RST, OUTPUT);
  if (esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_UNDEFINED) {   // power-on or reset: reset the controller, it answers ~300 ms later
    digitalWrite(PIN_TP_RST, LOW); delay(10); digitalWrite(PIN_TP_RST, HIGH);
    for (int i = 0; i < 40 && !touchLevelMode(); i++) delay(10);
  } else {                                           // wake from deep sleep: RST was held HIGH, the controller kept running
    digitalWrite(PIN_TP_RST, HIGH); touchLevelMode();
  }
}
// Puts the controller in level mode. Returns false while it does not answer.
bool touchLevelMode() { TS.ready = i2cWrite(FT6336_ADDR, 0xA4, 0x00); return TS.ready; }
// One poll. Returns true while a finger is on the screen; x runs 0..319 left to right in landscape.
bool tsRead() {
  uint8_t b[5];
  if (!i2cRead(FT6336_ADDR, 0x02, b, 5)) { TS.ready = false; return false; }
  if (!TS.ready) { TS.ready = true; i2cWrite(FT6336_ADDR, 0xA4, 0x00); }
  uint8_t n = b[0] & 0x0F;
  if (n < 1 || n > 2) return false;
  int16_t px = ((b[1] & 0x0F) << 8) | b[2], py = ((b[3] & 0x0F) << 8) | b[4];   // portrait coordinates
  bool flip = (TOUCH_FLIP_X != 0) != (DISPLAY_ROTATION == 3);
  TS.x = flip ? (NW - 1 - py) : py; TS.y = flip ? px : (NH - 1 - px);
  return true;
}
static inline bool keyDown() { return digitalRead(PIN_KEY) == LOW; }
bool padDown() { return tsRead() || keyDown(); }        // a fresh reading (sleep code)
void touchAttach() { touchAttached = true; }
void touchDetach() { touchAttached = false; }
#else
// ─── TTP223 pad: edges arrive through an interrupt ───────────────────────────
void IRAM_ATTR touchISR() {
  uint8_t lvl = gpio_get_level((gpio_num_t)PIN_TOUCH);
  uint8_t nx = (tqHead + 1) & 15;
  if (nx != tqTail) { tqT[tqHead] = (uint32_t)(esp_timer_get_time() / 1000); tqL[tqHead] = lvl; tqHead = nx; }
}
void touchHwInit() { gpio_hold_dis((gpio_num_t)PIN_TOUCH); pinMode(PIN_TOUCH, INPUT_PULLDOWN); }
static inline bool padDown() { return digitalRead(PIN_TOUCH) == HIGH; }
void touchAttach() {
  if (touchAttached) return;
  pinMode(PIN_TOUCH, INPUT_PULLDOWN);
  attachInterrupt(digitalPinToInterrupt(PIN_TOUCH), touchISR, CHANGE);
  touchAttached = true;
}
void touchDetach() {
  if (!touchAttached) return;
  detachInterrupt(digitalPinToInterrupt(PIN_TOUCH));
  touchAttached = false;
}
#endif

#define HOLD_NEXT_MS    450
#define HOLD_BACK_MS   1100
#define HOLD_REPAIR_MS 4500
#define TAP_GAP_MS      260
#define TAP_MIN_MS       20
struct { bool down; uint32_t downT, upT; uint8_t taps; bool ignoreUp; } G = {false, 0, 0, 0, false};
uint32_t touchCount = 0;

void onTap(uint8_t n);
void onHold(int dir);
void onPress();
void onRepair();
void activity();

void touchPushEdge(uint32_t t, uint8_t l) {
  noInterrupts();                                     // the pad ISR writes the same queue
  uint8_t nx = (tqHead + 1) & 15;
  if (nx != tqTail) { tqT[tqHead] = t; tqL[tqHead] = l; tqHead = nx; }
  interrupts();
}
void touchProcess() {
#if HAS_TOUCHSCREEN
  { uint32_t now = millis();
    if (touchAttached && now - TS.lastPoll >= TS_POLL_MS) {
      TS.lastPoll = now;
      bool fin = tsRead(), d = fin || keyDown();
      if (d && !TS.down) { TS.down = true; TS.downAt = now; TS.x0 = fin ? TS.x : -1; TS.swipe = 0; touchPushEdge(now, 1); }
      else if (!d && TS.down) {
        TS.down = false;                              // TS.x holds the last position before the finger left
        int dx = TS.x - TS.x0;
        if (TS.x0 >= 0 && abs(dx) >= SWIPE_MIN_PX && now - TS.downAt < 800) TS.swipe = dx < 0 ? +1 : -1;   // finger moves left: next page
        touchPushEdge(now, 0);
      }
    }
  }
#endif
  while (tqTail != tqHead) {
    uint32_t t = tqT[tqTail]; uint8_t l = tqL[tqTail]; tqTail = (tqTail + 1) & 15;
    if (l && !G.down) {
      G.down = true; G.downT = t; touchCount++;
      activity();
      if (!G.ignoreUp) onPress();
    } else if (!l && G.down) {
      G.down = false;
      uint32_t d = t - G.downT;
      if (G.ignoreUp) { G.ignoreUp = false; G.taps = 0; continue; }
#if HAS_TOUCHSCREEN
      if (TS.swipe) { int dir = TS.swipe; TS.swipe = 0; G.taps = 0; onHold(dir); continue; }
#endif
      if (d < TAP_MIN_MS) continue;
      if (d >= HOLD_REPAIR_MS) { G.taps = 0; onRepair(); }
      else if (d >= HOLD_NEXT_MS) { G.taps = 0; onHold(d >= HOLD_BACK_MS ? -1 : +1); }
      else { G.taps++; G.upT = t; if (G.taps >= 3) { G.taps = 0; onTap(3); } }
    }
  }
  uint32_t now = millis();
#if !HAS_TOUCHSCREEN
  // safety net for missed edges (ISR detached during sleep transitions): a level that disagrees for 50 ms becomes an edge
  static uint32_t mism = 0; static bool mismOn = false;
  bool lvl = padDown();
  if (lvl != G.down) { if (!mismOn) { mismOn = true; mism = now; } else if (now - mism > 50) { touchPushEdge(now, lvl); mismOn = false; } }
  else mismOn = false;
#endif
  if (!G.down && G.taps && now - G.upT > TAP_GAP_MS) { uint8_t n = G.taps; G.taps = 0; onTap(n); }
}
float holdProgress() { if (!G.down || G.ignoreUp) return 0; return (millis() - G.downT) / (float)HOLD_BACK_MS; }
uint32_t holdMs() { return (G.down && !G.ignoreUp) ? millis() - G.downT : 0; }
// the press that woke the device must not also trigger an action
void touchSwallowCurrent() {
  tqTail = tqHead;
#if HAS_TOUCHSCREEN
  TS.down = padDown(); TS.swipe = 0; TS.x0 = -1;
  if (TS.down) { G.down = true; G.downT = millis(); G.ignoreUp = true; }
#else
  if (padDown()) { G.down = true; G.downT = millis(); G.ignoreUp = true; }
#endif
  else { G.down = false; G.ignoreUp = false; }
  G.taps = 0;
}
