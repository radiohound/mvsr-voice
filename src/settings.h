// The settings, their limits and the phone setup page. Plain C++, tested in test/test_settings.cpp.
#pragma once
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include "pager/voicelink.h"

struct Settings { char call[12]; double freq; int sf, rate, power, volume, mic, gain, parrot, unlicensed, beep, blank; };
static const Settings DEFAULTS = {"", 915.0, 7, 3200, 22, 7, 11, 18, 0, 0, 1, 1};
// Unlicensed (US, 47 CFR 15.247 digital modulation): 500 kHz wide, always SF9, inside 902-928 MHz with the signal's width to spare.
static const int UNLICENSED_SF = 9;
static float bwOf(const Settings &s) { return s.unlicensed ? 500.0f : 125.0f; }
static int sfOf(const Settings &s) { return s.unlicensed ? UNLICENSED_SF : s.sf; }

static bool callOk(const char *c) {
  const int n = strlen(c); if (n < 3 || n > 9) return false;
  bool letter = false, digit = false;
  for (int i = 0; i < n; i++) { if (isalpha((unsigned char)c[i])) letter = true; else if (isdigit((unsigned char)c[i])) digit = true; else if (c[i] != '-') return false; }
  return letter && digit;
}
static bool freqOk(double f) { return (f >= 902.1 && f <= 927.9) || (f >= 420.1 && f <= 449.9); }
// A name: what an unlicensed unit goes by. A call sign must also pass callOk.
static bool nameOk(const char *c) {
  const int n = strlen(c); if (n < 1 || n > 9) return false;
  for (int i = 0; i < n; i++) if (!isalnum((unsigned char)c[i]) && c[i] != '-') return false;
  return true;
}
static bool txReady(const Settings &s) { return s.unlicensed ? nameOk(s.call) : callOk(s.call); }
// What must hold between settings. Empty: all is well.
static const char *settingsClash(const Settings &s) {
  if (s.unlicensed && !(s.freq >= 902.3 && s.freq <= 927.7)) return "Unlicensed mode: the frequency must be 902.3 to 927.7 MHz.";
  if (!s.unlicensed && s.call[0] && !callOk(s.call)) return "Amateur mode needs your call sign, such as K1ABC-1.";
  return "";
}
static const char *rateName(int rate) { return rate == vl::RATE_2400EC ? "2400 EC" : rate == 3200 ? "3200" : rate == 1600 ? "1600" : "2400"; }

// One setting from text. False: not a setting, or out of range (s is then unchanged).
static bool settingSet(Settings &s, const char *key, const char *val) {
  char *end = nullptr; const double d = strtod(val, &end); const bool num = end != val && !*end; const int v = (int)d;
  if (!strcmp(key, "call")) {
    char c[12] = ""; size_t n = 0;
    while (*val == ' ') val++;
    for (; val[n] && val[n] != ' ' && n < sizeof c - 1; n++) c[n] = (char)toupper((unsigned char)val[n]);
    for (const char *p = val + n; *p; p++) if (*p != ' ') return false;
    if (!nameOk(c)) return false;
    memcpy(s.call, c, sizeof c); return true;
  }
  if (!strcmp(key, "rate") && !strcasecmp(val, "2400ec")) { s.rate = vl::RATE_2400EC; return true; }
  if (!num) return false;
  if (!strcmp(key, "freq")) { if (!freqOk(d)) return false; s.freq = d; return true; }
  if (d != v) return false;                      // the rest are whole numbers
  if (!strcmp(key, "sf") && v >= 5 && v <= 8) { s.sf = v; return true; }
  if (!strcmp(key, "rate") && (v == 1600 || v == 2400 || v == 3200 || v == vl::RATE_2400EC)) { s.rate = v; return true; }
  if (!strcmp(key, "power") && v >= 2 && v <= 22) { s.power = v; return true; }
  if (!strcmp(key, "volume") && v >= 1 && v <= 10) { s.volume = v; return true; }
  if (!strcmp(key, "mic") && (v == 10 || v == 11)) { s.mic = v; return true; }
  if (!strcmp(key, "gain") && v >= 0 && v <= 36) { s.gain = v; return true; }
  if (!strcmp(key, "parrot") && (v == 0 || v == 1)) { s.parrot = v; return true; }
  if (!strcmp(key, "unlicensed") && (v == 0 || v == 1)) { s.unlicensed = v; return true; }
  if (!strcmp(key, "beep") && (v == 0 || v == 1)) { s.beep = v; return true; }
  if (!strcmp(key, "blank") && (v == 0 || v == 1)) { s.blank = v; return true; }
  return false;
}
static const char *SETTING_KEYS[] = {"call", "freq", "sf", "rate", "power", "volume", "mic", "gain", "parrot", "unlicensed", "beep", "blank"};

