// Push-to-talk voice over LoRa on a LilyGO T3-S3 with the MVSR board. One open channel: everyone on the same frequency and spreading factor
// hears everyone. The voice packets are the ones lora-aprs-pager sends (src/pager/), so a pager in "Monitor voice channel" can hear this.
#include <Arduino.h>
#include <SPI.h>
#include <Wire.h>
#include <Preferences.h>
#include <RadioLib.h>
#include <U8g2lib.h>
#include <esp_task_wdt.h>
#include "codec2.h"
#include "pins.h"
#include "audio.h"
#include "button.h"
#include "ui.h"
#include "pager/voicelink.h"
#define VS_SPLIT_AUDIO 1                         // decoding and the speaker on the other core, so the screen never makes the radio miss a packet
#include "pager/voicesession.h"

SET_LOOP_TASK_STACK_SIZE(40 * 1024);             // Codec2 needs far more than the usual 8 KB

static SX1262 radio = new Module(LORA_CS, LORA_DIO1, LORA_RST, LORA_BUSY);
static U8G2_SSD1306_128X64_NONAME_F_HW_I2C oled(U8G2_R0, U8X8_PIN_NONE, OLED_SCL, OLED_SDA);
static Preferences prefs;

struct Settings { char call[12]; double freq; int sf, rate, power, volume, mic, gain; };
static Settings S = {"", 915.0, 7, 3200, 22, 7, 11, 18};

static Button btn;
static UiState ui;
static bool restartSession = false;              // the radio settings changed: leave vsRun and set up again
static bool menuOpen = false, showLast = false, radioOk = false;
static uint32_t menuAt = 0, lastShownAt = 0, drawAt = 0;
static bool lastMenuHold = false, testWanted = false;
static int lastMode = 0;
static char lastFrom[12] = ""; static int lastRssi = 0, lastGot = 0, lastTotal = 0; static uint32_t lastAt = 0;
static int battery = -1; static uint32_t batteryAt = 0;

static const char *speechName() { return S.rate == vl::RATE_2400EC ? "2400 EC" : S.rate == 3200 ? "3200" : S.rate == 1600 ? "1600" : "2400"; }
static void applyVolume() { spkGain = spkGain256((uint8_t)(0xBF + (S.volume - 7) * 8)); }       // 4 dB a step, 7 = unchanged
static void applyGain() { micGain = powf(10.0f, S.gain / 20.0f); }

static void load() {
  prefs.begin("voice", false);
  prefs.getString("call", S.call, sizeof S.call);
  S.freq = prefs.getDouble("freq", S.freq); S.sf = prefs.getInt("sf", S.sf); S.rate = prefs.getInt("rate", S.rate);
  S.power = prefs.getInt("power", S.power); S.volume = prefs.getInt("volume", S.volume); S.mic = prefs.getInt("mic", S.mic); S.gain = prefs.getInt("gain", S.gain);
}
static void save() {
  prefs.putString("call", S.call); prefs.putDouble("freq", S.freq); prefs.putInt("sf", S.sf); prefs.putInt("rate", S.rate);
  prefs.putInt("power", S.power); prefs.putInt("volume", S.volume); prefs.putInt("mic", S.mic); prefs.putInt("gain", S.gain);
}

