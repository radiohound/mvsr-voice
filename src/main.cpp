// Push-to-talk voice over LoRa on a LilyGO T3-S3 with the MVSR board. One open channel: everyone on the same frequency and spreading factor
// hears everyone. The voice packets are the ones lora-aprs-pager sends (src/pager/), so a pager in "Monitor voice channel" can hear this.
#include <Arduino.h>
#include <SPI.h>
#include <Wire.h>
#include <WiFi.h>
#include <Preferences.h>
#include <RadioLib.h>
#include <U8g2lib.h>
#include <esp_task_wdt.h>
#include "codec2.h"
#include "pins.h"
#include "audio.h"
#include "settings.h"
#include "button.h"
#include "ui.h"
#include "sleep.h"
#include "duty.h"
#include "pager/voicelink.h"
#define VS_SPLIT_AUDIO 1                         // decoding and the speaker on the other core, so the screen never makes the radio miss a packet
#include "pager/voicesession.h"

SET_LOOP_TASK_STACK_SIZE(40 * 1024);             // Codec2 needs far more than the usual 8 KB

static SX1262 radio = new Module(LORA_CS, LORA_DIO1, LORA_RST, LORA_BUSY);
static U8G2_SSD1306_128X64_NONAME_F_HW_I2C oled(U8G2_R0, U8X8_PIN_NONE, OLED_SCL, OLED_SDA);
static Preferences prefs;
extern const uint8_t speechStart[] asm("_binary_src_speech_pcm_start");
extern const uint8_t speechEnd[] asm("_binary_src_speech_pcm_end");

static Settings S = DEFAULTS;

static Button btn;
static UiState ui;
static bool restartSession = false;              // the radio settings changed: leave vsRun and set up again
static bool menuOpen = false, showLast = false, radioOk = false;
static uint32_t menuAt = 0, lastShownAt = 0, drawAt = 0;
static bool lastMenuHold = false, testWanted = false, setupWanted = false, sayWanted = false, loopWanted = false;
static int lastMode = 0;
static char lastFrom[12] = ""; static int lastRssi = 0, lastGot = 0, lastTotal = 0; static uint32_t lastAt = 0;
static int battery = -1; static uint32_t batteryAt = 0;

static void applyVolume() { spkGain = spkGain256((uint8_t)(0xBF + (S.volume - 7) * 8)); }       // 4 dB a step, 7 = unchanged
static void applyGain() { micGain = powf(10.0f, S.gain / 20.0f); }
static void applyParrot();
static void applyAll() { vl::airBw = bwOf(S); micType = S.mic; applyVolume(); applyGain(); applyParrot(); }       // frequency, SF, rate and power are taken when the session starts

static bool showEcho = false; static uint32_t echoAt = 0;
static bool rxDuty = false;                // it is in bursts now
static uint32_t falseWakes = 0;

static void load() {
  prefs.begin("voice", false);
  prefs.getString("call", S.call, sizeof S.call);
  S.freq = prefs.getDouble("freq", S.freq); S.sf = prefs.getInt("sf", S.sf); S.rate = prefs.getInt("rate", S.rate);
  S.power = prefs.getInt("power", S.power); S.volume = prefs.getInt("volume", S.volume); S.mic = prefs.getInt("mic", S.mic); S.gain = prefs.getInt("gain", S.gain); S.parrot = prefs.getInt("parrot", S.parrot); S.unlicensed = prefs.getInt("unlicensed", S.unlicensed); S.beep = prefs.getInt("beep", S.beep); S.blank = prefs.getInt("blank", S.blank);
}
static void save() {
  prefs.putString("call", S.call); prefs.putDouble("freq", S.freq); prefs.putInt("sf", S.sf); prefs.putInt("rate", S.rate);
  prefs.putInt("power", S.power); prefs.putInt("volume", S.volume); prefs.putInt("mic", S.mic); prefs.putInt("gain", S.gain); prefs.putInt("parrot", S.parrot); prefs.putInt("unlicensed", S.unlicensed); prefs.putInt("beep", S.beep); prefs.putInt("blank", S.blank);
}

