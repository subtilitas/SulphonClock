#pragma once
/* ═══════════════════════════════════════════════════════════════════════════
   s_hw.h — backlight · RGB LED engine (with tri-state blue) · sound engine ·
   battery fuel gauge
   ═══════════════════════════════════════════════════════════════════════════ */

#if !HAS_NEOPIXEL
PwmOut pwmR  = {PIN_LR,   0, 5000, false};
PwmOut pwmG  = {PIN_LG,   1, 5000, false};
PwmOut pwmB  = {PIN_LB,   2, 5000, false};      // only used when BLUE_TRISTATE == 0
#endif
PwmOut pwmBL = {PIN_BL,   3, 5000, false};
#if !HAS_CODEC
PwmOut pwmBZ = {PIN_BUZZ, 4, 2000, false};
#endif
#if HAS_TOUCHSCREEN || HAS_CODEC
#include <Wire.h>
bool i2cUp = false;
void i2cBegin() { if (!i2cUp) { Wire.begin(PIN_TP_SDA, PIN_TP_SCL, 400000); Wire.setTimeOut(20); i2cUp = true; } }
bool i2cWrite(uint8_t addr, uint8_t reg, uint8_t val) {
  Wire.beginTransmission(addr); Wire.write(reg); Wire.write(val); return Wire.endTransmission() == 0;
}
bool i2cRead(uint8_t addr, uint8_t reg, uint8_t* buf, uint8_t n) {
  Wire.beginTransmission(addr); Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(addr, n) != n) return false;
  for (uint8_t i = 0; i < n; i++) buf[i] = Wire.read();
  return true;
}
#endif

static inline uint8_t gamma8(float v) { v = constrain(v, 0.f, 255.f); return (uint8_t)((v * v) / 255.f + 0.5f); }

// ═══ Backlight ══════════════════════════════════════════════════════════════
const uint8_t BL_LEVELS[5] = {60, 100, 145, 200, 255};   // gamma-corrected on output
#define BL_DIM    34
#define BL_NIGHT  200
float blCur = 0, blTarget = 0; uint32_t blLastMs = 0;
#if BL_PWM
static inline void blDrive(float v) { pwmWrite(pwmBL, gamma8(v)); }     // 5 kHz, 8 bit
#else
// The C3 build's backlight driver only lights on a steady HIGH: LEDC at 5 kHz/50%, 1 kHz, 200 Hz, even 100% duty,
// and software PWM all stay dark (bench-tested). So the backlight is plain on/off; brightness levels and
// the dim stage do not change the light, only whether it is on.
static inline void blDrive(float v) { digitalWrite(PIN_BL, v > 8.f ? HIGH : LOW); }
#endif
void blUpdate() {
  uint32_t n = millis(); float dt = (n - blLastMs) / 1000.f; blLastMs = n; if (dt > .2f) dt = .2f;
  float step = 800.f * dt;
  if (fabsf(blTarget - blCur) <= step) blCur = blTarget; else blCur += blTarget > blCur ? step : -step;
  blDrive(blCur);
}
void blSnap(float v) { blCur = blTarget = v; blDrive(v); }