// ---- serial settings
static bool callOk(const char *c) {
  const int n = strlen(c); if (n < 3 || n > 9) return false;
  bool letter = false, digit = false;
  for (int i = 0; i < n; i++) { if (isalpha((unsigned char)c[i])) letter = true; else if (isdigit((unsigned char)c[i])) digit = true; else if (c[i] != '-') return false; }
  return letter && digit;
}
static bool freqOk(double f) { return (f >= 902.1 && f <= 927.9) || (f >= 420.1 && f <= 449.9); }
static void show() {
  Serial.printf("call %s\nfreq %.3f MHz\nsf %d\nrate %s\npower %d dBm\nvolume %d\nmic %d (MVSR V1.%d)\ngain %d dB\nradio %s\n",
                S.call[0] ? S.call : "(not set)", S.freq, S.sf, speechName(), S.power, S.volume, S.mic, S.mic - 10, S.gain, radioOk ? "ok" : "NOT STARTED");
}
static void command(char *line) {
  char *arg = strchr(line, ' '); if (arg) *arg++ = 0; else arg = line + strlen(line);
  if (!strcmp(line, "show")) { show(); return; }
  if (!strcmp(line, "test")) { testWanted = true; return; }
  bool ok = false;
  if (!strcmp(line, "call")) { for (char *p = arg; *p; p++) *p = toupper((unsigned char)*p); ok = callOk(arg); if (ok) { strncpy(S.call, arg, sizeof S.call - 1); restartSession = true; } }
  else if (!strcmp(line, "freq")) { const double f = atof(arg); ok = freqOk(f); if (ok) { S.freq = f; restartSession = true; } }
  else if (!strcmp(line, "sf")) { const int v = atoi(arg); ok = v >= 5 && v <= 8; if (ok) { S.sf = v; restartSession = true; } }
  else if (!strcmp(line, "rate")) { const int v = !strcasecmp(arg, "2400ec") ? vl::RATE_2400EC : atoi(arg); ok = v == 1600 || v == 2400 || v == 3200 || v == vl::RATE_2400EC; if (ok) { S.rate = v; restartSession = true; } }
  else if (!strcmp(line, "power")) { const int v = atoi(arg); ok = v >= 2 && v <= 22; if (ok) { S.power = v; restartSession = true; } }
  else if (!strcmp(line, "volume")) { const int v = atoi(arg); ok = v >= 1 && v <= 10; if (ok) { S.volume = v; applyVolume(); } }
  else if (!strcmp(line, "mic")) { const int v = atoi(arg); ok = v == 10 || v == 11; if (ok) { S.mic = v; micType = v; } }
  else if (!strcmp(line, "gain")) { const int v = atoi(arg); ok = v >= 0 && v <= 36; if (ok) { S.gain = v; applyGain(); } }
  if (!ok) { Serial.println("commands: show | test | call K1ABC-1 | freq 915.000 | sf 5-8 | rate 1600|2400|2400ec|3200 | power 2-22 | volume 1-10 | mic 10|11 | gain 0-36"); return; }
  const int sf = S.sf, rate = S.rate; vl::fixVoiceParams(S.sf, S.rate);
  if (sf != S.sf || rate != S.rate) Serial.printf("sf %d cannot keep up with that speech rate: now sf %d, rate %s\n", sf, S.sf, speechName());
  save(); show();
}
static void serialPoll() {
  static char line[48]; static int n = 0;
  while (Serial.available()) {
    const char c = Serial.read();
    if (c == '\r' || c == '\n') { if (n) { line[n] = 0; n = 0; command(line); } }
    else if (n < (int)sizeof line - 1) line[n++] = c;
  }
}

// ---- button and settings menu
static void changeRow() {
  if (ui.menuRow == 0) { S.volume = S.volume >= 10 ? 1 : S.volume + 1; applyVolume(); }
  else if (ui.menuRow == 1) {
    S.rate = S.rate == 3200 ? 2400 : S.rate == 2400 ? vl::RATE_2400EC : S.rate == vl::RATE_2400EC ? 1600 : 3200;
    vl::fixVoiceParams(S.sf, S.rate); vsMode = vl::modeFromRate(S.rate); vsSf = S.sf;
  } else if (ui.menuRow == 2) {
    static const int P[] = {2, 5, 10, 14, 17, 20, 22}; int i = 0; while (i < 7 && P[i] <= S.power) i++; S.power = P[i % 7];
    vsDbm = S.power; radio.setOutputPower(S.power);
  } else if (ui.menuRow == 3) { testWanted = true; menuOpen = false; }
  else { menuOpen = false; }
  save();
}
static void buttonPoll() {
  const uint32_t now = millis();
  const Button::Event e = btn.poll(digitalRead(PIN_BUTTON) == LOW, now);
  if (menuOpen) {
    if (e == Button::TAP) { ui.menuRow = (ui.menuRow + 1) % MENU_ROWS; menuAt = now; }
    else if (e == Button::DOUBLE_TAP) { ui.menuRow = (ui.menuRow + 2) % MENU_ROWS; menuAt = now; }       // two quick taps are two steps
    else if (e == Button::HOLD_START) { changeRow(); menuAt = now; lastMenuHold = true; }
    if (now - menuAt > 15000) menuOpen = false;
  } else if (e == Button::DOUBLE_TAP) { menuOpen = true; menuAt = now; ui.menuRow = 0; showLast = false; }
  else if (e == Button::TAP) { showLast = !showLast; lastShownAt = now; }
  if (!btn.holding) lastMenuHold = false;
  if (showLast && now - lastShownAt > 8000) showLast = false;
}
// Held to talk: only outside the menu, and not the same press that just left it.
static bool talkHeld() { buttonPoll(); return btn.holding && !menuOpen && !lastMenuHold && S.call[0]; }