// ---- serial settings
static void show() {
  Serial.printf("call %s\nfreq %.3f MHz\nsf %d\nrate %s\npower %d dBm\nvolume %d\nmic %d (MVSR V1.%d)\ngain %d dB\nparrot %s\nmode %s\nradio %s\n",
                S.call[0] ? S.call : "(not set)", S.freq, sfOf(S), rateName(S.rate), S.power, S.volume, S.mic, S.mic - 10, S.gain, S.parrot ? "on" : "off", S.unlicensed ? "unlicensed, 500 kHz SF9" : "amateur, 125 kHz", radioOk ? "ok" : "off (setup open, or it did not start)");
}
static void command(char *line) {
  char *arg = strchr(line, ' '); if (arg) *arg++ = 0; else arg = line + strlen(line);
  if (!strcmp(line, "show")) { show(); Serial.printf("up %lu s, cpu %lu MHz, last restart reason %d, phones joined %d\nasleep %lu s in %lu naps, woken by the radio %lu, by the button %lu, by USB %lu, false starts %lu\n", millis() / 1000, (unsigned long)getCpuFrequencyMhz(), (int)esp_reset_reason(), WiFi.getMode() == WIFI_AP ? WiFi.softAPgetStationNum() : 0, (unsigned long)(sleptMs / 1000), (unsigned long)naps, (unsigned long)radioWakes, (unsigned long)buttonWakes, (unsigned long)usbWakes, (unsigned long)falseWakes); return; }
  if (!strcmp(line, "test")) { testWanted = true; return; }
  if (!strcmp(line, "say")) { sayWanted = true; return; }
  if (!strcmp(line, "loop")) { loopWanted = true; return; }
  if (!strcmp(line, "setup")) { setupWanted = restartSession = true; return; }
  const Settings before = S;
  if (!settingSet(S, line, arg)) { Serial.println("commands: show | setup | test | say | call K1ABC-1 | freq 915.000 | sf 5-8 | rate 1600|2400|2400ec|3200 | power 2-22 | volume 1-10 | mic 10|11 | gain 0-36 | parrot 0|1 | unlicensed 0|1 | beep 0|1 | blank 0|1"); return; }
  if (*settingsClash(S)) { Serial.println(settingsClash(S)); S = before; return; }
  vl::airBw = bwOf(S);
  const int sf = S.sf, rate = S.rate; vl::fixVoiceParams(S.sf, S.rate);
  if (sf != S.sf || rate != S.rate) Serial.printf("sf %d cannot keep up with that speech rate: now sf %d, rate %s\n", sf, S.sf, rateName(S.rate));
  applyAll(); if (strcmp(line, "volume") && strcmp(line, "gain") && strcmp(line, "mic") && strcmp(line, "parrot") && strcmp(line, "beep") && strcmp(line, "blank")) restartSession = true;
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

// ---- processor speed: 80 MHz while waiting, to save battery; 240 MHz for anything with speech or Wi-Fi. At 80 the SPI, I2C, I2S and USB clocks are unchanged.
static const uint32_t CPU_FAST = 240, CPU_IDLE = 80, CPU_HOLD_MS = 2000;
static uint32_t busyAt = 0;
static void cpuFast() { busyAt = millis(); if (getCpuFrequencyMhz() != CPU_FAST) setCpuFrequencyMhz(CPU_FAST); }
static void cpuIdle() { if (millis() - busyAt >= CPU_HOLD_MS && getCpuFrequencyMhz() != CPU_IDLE) setCpuFrequencyMhz(CPU_IDLE); }

// ---- button and settings menu
static const uint32_t BLANK_MS = 60000, ARRIVAL_BUZZ_MS = 150;
static uint32_t activeAt = 0, buzzOffAt = 0;     // last time something happened (the screen's timer); when the arrival buzz ends
static bool screenOff = false, wakePress = false;     // wakePress: this press only woke the screen (a hold still talks)
// The motor: once for a tap or a hold, twice for a double tap. Over before the microphone starts (the announcement goes out first).
static void buzz(int times) {
  for (int i = 0; i < times; i++) { if (i) delay(70); digitalWrite(PIN_VIBRATE, HIGH); delay(35); digitalWrite(PIN_VIBRATE, LOW); }
}
static void changeRow() {
  if (ui.menuRow == 0) { S.volume = S.volume >= 10 ? 1 : S.volume + 1; applyVolume(); }
  else if (ui.menuRow == 1) {
    S.rate = S.rate == 3200 ? 2400 : S.rate == 2400 ? vl::RATE_2400EC : S.rate == vl::RATE_2400EC ? 1600 : 3200;
    vl::fixVoiceParams(S.sf, S.rate); vsMode = vl::modeFromRate(S.rate); vsSf = sfOf(S);
  } else if (ui.menuRow == 2) {
    static const int P[] = {2, 5, 10, 14, 17, 20, 22}; int i = 0; while (i < 7 && P[i] <= S.power) i++; S.power = P[i % 7];
    vsDbm = S.power; radio.setOutputPower(S.power);
  } else if (ui.menuRow == 3) { testWanted = true; menuOpen = false; }
  else if (ui.menuRow == 4) { setupWanted = restartSession = true; menuOpen = false; }
  else if (ui.menuRow == 5) { sayWanted = true; menuOpen = false; }
  else if (ui.menuRow == 6) { S.parrot = !S.parrot; applyParrot(); }
  else { menuOpen = false; }
  save();
}
static void buttonPoll() {
  const uint32_t now = millis();
  const bool pressed = digitalRead(PIN_BUTTON) == LOW;
  if (pressed) cpuFast();                       // before a hold starts the microphone
  if (pressed) { if (screenOff) { wakePress = true; screenOff = false; oled.setPowerSave(0); drawAt = 0; } activeAt = now; }
  const Button::Event e = btn.poll(pressed, now);
  if (e != Button::NONE) buzz(e == Button::DOUBLE_TAP ? 2 : 1);
  if (wakePress && e != Button::NONE) { wakePress = false; if (e != Button::HOLD_START) return; }
  if (menuOpen) {
    if (e == Button::TAP) { ui.menuRow = (ui.menuRow + 1) % MENU_ROWS; menuAt = now; }
    else if (e == Button::DOUBLE_TAP) { ui.menuRow = (ui.menuRow + 2) % MENU_ROWS; menuAt = now; }       // two quick taps are two steps
    else if (e == Button::HOLD_START) { changeRow(); menuAt = now; lastMenuHold = true; }
    if (now - menuAt > 15000) menuOpen = false;
  } else if (e == Button::DOUBLE_TAP) { menuOpen = true; menuAt = now; ui.menuRow = 0; showLast = showEcho = false; }
  else if (e == Button::TAP) { if (showEcho) showEcho = false; else { showLast = !showLast; lastShownAt = now; } }
  if (!btn.holding) lastMenuHold = false;
  if (showLast && now - lastShownAt > 8000) showLast = false;
  if (showEcho && (now - echoAt > 30000 || btn.holding)) showEcho = false;
}
// Held to talk: only outside the menu, and not the same press that just left it.
static bool talkHeld() { buttonPoll(); return btn.holding && !menuOpen && !lastMenuHold && txReady(S); }

// ---- screen
static void draw() {
  const uint32_t now = millis();
  if (now - drawAt < 200) return;
  drawAt = now;
  if (vsUi.mode != 0 || menuOpen || !txReady(S) || !S.blank) activeAt = now;
  const bool off = now - activeAt >= BLANK_MS;
  if (off != screenOff) { screenOff = off; oled.setPowerSave(off); }
  if (off) return;
  if (!batteryAt || now - batteryAt > 10000) {
    batteryAt = now; const int mv = analogReadMilliVolts(PIN_BATTERY) * 2;
    battery = mv < 2500 ? -1 : constrain((mv - 3300) * 100 / 850, 0, 100);
  }
  strncpy(ui.me, S.call, sizeof ui.me - 1); ui.freq = S.freq; ui.sf = sfOf(S); ui.unlicensed = S.unlicensed; ui.speech = rateName(S.rate); ui.battery = battery; ui.volume = S.volume; ui.power = S.power; ui.parrot = S.parrot;
  ui.note = !radioOk ? "RADIO NOT STARTED" : (vsUi.noteUntil && (int32_t)(vsUi.noteUntil - now) > 0) ? vsUi.note : nullptr;
  ui.nbars = 0;
  if (vsUi.mode == 1 || vsUi.mode == 2) for (int i = vsUi.traceN > 40 ? vsUi.traceN - 40 : 0; i < vsUi.traceN; i++)
    ui.bars[ui.nbars++] = vsUi.traceMic ? vsUi.trace[i] : constrain((vsUi.trace[i] + 125) * 100 / 90, 0, 100);
  if (vsUi.mode == 1) { ui.screen = SC_TALK; ui.talkSec = vsUi.talkedMs / 1000; }
  else if (vsUi.mode == 2) { ui.screen = SC_RX; strncpy(ui.peer, vsUi.peerCallOk ? vsUi.peerCall : "", sizeof ui.peer - 1); ui.rssi = (int)lroundf(vsUi.rssi); ui.snr = vsUi.snr; }
  else if (menuOpen && vsUi.mode != 3) ui.screen = SC_MENU;
  else if (showEcho) { ui.screen = SC_ECHO; ui.lastAge = (now - echoAt) / 1000; }
  else if (vsUi.mode == 3 || (vsParrot && !showLast)) { ui.screen = SC_PARROT; ui.echoing = vsUi.mode == 3; ui.echoed = vsEchoed; strncpy(ui.lastFrom, lastFrom, sizeof ui.lastFrom - 1); ui.lastRssi = lastRssi; }
  else if (showLast) { ui.screen = SC_LAST; strncpy(ui.lastFrom, lastFrom, sizeof ui.lastFrom - 1); ui.lastAge = (now - lastAt) / 1000; ui.lastRssi = lastRssi; ui.lastGot = lastGot; ui.lastTotal = lastTotal; }
  else ui.screen = txReady(S) ? SC_IDLE : SC_NOCALL;
  uiDraw(oled.getU8g2(), ui);
  oled.sendBuffer();
}
// Records 3 s, puts it through Codec2 at the chosen rate as a transmission would, and plays it back. The radio is not used.
// Two soft rising notes: the other station has finished, the channel is yours. Made here, so it costs no airtime.
static void endTone() {
  static std::vector<int16_t> s; static int none = 0;
  if (s.empty()) { makeTone({880, 110}, 7000, s); makeTone({1319, 160}, 7000, s); }
  spkPlaySamples(none, s.data(), s.size());
}
static void wake() { activeAt = millis(); if (screenOff) { screenOff = false; oled.setPowerSave(0); } }
static void testScreen(const char *what) { wake(); ui.screen = SC_TEST; ui.note = what; uiDraw(oled.getU8g2(), ui); oled.sendBuffer(); }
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
    int clipped = 0; for (int i = 0; i < N; i++) if (abs(in[i]) >= 32700) clipped++;
    Serial.printf("mic test: %d clipped samples\n", clipped);
    testScreen("plain");                         // first the recording itself, then the same through Codec2: what is heard only in the second is the codec
    {
      memset(vsUpHist, 0, sizeof vsUpHist); int m = 0;
      for (int i = 0; i + 160 <= N; i += 160) { feedLoopWDT(); vsUpsample(in + i, 160, out + m); m += 320; }
      const float boost = min(16.0f, 20000.0f / max(1, peak));
      for (int i = 0; i < m; i++) out[i] = (int16_t)constrain((int)(out[i] * boost), -32768, 32767);
      static int none = 0; spkPlaySamples(none, out, m);
    }
    delay(400); testScreen("Codec2");
    const int mode = vl::modeFromRate(S.rate), spf = vl::frameSamples(mode);
    CODEC2 *c = codec2_create(mode == vl::MODE_3200 ? CODEC2_MODE_3200 : mode == vl::MODE_1600 ? CODEC2_MODE_1600 : CODEC2_MODE_2400);
    if (c) {
      uint8_t bits[8]; int16_t pcm[320]; int m = 0; memset(vsUpHist, 0, sizeof vsUpHist);
      for (int i = 0; i + spf <= N; i += spf) { feedLoopWDT(); codec2_encode(c, bits, in + i); codec2_decode(c, pcm, bits); vsUpsample(pcm, spf, out + m); m += 2 * spf; }
      codec2_destroy(c);
      int top = 1; for (int i = 0; i < m; i++) top = max(top, abs(out[i]));          // a quiet recording is brought up to a level that can be heard
      const float boost = min(16.0f, 20000.0f / top);
      for (int i = 0; i < m; i++) out[i] = (int16_t)(out[i] * boost);
      static int none = 0; const bool ok = spkPlaySamples(none, out, m);
      Serial.printf("mic test: decoded peak %d, boosted %.1f times, playback %s\n", top, boost, ok ? "done" : "FAILED");
    }
  }
  free(in); free(out); drawAt = 0;
}