// ═══ Blue channel: HIGH / FLOAT sigma-delta (never drives LOW) ══════════════
#if BLUE_TRISTATE && !HAS_NEOPIXEL
volatile uint8_t  blueDuty = 0;
volatile uint16_t blueAcc = 0;
hw_timer_t* blueTmr = nullptr;
bool blueReady = false; uint32_t blueZeroSince = 0;
void IRAM_ATTR blueISR() {
  uint16_t a = blueAcc + blueDuty;
  if (a >= 255) { a -= 255; REG_WRITE(GPIO_ENABLE_W1TS_REG, 1UL << PIN_LB); }
  else REG_WRITE(GPIO_ENABLE_W1TC_REG, 1UL << PIN_LB);
  blueAcc = a;
}
void blueInit() {
  pinMode(PIN_LB, OUTPUT); digitalWrite(PIN_LB, HIGH);
  REG_WRITE(GPIO_ENABLE_W1TC_REG, 1UL << PIN_LB);          // start floating
  blueReady = true;
}
void blueSet(uint8_t d) {
  if (!blueReady) blueInit();
  blueDuty = d;
  if (d == 0) {
    if (!blueZeroSince) blueZeroSince = millis() | 1;
    if (blueTmr && millis() - blueZeroSince > 800) hwTimerStop(blueTmr);
    if (!blueTmr) REG_WRITE(GPIO_ENABLE_W1TC_REG, 1UL << PIN_LB);
  } else {
    blueZeroSince = 0;
    if (d == 255 && !blueTmr) REG_WRITE(GPIO_ENABLE_W1TS_REG, 1UL << PIN_LB);
    else if (!blueTmr) blueTmr = hwTimerStart(20000, blueISR);
  }
}
void blueRelease() {                                        // before any sleep
  hwTimerStop(blueTmr); blueDuty = 0; blueZeroSince = 0;
  pinMode(PIN_LB, INPUT);                                   // float: both blue LEDs dark
  blueReady = false;
}
#endif

// ═══ RGB LED engine ═════════════════════════════════════════════════════════
enum LedFx : uint8_t { FX_OFF, FX_SOLID, FX_BREATHE, FX_HEART, FX_STROBE, FX_RAINBOW, FX_CANDLE, FX_BLIP };
struct LedState { LedFx fx; uint8_t r, g, b; uint16_t period; };
LedState led = {FX_OFF, 0, 0, 0, 3000};
float lr = 0, lg = 0, lb = 0; uint32_t ledLastMs = 0;
float flashK = 0; uint8_t flR = 0, flG = 0, flB = 0;          // tap flash overlay

void ledSet(LedFx fx, uint8_t r = 0, uint8_t g = 0, uint8_t b = 0, uint16_t period = 3000) {
  led.fx = fx; led.r = r; led.g = g; led.b = b; led.period = period ? period : 1000;
}
void ledFlash(uint8_t r, uint8_t g, uint8_t b) { flR = r; flG = g; flB = b; flashK = 1.f; }

static void hsv2rgb(float h, uint8_t& r, uint8_t& g, uint8_t& b) {
  h = fmodf(h, 1.f) * 6; int i = (int)h; float f = h - i, q = 1 - f;
  float rr = 0, gg = 0, bb = 0;
  switch (i) { case 0: rr = 1; gg = f; break; case 1: rr = q; gg = 1; break; case 2: gg = 1; bb = f; break;
               case 3: gg = q; bb = 1; break; case 4: rr = f; bb = 1; break; default: rr = 1; bb = q; }
  r = rr * 255; g = gg * 255; b = bb * 255;
}
void ledWriteRaw(uint8_t r, uint8_t g, uint8_t b) {
#if LED_GREEN_ONLY
  g = max(g, max(r, b)); r = 0; b = 0;                 // colour -> brightness on the one working channel
#endif
#if HAS_NEOPIXEL
  static uint8_t lastR = 0, lastG = 0, lastB = 0; static bool sent = false;
  if (sent && r == lastR && g == lastG && b == lastB) return;       // one 30 us frame per colour change, not per loop
  lastR = r; lastG = g; lastB = b; sent = true;
  neopixelWrite(PIN_NEO, r, g, b);
#else
#if LED_ACTIVE_LOW
  r = 255 - r; g = 255 - g; b = 255 - b;
#endif
  pwmWrite(pwmR, r); pwmWrite(pwmG, g);
#if BLUE_TRISTATE
  blueSet(b);
#else
  pwmWrite(pwmB, b);
#endif
#endif
}
void ledUpdate(float master) {
  uint32_t n = millis(); float dt = (n - ledLastMs) / 1000.f; ledLastMs = n; if (dt > .2f) dt = .2f;
  float ph = (n % led.period) / (float)led.period, k = 0;
  uint8_t r = led.r, g = led.g, b = led.b;
  switch (led.fx) {
    case FX_OFF:     k = 0; break;
    case FX_SOLID:   k = 1; break;
    case FX_BREATHE: k = .08f + .92f * (.5f - .5f * cosf(ph * 6.2832f)); break;
    case FX_HEART:   k = (ph < .08f) ? 1 : (ph < .16f) ? .15f : (ph < .24f) ? .8f : 0; break;
    case FX_STROBE:  k = ph < .5f ? 1 : 0; break;
    case FX_BLIP:    k = ph < .04f ? 1 : 0; break;
    case FX_RAINBOW: hsv2rgb(ph, r, g, b); k = 1; break;
    case FX_CANDLE: {
      static float c = .7f; c += ((random(1000) / 1000.f) * .6f + .4f - c) * min(1.f, dt * 14);
      k = c; break; }
  }
  float tr = r * k * master, tg = g * k * master, tb = b * k * master;
  if (flashK > 0) {
    tr = max(tr, flR * flashK * .5f); tg = max(tg, flG * flashK * .5f); tb = max(tb, flB * flashK * .5f);
    flashK -= dt * 7; if (flashK < 0) flashK = 0;
  }
  bool hard = led.fx == FX_STROBE || led.fx == FX_HEART || led.fx == FX_BLIP || flashK > 0;
  float a = hard ? 1.f : min(1.f, dt * 8.f);
  lr += (tr - lr) * a; lg += (tg - lg) * a; lb += (tb - lb) * a;
  ledWriteRaw(gamma8(lr), gamma8(lg), gamma8(lb));
}
void ledsOffNow() { led.fx = FX_OFF; flashK = 0; lr = lg = lb = 0; ledWriteRaw(0, 0, 0); }