// The whole form: all or nothing. get(key, value) gives a field. msg says what was wrong, or what was saved and changed to fit.
template <class Get> static bool settingsForm(Settings &s, Get get, std::string &msg) {
  Settings n = s; std::string v;
  for (const char *k : SETTING_KEYS) if (get(k, v) && !settingSet(n, k, v.c_str())) {
    msg = !strcmp(k, "call") ? "Call sign or name: up to 9 letters, digits and dashes. Nothing saved."
        : !strcmp(k, "freq") ? "Frequency: 902.1 to 927.9 or 420.1 to 449.9 MHz. Nothing saved." : std::string(k) + " is out of range. Nothing saved.";
    return false;
  }
  if (*settingsClash(n)) { msg = std::string(settingsClash(n)) + " Nothing saved."; return false; }
  vl::airBw = bwOf(n);
  const int sf = n.sf, rate = n.rate; vl::fixVoiceParams(n.sf, n.rate);
  msg = "Saved.";
  if (sf != n.sf || rate != n.rate) msg += " That spreading factor and speech rate cannot keep up together: now SF" + std::to_string(n.sf) + ", " + rateName(n.rate) + ".";
  s = n; return true;
}

static std::string optionList(const char *name, const int *vals, const char *const *names, int count, int cur) {
  std::string h = std::string("<select name=") + name + ">";
  for (int i = 0; i < count; i++) h += "<option value=" + std::to_string(vals[i]) + (vals[i] == cur ? " selected" : "") + ">" + names[i] + "</option>";
  return h + "</select>";
}
// msg: shown above the form (our own text only); ok picks its colour.
static std::string setupPage(const Settings &s, const std::string &msg, bool ok) {
  char freq[16]; snprintf(freq, sizeof freq, "%.3f", s.freq);
  static const int SF[] = {5, 6, 7, 8}; static const char *const SFN[] = {"SF5", "SF6", "SF7", "SF8"};
  static const int RT[] = {3200, 2400, vl::RATE_2400EC, 1600}; static const char *const RTN[] = {"3200 bit/s", "2400 bit/s", "2400 EC (error correction)", "1600 bit/s"};
  static const int PW[] = {2, 5, 10, 14, 17, 20, 22}; static const char *const PWN[] = {"2 dBm", "5 dBm", "10 dBm", "14 dBm", "17 dBm", "20 dBm", "22 dBm"};
  static const int MV[] = {11, 10}; static const char *const MVN[] = {"V1.1", "V1.0"};
  std::string h =
    "<!DOCTYPE html><html><head><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'><title>Walkie-talkie setup</title><style>"
    "body{font-family:-apple-system,Roboto,sans-serif;margin:0 auto;max-width:28em;padding:16px;color:#111}"
    "label{display:block;margin:14px 0 4px;color:#555}small{display:block;color:#777;margin-top:3px}"
    "input,select,button{box-sizing:border-box;width:100%;font-size:18px;padding:10px;border:1px solid #aaa;border-radius:8px;background:#fff}"
    "input[type=range]{border:0;padding:0}output{float:right;color:#111}"
    "button{margin-top:22px;background:#146edc;color:#fff;border:0;font-weight:600}p{padding:10px;border-radius:8px}"
    "</style></head><body><h2>Walkie-talkie setup</h2>";
  if (!msg.empty()) h += std::string("<p style='background:") + (ok ? "#e3f4e3" : "#fde6e6") + "'>" + msg + "</p>";
  static const int UL[] = {0, 1}; static const char *const ULN[] = {"Amateur radio (licence needed): 125 kHz", "Unlicensed, US: 500 kHz, SF9"};
  h += "<form method=post action=/save><label>Mode</label>" + optionList("unlicensed", UL, ULN, 2, s.unlicensed) + "<small>Every unit you talk to must use the same mode</small>";
  h += "<label>Call sign, or any name if unlicensed</label><input name=call maxlength=9 autocapitalize=characters autocomplete=off required value='";
  h += s.call;
  h += "'><small>Sent with every transmission; required before you can transmit</small><label>Frequency (MHz)</label><input name=freq inputmode=decimal value=";
  h += freq;
  h += "><small>Amateur: 902.1 - 927.9 or 420.1 - 449.9. Unlicensed: 902.3 - 927.7</small><label>Spreading factor (amateur mode only)</label>" + optionList("sf", SF, SFN, 4, s.sf);
  h += "<label>Speech</label>" + optionList("rate", RT, RTN, 4, s.rate);
  h += "<label>Transmit power</label>" + optionList("power", PW, PWN, 7, s.power);
  h += "<label>Speaker volume<output id=v>" + std::to_string(s.volume) + "</output></label><input type=range name=volume min=1 max=10 value=" + std::to_string(s.volume) + " oninput='v.value=this.value'>";
  h += "<label>Microphone gain<output id=g>" + std::to_string(s.gain) + " dB</output></label><input type=range name=gain min=0 max=36 value=" + std::to_string(s.gain) + " oninput=\"g.value=this.value+' dB'\">";
  h += "<label>MVSR board version</label>" + optionList("mic", MV, MVN, 2, s.mic);
  static const int PR[] = {0, 1}; static const char *const PRN[] = {"Off", "On: echo my own call sign"};
  h += "<label>Parrot (leave one at home for range tests)</label>" + optionList("parrot", PR, PRN, 2, s.parrot);
  static const char *const BPN[] = {"Off", "On"}; static const char *const BLN[] = {"Stays on", "Off after 20 seconds"};
  h += "<label>Tone when the other station finishes</label>" + optionList("beep", PR, BPN, 2, s.beep);
  h += "<label>Screen</label>" + optionList("blank", PR, BLN, 2, s.blank);
  h += "<button>Save</button></form><small>Amateur mode needs a licence. Unlicensed mode meets the US bandwidth rule; equipment approval rules still apply.</small></body></html>";
  return h;
}