// Self test (serial "loop"): the speaker plays 1 kHz while the microphone listens. For each way of reading the microphone, the strength of
// 1 kHz in quiet and with the tone: a working microphone hears the tone many times louder than the quiet.
static float toneLevel(const int16_t *x, int n) {                                 // Goertzel: the amplitude of 1 kHz in 16 kHz samples
  const float k = 2.0f * cosf(2.0f * PI * 1000.0f / 16000.0f); float a = 0, b = 0;
  for (int i = 0; i < n; i++) { const float c = x[i] + k * a - b; b = a; a = c; }
  return 2.0f * sqrtf(a * a + b * b - k * a * b) / n;
}
static void loopTest() {
  static const struct { int type; bool right; const char *name; } WAY[] = {{11, false, "V1.1 PDM left"}, {11, true, "V1.1 PDM right"}, {10, false, "V1.0 I2S"}};
  static int16_t tone[512], mic[256]; static int none = 0;
  for (int i = 0; i < 256; i++) tone[2 * i] = tone[2 * i + 1] = (int16_t)(8000.0f * sinf(2.0f * PI * i / 16.0f));
  const int oldType = micType; const float oldGain = micGain; micGain = 1.0f;
  for (const auto &w : WAY) {
    micType = w.type; micRight = w.right; micDc = 0;
    if (!micOn()) { Serial.printf("loop %s: did not start\n", w.name); continue; }
    float level[2] = {0, 0}, rms[2] = {0, 0};
    for (int playing = 0; playing < 2; playing++) {
      if (playing && !spkBegin(none)) break;
      for (int blk = 0; blk < 30; blk++) {
        feedLoopWDT();
        if (playing) spkWriteBytes(tone, sizeof tone);
        if (!micRead(mic)) break;
        if (blk >= 10) { level[playing] += toneLevel(mic, 256) / 20; float s = 0; for (int i = 0; i < 256; i++) s += (float)mic[i] * mic[i]; rms[playing] += sqrtf(s / 256) / 20; }
      }
      if (playing) spkEnd(none, true);
    }
    micOff();
    Serial.printf("loop %s: 1 kHz quiet %.0f, with tone %.0f; all sound quiet %.0f, with tone %.0f\n", w.name, level[0], level[1], rms[0], rms[1]);
  }
  micType = oldType; micRight = false; micGain = oldGain;
}