// ═══ Sound engine — non-blocking sequencer ══════════════════════════════════
struct Note { uint16_t f, ms; };
#define NOTE_C5 523
#define NOTE_E5 659
#define NOTE_G5 784
#define NOTE_C6 1047
const Note T_CLASSIC[] = {{2730,90},{0,70},{2730,90},{0,70},{2730,90},{0,70},{2730,90},{0,600}};
const Note T_RISING[]  = {{523,110},{659,110},{784,110},{1047,110},{1319,260},{0,500}};
const Note T_CHIME[]   = {{1319,180},{988,180},{784,360},{0,900}};
const Note T_ARCADE[]  = {{880,60},{1760,60},{880,60},{1760,60},{1320,140},{0,420}};
const Note T_GENTLE[]  = {{659,320},{784,320},{988,640},{0,1300}};
const Note T_BIRDS[]   = {{3100,40},{3600,40},{0,60},{3300,40},{3900,60},{0,700},{2900,50},{3500,50},{0,900}};
struct Tone { const char* name; const Note* n; uint8_t len; };
const Tone TONES[] = {{"Classic",T_CLASSIC,8},{"Rising",T_RISING,6},{"Chime",T_CHIME,4},
                      {"Arcade",T_ARCADE,6},{"Gentle",T_GENTLE,4},{"Birds",T_BIRDS,9}};
#define TONE_N 6
const Note SFX_TAP[]   = {{3600,5}};
const Note SFX_PAGE[]  = {{2400,7},{3400,9}};
const Note SFX_BACK[]  = {{3400,7},{2400,9}};
const Note SFX_DONE[]  = {{1047,90},{1319,90},{1568,180}};
const Note SFX_START[] = {{1568,55},{2093,85}};
const Note SFX_STOP[]  = {{1568,55},{1047,85}};
const Note SFX_ERR[]   = {{300,120},{0,40},{300,120}};
const Note SFX_BOOT[]  = {{784,70},{1047,70},{1319,70},{1568,140}};
const Note SFX_FLAP[]  = {{1800,12},{2400,10}};
const Note SFX_SCORE[] = {{2093,40},{2637,60}};
const Note SFX_DIE[]   = {{600,80},{400,80},{250,200}};
const Note SFX_HOUR[]  = {{1319,160},{0,60},{1047,300}};
const Note SFX_LOWBAT[]= {{880,90},{0,60},{660,160}};
const uint8_t VOL_LEVEL[4] = {0, 10, 40, 128};               // duty, 128 = loudest square wave