// ---- screen
static void draw() {
  const uint32_t now = millis();
  if (now - drawAt < 200) return;
  drawAt = now;
  if (!batteryAt || now - batteryAt > 10000) {
    batteryAt = now; const int mv = analogReadMilliVolts(PIN_BATTERY) * 2;
    battery = mv < 2500 ? -1 : constrain((mv - 3300) * 100 / 850, 0, 100);
  }
  strncpy(ui.me, S.call, sizeof ui.me - 1); ui.freq = S.freq; ui.sf = S.sf; ui.speech = speechName(); ui.battery = battery; ui.volume = S.volume; ui.power = S.power;
  ui.note = !radioOk ? "RADIO NOT STARTED" : (vsUi.noteUntil && (int32_t)(vsUi.noteUntil - now) > 0) ? vsUi.note : nullptr;
  ui.nbars = 0;
  if (vsUi.mode == 1 || vsUi.mode == 2) for (int i = vsUi.traceN > 40 ? vsUi.traceN - 40 : 0; i < vsUi.traceN; i++)
    ui.bars[ui.nbars++] = vsUi.traceMic ? vsUi.trace[i] : constrain((vsUi.trace[i] + 125) * 100 / 90, 0, 100);
  if (vsUi.mode == 1) { ui.screen = SC_TALK; ui.talkSec = vsUi.talkedMs / 1000; }
  else if (vsUi.mode == 2) { ui.screen = SC_RX; strncpy(ui.peer, vsUi.peerCallOk ? vsUi.peerCall : "", sizeof ui.peer - 1); ui.rssi = (int)lroundf(vsUi.rssi); ui.snr = vsUi.snr; }
  else if (menuOpen) ui.screen = SC_MENU;
  else if (showLast) { ui.screen = SC_LAST; strncpy(ui.lastFrom, lastFrom, sizeof ui.lastFrom - 1); ui.lastAge = (now - lastAt) / 1000; ui.lastRssi = lastRssi; ui.lastGot = lastGot; ui.lastTotal = lastTotal; }
  else ui.screen = S.call[0] ? SC_IDLE : SC_NOCALL;
  uiDraw(oled.getU8g2(), ui);
  oled.sendBuffer();
}
// Records 3 s, puts it through Codec2 at the chosen rate as a transmission would, and plays it back. The radio is not used.
static void testScreen(const char *what) { ui.screen = SC_TEST; ui.note = what; uiDraw(oled.getU8g2(), ui); oled.sendBuffer(); }
static void micTest() {
  const int N = 24000;                           // 3 s at 8 kHz
  int16_t *in = (int16_t *)ps_calloc(N + 512, 2), *out = (int16_t *)ps_calloc(2 * N + 2048, 2);
  if (!in || !out) { free(in); free(out); return; }
  testScreen("speak now");
  vsFirInit(); memset(vsDecHist, 0, sizeof vsDecHist); vsDecPhase = 0; vsTxGain = 1.0f;
  int n = 0, peak = 0; int16_t blk[256];
  if (micOn()) {
    while (n < N && micRead(blk)) { feedLoopWDT(); n += vsDecimate(blk, 256, in + n); }
    micOff();
  }
  for (int i = 0; i < n; i++) peak = max(peak, abs(in[i]));
  Serial.printf("mic test: %d samples, peak %d of 32767\n", n, peak);
  if (n < N) { testScreen("mic failed"); delay(2000); }
  else {
    testScreen("playing");
    const int mode = vl::modeFromRate(S.rate), spf = vl::frameSamples(mode);
    CODEC2 *c = codec2_create(mode == vl::MODE_3200 ? CODEC2_MODE_3200 : mode == vl::MODE_1600 ? CODEC2_MODE_1600 : CODEC2_MODE_2400);
    if (c) {
      uint8_t bits[8]; int16_t pcm[320]; int m = 0; memset(vsUpHist, 0, sizeof vsUpHist);
      for (int i = 0; i + spf <= N; i += spf) { feedLoopWDT(); codec2_encode(c, bits, in + i); codec2_decode(c, pcm, bits); vsUpsample(pcm, spf, out + m); m += 2 * spf; }
      codec2_destroy(c);
      static int none = 0; spkPlaySamples(none, out, m);
    }
  }
  free(in); free(out); drawAt = 0;
}