// The radio listens in short bursts only while the processor sleeps (duty.h).
static void dutyStart() {
  const RxDutyPlan p = dutyPlan(sfOf(S), bwOf(S));
  if (p.usable) rxDuty = radio.startReceiveDutyCycle(p.wakeUs, p.sleepUs, RADIOLIB_IRQ_RX_DEFAULT_FLAGS,
                                                     (1UL << RADIOLIB_IRQ_RX_DONE) | (1UL << RADIOLIB_IRQ_TIMEOUT) | (1UL << RADIOLIB_IRQ_HEADER_ERR)) == RADIOLIB_ERR_NONE;
}
static void dutyStop() { if (rxDuty) { rxDuty = false; radio.startReceive(); } }
// One sleep with the radio in bursts. True when a packet is waiting. A false start (noise taken for a preamble) leaves the radio idle: it is
// started again here, and nothing is read, as the buffer still holds the packet before.
static bool dutyNap() {
  dutyStart();
  if (!nap()) return false;
  if (!rxDuty || (radio.getIrqFlags() & RADIOLIB_SX126X_IRQ_RX_DONE)) return true;
  falseWakes++; dutyStop();
  return false;
}

// Called often from inside the voice session.
static void service() {
  feedLoopWDT();
  if (rxDuty && !vsFlag) dutyStop();       // awake again (a packet that woke us has been read by now): listen all the time
  serialPoll(); buttonPoll();
  if (buzzOffAt && (int32_t)(millis() - buzzOffAt) >= 0) { buzzOffAt = 0; digitalWrite(PIN_VIBRATE, LOW); }
  if (vsUi.mode != lastMode) {
    activeAt = millis();
    const bool ended = lastMode == 2 && vsUi.rxGot > 0;
    if (vsUi.mode == 2 && !vsParrot) { digitalWrite(PIN_VIBRATE, HIGH); buzzOffAt = millis() + ARRIVAL_BUZZ_MS; }      // not waited for: packets are arriving
    if (lastMode == 2 && vsUi.rxGot > 0) {       // a transmission just ended: keep it for the "last heard" screen
      strncpy(lastFrom, vsUi.peerCallOk ? vsUi.peerCall : "unknown", sizeof lastFrom - 1);
      lastRssi = (int)lroundf(vsUi.rssi); lastGot = vsUi.rxGot; lastTotal = vsUi.rxTotal; lastAt = millis(); showLast = !vsParrot; lastShownAt = millis();
      if (vsRxEcho && vsSentPackets > 0) {       // our own words coming back from a parrot
        showEcho = true; showLast = false; echoAt = millis(); ui.echoGot = vsUi.rxGot; ui.echoSent = vsSentPackets; ui.echoMine = lastRssi; ui.echoTheirs = vsUi.haveSig ? vsUi.sigRssi : 0;
        Serial.printf("echo: %d of %d packets, heard here %d dBm, the parrot heard us %d dBm\n", ui.echoGot, ui.echoSent, ui.echoMine, ui.echoTheirs);
      }
    }
    lastMode = vsUi.mode; drawAt = 0;
    if (ended && S.beep && !vsParrot) { draw(); endTone(); }
  }
  if (vsUi.mode != 0 || vsReceiving || testWanted || sayWanted || loopWanted) cpuFast();
  if (testWanted && vsUi.mode == 0 && !vsReceiving && !btn.down) { testWanted = false; micTest(); radio.startReceive(); }
  if (sayWanted && vsUi.mode == 0 && !vsReceiving && !btn.down) {
    sayWanted = false; static int none = 0;
    wake(); ui.screen = SC_TEST; ui.note = "playing"; ui.speaker = true; uiDraw(oled.getU8g2(), ui); oled.sendBuffer(); ui.speaker = false;
    const bool ok = spkPlaySamples(none, (const int16_t *)speechStart, (size_t)(speechEnd - speechStart) / 2);
    Serial.printf("speaker test: %s\n", ok ? "played" : "FAILED"); drawAt = 0; radio.startReceive();
  }
  if (loopWanted && vsUi.mode == 0 && !vsReceiving) { loopWanted = false; loopTest(); radio.startReceive(); }
  draw();
  if (vsUi.mode == 0 && !vsReceiving && !btn.down) cpuIdle();
  // Asleep only with the screen off and nothing under way.
  if (screenOff && radioOk && !menuOpen && vsUi.mode == 0 && !vsReceiving && !vsFlag && !btn.down && digitalRead(PIN_BUTTON) == HIGH
      && !buzzOffAt && !restartSession && !testWanted && !sayWanted && !loopWanted && getCpuFrequencyMhz() == CPU_IDLE && mayNap() && dutyNap()) vsFlag = true;
  if (usbNew) { usbNew = false; wake(); drawAt = 0; }            // plugged in: show that it is alive
}