struct { const Note* seq; uint8_t len, idx; bool loop, active; uint32_t t0; uint8_t vol; } snd = {nullptr, 0, 0, false, false, 0, 0};
#if HAS_CODEC
// ─── Tone output through the ES8311 codec and the speaker amplifier ─────────
// The ESP32-S3 is I2S master: 32 kHz, 16 bit, MCLK = 256 x fs = 8.192 MHz on PIN_I2S_MCK. A task writes a square wave
// of the requested frequency; frequency 0 writes silence. After AUDIO_IDLE_MS of silence the I2S driver is removed
// and the amplifier is shut down (PIN_AMP_EN HIGH).
#include <driver/i2s.h>
#define AUDIO_FS       32000
#define AUDIO_IDLE_MS   3000
#define ES8311_ADDR     0x18
volatile uint16_t auFreq = 0; volatile uint8_t auVol = 0; volatile bool auUp = false, auBusy = false;
bool auTaskOn = false, auCodecOk = false; uint32_t auQuietSince = 0;
static bool es8311Init() {
  bool ok = i2cWrite(ES8311_ADDR, 0x00, 0x1F);            // reset
  delay(20);
  ok &= i2cWrite(ES8311_ADDR, 0x00, 0x00);
  ok &= i2cWrite(ES8311_ADDR, 0x10, 0x1F);                // analog bias
  ok &= i2cWrite(ES8311_ADDR, 0x11, 0x7F);                // reference (VMID) power-up
  ok &= i2cWrite(ES8311_ADDR, 0x00, 0x80);                // power-on, slave mode
  ok &= i2cWrite(ES8311_ADDR, 0x01, 0x3F);                // all clocks on, MCLK from the MCLK pin
  ok &= i2cWrite(ES8311_ADDR, 0x02, 0x00);                // pre-divider 1, pre-multiplier 1 (MCLK = 256 fs)
  ok &= i2cWrite(ES8311_ADDR, 0x03, 0x10);                // ADC oversampling
  ok &= i2cWrite(ES8311_ADDR, 0x04, 0x10);                // DAC oversampling
  ok &= i2cWrite(ES8311_ADDR, 0x05, 0x00);                // ADC and DAC clock dividers 1
  ok &= i2cWrite(ES8311_ADDR, 0x06, 0x03);                // BCLK divider 4
  ok &= i2cWrite(ES8311_ADDR, 0x07, 0x00);                // LRCK divider 256
  ok &= i2cWrite(ES8311_ADDR, 0x08, 0xFF);
  ok &= i2cWrite(ES8311_ADDR, 0x09, 0x0C);                // serial port in: I2S, 16 bit
  ok &= i2cWrite(ES8311_ADDR, 0x0A, 0x0C);                // serial port out: I2S, 16 bit
  ok &= i2cWrite(ES8311_ADDR, 0x0D, 0x01);                // analog circuits on
  ok &= i2cWrite(ES8311_ADDR, 0x0E, 0x02);                // PGA and ADC modulator on
  ok &= i2cWrite(ES8311_ADDR, 0x12, 0x00);                // DAC on
  ok &= i2cWrite(ES8311_ADDR, 0x13, 0x10);                // output driver on
  ok &= i2cWrite(ES8311_ADDR, 0x1C, 0x6A);                // ADC equaliser bypass
  ok &= i2cWrite(ES8311_ADDR, 0x37, 0x08);                // DAC equaliser bypass
  ok &= i2cWrite(ES8311_ADDR, 0x45, 0x00);
  ok &= i2cWrite(ES8311_ADDR, 0x32, SPEAKER_VOLUME);      // DAC volume
  return ok;
}
static void audioTask(void*) {
  static int16_t buf[256 * 2]; uint32_t ph = 0;
  for (;;) {
    if (!auUp) { vTaskDelay(pdMS_TO_TICKS(20)); continue; }
    auBusy = true;
    uint32_t step = (uint32_t)(((uint64_t)auFreq << 32) / AUDIO_FS); int16_t amp = (int16_t)(auVol * 180);   // volume 128 -> 70 % of full scale
    for (int i = 0; i < 256; i++) { int16_t v = step ? ((ph & 0x80000000u) ? -amp : amp) : 0; ph += step; buf[2 * i] = buf[2 * i + 1] = v; }
    size_t wr = 0;
    if (auUp) i2s_write(I2S_NUM_0, buf, sizeof buf, &wr, pdMS_TO_TICKS(100));
    auBusy = false;
  }
}
void audioStart() {
  if (auUp) return;
  i2cBegin();
  i2s_config_t c; memset(&c, 0, sizeof c);
  c.mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX); c.sample_rate = AUDIO_FS; c.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
  c.channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT; c.communication_format = I2S_COMM_FORMAT_STAND_I2S;
  c.dma_buf_count = 4; c.dma_buf_len = 256; c.tx_desc_auto_clear = true; c.mclk_multiple = I2S_MCLK_MULTIPLE_256;
  if (i2s_driver_install(I2S_NUM_0, &c, 0, nullptr) != ESP_OK) return;
  i2s_pin_config_t p; memset(&p, 0, sizeof p);
  p.mck_io_num = PIN_I2S_MCK; p.bck_io_num = PIN_I2S_BCK; p.ws_io_num = PIN_I2S_WS; p.data_out_num = PIN_I2S_DO; p.data_in_num = I2S_PIN_NO_CHANGE;
  i2s_set_pin(I2S_NUM_0, &p);
  auCodecOk = es8311Init();                               // needs MCLK running
  gpio_hold_dis((gpio_num_t)PIN_AMP_EN); pinMode(PIN_AMP_EN, OUTPUT); digitalWrite(PIN_AMP_EN, LOW);
  if (!auTaskOn) { auTaskOn = true; xTaskCreate(audioTask, "audio", 3072, nullptr, 3, nullptr); }
  auQuietSince = 0; auUp = true;
}
void audioStop() {
  pinMode(PIN_AMP_EN, OUTPUT); digitalWrite(PIN_AMP_EN, HIGH);
  if (!auUp) return;
  auUp = false; auFreq = 0;
  for (int i = 0; i < 30 && auBusy; i++) delay(5);        // let the task leave i2s_write
  i2cWrite(ES8311_ADDR, 0x32, 0x00); i2cWrite(ES8311_ADDR, 0x12, 0x02);   // codec power-down: DAC, modulators, analog
  i2cWrite(ES8311_ADDR, 0x0E, 0xFF); i2cWrite(ES8311_ADDR, 0x0D, 0xFC);
  i2s_driver_uninstall(I2S_NUM_0);
}
void audioService() {                                     // from loop(): power the audio path down when it has been quiet
  if (!auUp) return;
  if (auFreq) { auQuietSince = 0; return; }
  if (!auQuietSince) auQuietSince = millis();
  else if (millis() - auQuietSince > AUDIO_IDLE_MS) audioStop();
}
void buzz(uint16_t f, uint8_t vol) {
  if (!f || !vol) { auFreq = 0; return; }
  audioStart(); auVol = vol; auFreq = f;
}
static inline void sndOutOn() {}                          // the codec path starts with the first tone
static inline void sndOutOff() { audioStop(); }
#else
void buzz(uint16_t f, uint8_t vol) {
  if (!f || !vol) { pwmWrite(pwmBZ, 0); return; }
  pwmFreq(pwmBZ, f); pwmWrite(pwmBZ, vol);
}
static inline void audioService() {}
static inline void sndOutOn() { gpio_hold_dis((gpio_num_t)PIN_BUZZ); pwmBegin(pwmBZ); }
static inline void sndOutOff() { pwmEnd(pwmBZ); pinMode(PIN_BUZZ, OUTPUT); digitalWrite(PIN_BUZZ, LOW); }
#endif
bool devMute = false;                                  // console "mute 1|0" (saved): silences jingles and clicks; alarms (looping) still ring
void sndPlay(const Note* s, uint8_t len, bool loop, uint8_t vol) {
  if (!vol || (devMute && !loop)) return;
  snd.seq = s; snd.len = len; snd.idx = 0; snd.loop = loop; snd.active = true; snd.t0 = millis(); snd.vol = vol;
  buzz(s[0].f, vol);
}
void sndStop() { snd.active = false; buzz(0, 0); }
void sndUpdate() {
  if (!snd.active || millis() - snd.t0 < snd.seq[snd.idx].ms) return;
  snd.t0 = millis();
  if (++snd.idx >= snd.len) { if (!snd.loop) { sndStop(); return; } snd.idx = 0; }
  buzz(snd.seq[snd.idx].f, snd.vol);
}
uint8_t ringKind();
#define SFX(x) sfx(x, sizeof(x) / sizeof(Note))
void sfx(const Note* s, uint8_t len) {
  if (!S.clicks || ringKind() || nightNow) return;
  sndPlay(s, len, false, min<uint8_t>(VOL_LEVEL[S.volume], 30));
}
void jingle(const Note* s, uint8_t len) { if (!ringKind() && S.volume) sndPlay(s, len, false, VOL_LEVEL[S.volume]); }   // Volume "Mute" silences jingles too (alarms still ring)
#define JINGLE(x) jingle(x, sizeof(x) / sizeof(Note))

