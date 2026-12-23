// The 128x64 screens, drawn with U8g2's C functions so that tools/preview.cpp draws exactly the same pixels on a computer.
#pragma once
#include <stdio.h>
#include <string.h>
#include <stdint.h>

enum UiScreen { SC_IDLE, SC_TALK, SC_RX, SC_LAST, SC_MENU, SC_NOCALL, SC_TEST, SC_JOIN, SC_JOINED, SC_PARROT, SC_ECHO };
static const int UI_QR_MAX = 29;
struct UiState {
  UiScreen screen = SC_IDLE;
  char me[12] = "";
  double freq = 915.0; int sf = 7; const char *speech = "3200";
  int battery = -1;                              // percent, -1 = unknown
  int talkSec = 0;
  int bars[40] = {0}; int nbars = 0;             // 0..100
  char peer[12] = ""; int rssi = 0; float snr = 0;
  char lastFrom[12] = ""; int lastAge = 0, lastRssi = 0, lastGot = 0, lastTotal = 0;
  int menuRow = 0, volume = 7, power = 22;
  char apName[16] = "", apPass[12] = ""; int qrSize = 0; unsigned long long qr[UI_QR_MAX] = {0};
  bool speaker = false;                          // the test screen: speaker test, not mic test
  bool parrot = false, echoing = false; int echoed = 0, echoGot = 0, echoSent = 0, echoMine = 0, echoTheirs = 0;      // echoTheirs 0 = not told
  bool unlicensed = false, hintExit = false;     // hintExit: the setup screen's bottom line shows the other hint
  const char *note = nullptr;                    // a short remark over the bottom line
};

static const int MENU_ROWS = 8, MENU_SHOWN = 5;

static void uiText(u8g2_t *g, const uint8_t *font, int x, int y, const char *s) { u8g2_SetFont(g, font); u8g2_DrawStr(g, x, y, s); }
static void uiCenter(u8g2_t *g, const uint8_t *font, int y, const char *s) { u8g2_SetFont(g, font); u8g2_DrawStr(g, (128 - (int)u8g2_GetStrWidth(g, s)) / 2, y, s); }
static void uiHead(u8g2_t *g, const UiState &u, const char *tag) {
  u8g2_SetFont(g, u8g2_font_helvB08_tr);
  const int w = u8g2_GetStrWidth(g, tag) + 7;
  u8g2_DrawRBox(g, 0, 0, w, 11, 2);
  u8g2_SetDrawColor(g, 0); u8g2_DrawStr(g, 4, 9, tag); u8g2_SetDrawColor(g, 1);
  u8g2_DrawStr(g, w + 4, 9, u.me);
  if (u.battery >= 0) { u8g2_DrawFrame(g, 109, 2, 16, 8); u8g2_DrawBox(g, 125, 4, 2, 4); u8g2_DrawBox(g, 111, 4, (u.battery * 12 + 50) / 100, 4); }
}
static void uiBars(u8g2_t *g, const UiState &u) {
  for (int i = 0; i < u.nbars && i < 40; i++) { const int h = 1 + u.bars[i] * 11 / 100; u8g2_DrawBox(g, 4 + i * 3, 64 - h, 2, h); }
}