static void applyParrot() { vsParrot = S.parrot && txReady(S); }

#include "setup.h"

// ---- the hooks the voice session calls
static bool hwSpeak(bool (*next)(SpkSend &)) { static int none = 0; return spkPlayStream(none, next); }
static bool hwSessionOn() { return !restartSession; }
static bool hwEnd() { return false; }
// Preambles (duty.h): the radio is left set to the long one, because a receiver must expect at least as long a preamble as the sender uses (set to
// 8, it caught only about a quarter of the long ones). The announcement is sent long, so that it wakes a sleeping unit; everything else with 8.
static int wakePre = 64;
static bool hwSend(const uint8_t *d, int n) {
  vl::Kind kind; int mode; uint16_t seq;
  const bool cfg = vl::getHeader((uint8_t *)d, n, kind, mode, seq) && kind == vl::K_CFG;
  radio.setPreambleLength(cfg ? wakePre : DUTY_NORMAL_PREAMBLE);
  const bool ok = radio.transmit((uint8_t *)d, n) == RADIOLIB_ERR_NONE;
  radio.setPreambleLength(wakePre);
  return ok;
}
// Only used for the speech packets; every transmission ends with a blocking send, which puts the long setting back.
static bool hwSendStart(const uint8_t *d, int n) { radio.setPreambleLength(DUTY_NORMAL_PREAMBLE); return radio.startTransmit((uint8_t *)d, n) == RADIOLIB_ERR_NONE; }
static void hwHeard() {}
static bool hwPeerHeard() { return true; }
static void hwBye(const char *) {}
static const VsHw HW = {micOn, micOff, micRead, hwSpeak, talkHeld, service, hwSessionOn, hwEnd, hwSend, hwSendStart, hwHeard, hwPeerHeard, hwBye, nullptr};