// ═══ Battery fuel gauge ═════════════════════════════════════════════════════
// Li-ion open-circuit-voltage curve (rested cell)
const float OCV_V[] = {3.30f, 3.50f, 3.61f, 3.69f, 3.73f, 3.77f, 3.80f, 3.84f, 3.90f, 3.97f, 4.06f, 4.18f};
const float OCV_P[] = {0, 5, 10, 20, 30, 40, 50, 60, 70, 80, 90, 100};
float socFromV(float v) {
  if (v <= OCV_V[0]) return 0;
  if (v >= OCV_V[11]) return 100;
  for (int i = 1; i < 12; i++)
    if (v < OCV_V[i]) return OCV_P[i - 1] + (OCV_P[i] - OCV_P[i - 1]) * (v - OCV_V[i - 1]) / (OCV_V[i] - OCV_V[i - 1]);
  return 100;
}
float battReadV() {
  // 32 samples, drop the 4 highest and 4 lowest (100k divider is noisy)
  uint16_t s[32];
  for (int i = 0; i < 32; i++) { s[i] = analogReadMilliVolts(PIN_BATT); delayMicroseconds(150); }
  std::sort(s, s + 32);
  uint32_t sum = 0; for (int i = 4; i < 28; i++) sum += s[i];
  return (sum / 24.f) / 1000.f * BATT_DIVIDER;
}
// Battery info that survives power-off (flash): learned rate, usage-model current, 24 h history.
extern uint32_t diagWifiS;
struct BatSave { uint32_t magic; float rate, iAvg; uint8_t hist[48], histN; };
#define BAT_MAGIC 0xBA770001u
void batSaveNow() {
  BatSave b; b.magic = BAT_MAGIC; b.rate = R.rate; b.iAvg = R.iAvg; memcpy(b.hist, R.hist, 48); b.histN = R.histN;
  prefs.putBytes("bat", &b, sizeof b);
}
void batLoad() {                                        // cold boot only: the charge level itself always comes from the live voltage
  BatSave b;
  if (prefs.getBytesLength("bat") == sizeof b) {
    prefs.getBytes("bat", &b, sizeof b);
    if (b.magic == BAT_MAGIC && b.rate >= 0 && b.rate < 50 && b.iAvg >= 0 && b.iAvg < 400 && b.histN <= 48) {
      R.rate = b.rate; R.iAvg = b.iAvg; memcpy(R.hist, b.hist, 48); R.histN = b.histN;
    }
  }
  R.bmAwake = R.awakeS; R.bmLight = R.lightS; R.bmWifi = diagWifiS;
}
// drain in %/h: the usage model (time awake / asleep / on Wi-Fi) is available straight away and does not suffer from the flat
// middle of the Li-ion voltage curve; the long-term voltage-drop rate keeps it honest. Blend both once the latter exists.
float battRate() {
  float m = R.iAvg > 0 ? R.iAvg / BATT_CAPACITY_MAH * 100.f : 0.f;
  if (m > 0 && R.rate > 0.02f) return 0.5f * m + 0.5f * R.rate;
  return m > 0 ? m : R.rate;
}
// rest = screen + Wi-Fi off -> near open-circuit voltage -> trustworthy SoC
void battSample(bool rest) {
  float v = battReadV();
  R.hasBatt = v > 2.8f && v < 4.6f;
  if (!R.hasBatt) return;
  R.vLive = v;
  if (!rest) { if (R.soc < 0) R.soc = socFromV(v + 0.06f); return; }
  uint32_t n = nowS();
  float s = socFromV(v);
  bool was = R.charging;
  if (v > 4.23f || (R.vRest > 0 && v > R.vRest + 0.025f && s > R.soc + 1.5f)) R.charging = true;
  else if (R.charging && R.vRest > 0 && v <= R.vRest && v < 4.17f) R.charging = false;
  R.vRest = v;
  R.soc = (R.soc < 0 || R.charging || was) ? s : R.soc * 0.6f + s * 0.4f;
  if (R.awakeS < R.bmAwake || R.lightS < R.bmLight || diagWifiS < R.bmWifi) { R.bmAwake = R.awakeS; R.bmLight = R.lightS; R.bmWifi = diagWifiS; }   // counters were reset
  else {
    float dA = R.awakeS - R.bmAwake, dL = R.lightS - R.bmLight, dW = diagWifiS - R.bmWifi, tot = dA + dL;
    if (tot >= 120.f) {                                   // average current over this slot, smoothed over roughly 10 slots
      R.bmAwake = R.awakeS; R.bmLight = R.lightS; R.bmWifi = diagWifiS;
      if (!R.charging) { float I = (dA * I_AWAKE_MA + min(dW, dA) * I_WIFI_EXTRA_MA + dL * I_SLEEP_MA) / tot; R.iAvg = R.iAvg <= 0 ? I : R.iAvg * 0.9f + I * 0.1f; }
    }
  }
  if (!R.timeSynced) return;
  // learn drain rate (%/h): anchor until ≥2 % used or 6 h passed
  if (R.charging || !R.anchorEp || R.soc > R.anchorSoc + 3) { R.anchorEp = n; R.anchorSoc = R.soc; }
  else {
    float hrs = (n - R.anchorEp) / 3600.f, drop = R.anchorSoc - R.soc;
    if ((drop >= 2.f && hrs >= 0.5f) || hrs >= 6.f) {
      float inst = max(0.f, drop) / hrs;
      R.rate = (R.rate <= 0) ? inst : R.rate * 0.65f + inst * 0.35f;
      R.anchorEp = n; R.anchorSoc = R.soc;
    }
  }
  if (!R.lastSample || n - R.lastSample >= 1800) {            // 24 h history, 30-min slots
    if (R.histN < 48) R.hist[R.histN++] = (uint8_t)R.soc;
    else { memmove(R.hist, R.hist + 1, 47); R.hist[47] = (uint8_t)R.soc; }
    R.lastSample = n;
    batSaveNow();
  }
}
uint8_t battPct() { return R.soc < 0 ? 0 : (uint8_t)constrain(R.soc, 0.f, 100.f); }
float battAvgMa() { return battRate() * BATT_CAPACITY_MAH / 100.f; }
void battEstimate(char* b, size_t n) {
  if (!R.hasBatt)     { snprintf(b, n, "USB power"); return; }
  if (R.charging)     { snprintf(b, n, "Charging"); return; }
  float rate = battRate();
  if (rate < 0.02f) { snprintf(b, n, "Learning..."); return; }
  float h = max(0.f, R.soc) / rate;
  if (h >= 48)     snprintf(b, n, "~%dd %dh left", (int)(h / 24), (int)fmodf(h, 24));
  else if (h >= 1) snprintf(b, n, "~%dh %02dm left", (int)h, (int)((h - (int)h) * 60));
  else             snprintf(b, n, "<1h left");
}