// Called often from inside the voice session.
static void service() {
  feedLoopWDT();
  serialPoll(); buttonPoll();
  if (vsUi.mode != lastMode) {
    if (lastMode == 2 && vsUi.rxGot > 0) {       // a transmission just ended: keep it for the "last heard" screen
      strncpy(lastFrom, vsUi.peerCallOk ? vsUi.peerCall : "unknown", sizeof lastFrom - 1);
      lastRssi = (int)lroundf(vsUi.rssi); lastGot = vsUi.rxGot; lastTotal = vsUi.rxTotal; lastAt = millis(); showLast = true; lastShownAt = millis();
    }
    lastMode = vsUi.mode; drawAt = 0;
  }
  if (testWanted && vsUi.mode == 0 && !vsReceiving && !btn.down) { testWanted = false; micTest(); radio.startReceive(); }
  draw();
}

// ---- the hooks the voice session calls
static bool hwSpeak(bool (*next)(SpkSend &)) { static int none = 0; return spkPlayStream(none, next); }
static bool hwSessionOn() { return !restartSession; }
static bool hwEnd() { return false; }
static bool hwSend(const uint8_t *d, int n) { return radio.transmit((uint8_t *)d, n) == RADIOLIB_ERR_NONE; }
static bool hwSendStart(const uint8_t *d, int n) { return radio.startTransmit((uint8_t *)d, n) == RADIOLIB_ERR_NONE; }
static void hwHeard() {}
static bool hwPeerHeard() { return true; }
static void hwBye(const char *) {}
static const VsHw HW = {micOn, micOff, micRead, hwSpeak, talkHeld, service, hwSessionOn, hwEnd, hwSend, hwSendStart, hwHeard, hwPeerHeard, hwBye, nullptr};

static bool radioStart() {
  if (radio.begin(S.freq, 125.0, S.sf, 5, 0x12, S.power, 8, LORA_TCXO_VOLTS) != RADIOLIB_ERR_NONE) return false;
  radio.setDio2AsRfSwitch(true); radio.setCurrentLimit(140.0);
  return true;
}

void setup() {
  Serial.begin(115200); Serial.setTxTimeoutMs(0);
  pinMode(PIN_BUTTON, INPUT_PULLUP);
  pinMode(SPK_SD, OUTPUT); digitalWrite(SPK_SD, LOW);
  vsRingP = (int16_t (*)[8192])psTable(sizeof(int16_t) * 8192);
  load(); micType = S.mic; applyVolume(); applyGain();
  oled.setBusClock(700000); oled.begin();
  SPI.begin(LORA_SCK, LORA_MISO, LORA_MOSI, LORA_CS);
  vsDump = false;
  enableLoopWDT();
}

void loop() {
  restartSession = false;
  radioOk = radioStart();
  if (!radioOk) { drawAt = 0; while (!restartSession) { service(); delay(20); if (millis() % 5000 < 25) break; } return; }        // try again every few seconds
  vsOpen = true;
  vsRun(&radio, HW, S.call, "", vl::modeFromRate(S.rate), S.sf, S.power, 1.0f, false, true);
}
