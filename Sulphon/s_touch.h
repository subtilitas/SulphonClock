#pragma once
/* ═══════════════════════════════════════════════════════════════════════════
   s_touch.h — interrupt-driven gesture engine for one TTP223 pad
     tap / double / triple           -> onTap(n)
     hold 0.45-1.1 s                 -> onHold(+1)   next page
     hold 1.1-4.5 s                  -> onHold(-1)   previous page
     hold >= 4.5 s                   -> onRepair()   re-init display, home
     every press edge (no delay)     -> onPress()    used by the game
   ═══════════════════════════════════════════════════════════════════════════ */
volatile uint32_t tqT[16]; volatile uint8_t tqL[16]; volatile uint8_t tqHead = 0, tqTail = 0;
void IRAM_ATTR touchISR() {
  uint8_t lvl = gpio_get_level((gpio_num_t)PIN_TOUCH);
  uint8_t nx = (tqHead + 1) & 15;
  if (nx != tqTail) { tqT[tqHead] = (uint32_t)(esp_timer_get_time() / 1000); tqL[tqHead] = lvl; tqHead = nx; }
}
bool touchAttached = false;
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
  uint8_t nx = (tqHead + 1) & 15;
  if (nx != tqTail) { tqT[tqHead] = t; tqL[tqHead] = l; tqHead = nx; }
}
void touchProcess() {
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
      if (d < TAP_MIN_MS) continue;
      if (d >= HOLD_REPAIR_MS) { G.taps = 0; onRepair(); }
      else if (d >= HOLD_NEXT_MS) { G.taps = 0; onHold(d >= HOLD_BACK_MS ? -1 : +1); }
      else { G.taps++; G.upT = t; if (G.taps >= 3) { G.taps = 0; onTap(3); } }
    }
  }
  // safety net for missed edges (ISR detached during sleep transitions)
  static uint32_t mism = 0;
  bool lvl = digitalRead(PIN_TOUCH); uint32_t now = millis();
  if (lvl != G.down) { if (!mism) mism = now | 1; if (now - mism > 50) { touchPushEdge(now, lvl); mism = 0; } }
  else mism = 0;
  if (!G.down && G.taps && now - G.upT > TAP_GAP_MS) { uint8_t n = G.taps; G.taps = 0; onTap(n); }
}
float holdProgress() { if (!G.down || G.ignoreUp) return 0; return (millis() - G.downT) / (float)HOLD_BACK_MS; }
uint32_t holdMs() { return (G.down && !G.ignoreUp) ? millis() - G.downT : 0; }
// the press that woke the device must not also trigger an action
void touchSwallowCurrent() {
  tqTail = tqHead;
  if (digitalRead(PIN_TOUCH)) { G.down = true; G.downT = millis(); G.ignoreUp = true; }
  else { G.down = false; G.ignoreUp = false; }
  G.taps = 0;
}