static void uiDraw(u8g2_t *g, const UiState &u) {
  char s[40];
  u8g2_ClearBuffer(g); u8g2_SetDrawColor(g, 1); u8g2_SetFontMode(g, 1);
  switch (u.screen) {
    case SC_JOIN:
      if (u.qrSize) {                            // dark on a lit square, which phones read best
        u8g2_DrawBox(g, 0, 0, u.qrSize * 2 + 4, u.qrSize * 2 + 4); u8g2_SetDrawColor(g, 0);
        for (int y = 0; y < u.qrSize; y++) for (int x = 0; x < u.qrSize; x++) if ((u.qr[y] >> x) & 1) u8g2_DrawBox(g, 2 + x * 2, 2 + y * 2, 2, 2);
        u8g2_SetDrawColor(g, 1);
      }
      uiText(g, u8g2_font_helvR08_tf, 66, 10, "Scan or join");
      uiText(g, u8g2_font_helvR08_tf, 65, 23, u.apName);
      uiText(g, u8g2_font_helvR08_tf, 66, 36, "password");
      uiText(g, u8g2_font_helvB08_tr, 66, 49, u.apPass);
      uiText(g, u8g2_font_helvR08_tf, 66, 63, u.note ? u.note : u.hintExit ? "hold: exit" : "tap: hear it");
      break;
    case SC_JOINED:
      uiCenter(g, u8g2_font_helvB10_tr, 14, "Phone joined");
      uiCenter(g, u8g2_font_helvR08_tf, 31, "Open in the browser:");
      uiCenter(g, u8g2_font_helvB12_tr, 47, "192.168.4.1");
      uiCenter(g, u8g2_font_helvR08_tf, 62, "hold BOOT to exit");
      break;
    case SC_PARROT:
      uiHead(g, u, "PARROT");
      snprintf(s, sizeof s, "%.3f", u.freq); uiCenter(g, u8g2_font_logisoso22_tn, 39, s);
      if (u.echoing) snprintf(s, sizeof s, "echoing..."); else snprintf(s, sizeof s, "echoed %d", u.echoed);
      uiCenter(g, u8g2_font_helvR08_tf, 51, s);
      if (u.lastFrom[0]) { snprintf(s, sizeof s, "last: %s  %d dBm", u.lastFrom, u.lastRssi); uiCenter(g, u8g2_font_helvR08_tf, 63, s); }
      break;
    case SC_ECHO:
      uiHead(g, u, "STBY");
      snprintf(s, sizeof s, "Echo: %d of %d", u.echoGot, u.echoSent); uiCenter(g, u8g2_font_helvB14_tr, 28, s);
      snprintf(s, sizeof s, "I heard it  %d dBm", u.echoMine); uiCenter(g, u8g2_font_helvR08_tf, 40, s);
      if (u.echoTheirs) snprintf(s, sizeof s, "it heard me  %d dBm", u.echoTheirs); else snprintf(s, sizeof s, "it heard me  --");
      uiCenter(g, u8g2_font_helvR08_tf, 51, s);
      snprintf(s, sizeof s, "%d s ago", u.lastAge); uiCenter(g, u8g2_font_helvR08_tf, 63, s);
      break;
    case SC_TEST:
      uiCenter(g, u8g2_font_helvB10_tr, 14, u.speaker ? "SPEAKER TEST" : "MIC TEST");
      uiCenter(g, u8g2_font_helvB14_tr, 40, u.note ? u.note : "");
      uiCenter(g, u8g2_font_helvR08_tf, 61, "nothing is transmitted");
      break;
    case SC_IDLE:
      uiHead(g, u, "STBY");
      snprintf(s, sizeof s, "%.3f", u.freq); uiCenter(g, u8g2_font_logisoso22_tn, 39, s);
      snprintf(s, sizeof s, u.unlicensed ? "500 kHz SF%d  \xb7  %s" : "SF%d  \xb7  %s", u.sf, u.speech); uiCenter(g, u8g2_font_helvR08_tf, 51, s);
      uiCenter(g, u8g2_font_helvR08_tf, 63, u.note ? u.note : "hold BOOT to talk");
      break;
    case SC_TALK:
      uiHead(g, u, "TX");
      uiCenter(g, u8g2_font_helvB18_tr, 34, "TALK");
      snprintf(s, sizeof s, "0:%02d / 0:30", u.talkSec); uiCenter(g, u8g2_font_helvR08_tf, 47, s);
      uiBars(g, u);
      break;
    case SC_RX:
      uiHead(g, u, "RX");
      uiCenter(g, u8g2_font_helvB18_tr, 34, u.peer[0] ? u.peer : "...");
      snprintf(s, sizeof s, "%d dBm   SNR %.0f", u.rssi, u.snr); uiCenter(g, u8g2_font_helvR08_tf, 47, s);
      uiBars(g, u);
      break;
    case SC_LAST:
      uiHead(g, u, "STBY");
      if (!u.lastFrom[0]) uiCenter(g, u8g2_font_helvR08_tf, 36, "nothing heard yet");
      else {
        uiCenter(g, u8g2_font_helvB14_tr, 28, u.lastFrom);
        if (u.lastAge < 100) snprintf(s, sizeof s, "%d s ago", u.lastAge); else snprintf(s, sizeof s, "%d min ago", u.lastAge / 60);
        uiCenter(g, u8g2_font_helvR08_tf, 40, s);
        snprintf(s, sizeof s, "%d dBm  \xb7  %d of %d", u.lastRssi, u.lastGot, u.lastTotal); uiCenter(g, u8g2_font_helvR08_tf, 51, s);
      }
      snprintf(s, sizeof s, "%.3f  \xb7  SF%d", u.freq, u.sf); uiCenter(g, u8g2_font_helvR08_tf, 63, s);
      break;
    case SC_MENU: {
      uiText(g, u8g2_font_helvB08_tr, 2, 9, "SETTINGS"); u8g2_DrawHLine(g, 0, 12, 128);
      const char *k[MENU_ROWS] = {"Volume", "Speech", "Power", "Mic test", "Phone setup", "Speaker test", "Parrot", "Exit"};
      const int top = u.menuRow >= MENU_SHOWN ? u.menuRow - MENU_SHOWN + 1 : 0;
      for (int i = top; i < top + MENU_SHOWN; i++) {
        const int y = 14 + (i - top) * 10;
        if (i == u.menuRow) u8g2_DrawRBox(g, 0, y, 128, 10, 2);
        u8g2_SetDrawColor(g, i == u.menuRow ? 0 : 1);
        uiText(g, u8g2_font_helvR08_tf, 4, y + 9, k[i]);
        s[0] = 0;
        if (i == 0) snprintf(s, sizeof s, "%d", u.volume); else if (i == 1) snprintf(s, sizeof s, "%s", u.speech); else if (i == 2) snprintf(s, sizeof s, "%d dBm", u.power); else if (i == 6) snprintf(s, sizeof s, "%s", u.parrot ? "on" : "off");
        u8g2_DrawStr(g, 124 - u8g2_GetStrWidth(g, s), y + 9, s);
        u8g2_SetDrawColor(g, 1);
      }
      break;
    }
    case SC_NOCALL:
      uiCenter(g, u8g2_font_helvB10_tr, 14, u.unlicensed ? "NO NAME" : "NO CALL SIGN");
      uiCenter(g, u8g2_font_helvR08_tf, 30, "Double tap BOOT, then");
      uiCenter(g, u8g2_font_helvB08_tr, 44, "Phone setup");
      uiCenter(g, u8g2_font_helvR08_tf, 61, "before you can transmit");
      break;
  }
}