static bool radioStart() {
  wakePre = wakePreamble(sfOf(S), bwOf(S));
  if (radio.begin(S.freq, bwOf(S), sfOf(S), 5, 0x12, S.power, wakePre, LORA_TCXO_VOLTS) != RADIOLIB_ERR_NONE) return false;
  rxDuty = false;
  radio.setDio2AsRfSwitch(true); radio.setCurrentLimit(140.0);
  return true;
}

void setup() {
  Serial.begin(115200); Serial.setTxTimeoutMs(0);
  pinMode(PIN_BUTTON, INPUT_PULLUP);
  pinMode(SPK_SD, OUTPUT); digitalWrite(SPK_SD, LOW);
  pinMode(PIN_VIBRATE, OUTPUT); digitalWrite(PIN_VIBRATE, LOW);
  vsRingP = (int16_t (*)[8192])psTable(sizeof(int16_t) * 8192);
  load(); applyAll(); setupWanted = !txReady(S);
  oled.setBusClock(700000); oled.begin();
  sleepPins();
  SPI.begin(LORA_SCK, LORA_MISO, LORA_MOSI, LORA_CS);
  vsDump = false;
  enableLoopWDT();
}

void loop() {
  restartSession = false;
  if (setupWanted) { setupWanted = false; if (radioOk) radio.standby(); radioOk = false; cpuFast(); runSetup(); btn = Button(); if (digitalRead(PIN_BUTTON) == LOW) { btn.raw = btn.down = btn.holding = true; lastMenuHold = true; } restartSession = false; drawAt = 0; }     // the hold that closed setup does not transmit
  lastMode = 0;
  radioOk = radioStart();
  if (!radioOk) { drawAt = 0; while (!restartSession) { service(); delay(20); if (millis() % 5000 < 25) break; } return; }        // try again every few seconds
  vsOpen = true;
  vsRun(&radio, HW, S.call, "", vl::modeFromRate(S.rate), sfOf(S), S.power, 1.0f, false, true);
}
