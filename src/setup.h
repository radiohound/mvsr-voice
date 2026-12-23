// Phone setup: our own Wi-Fi network with a new password each time, and the page at http://192.168.4.1. Include after Settings, ui and button.
#pragma once
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <qrcode.h>                              // esp_qrcode, part of the Arduino core
#include "spelling.h"
extern const uint8_t spellingStart[] asm("_binary_src_spelling_pcm_start");

static WebServer web(80);
static DNSServer dns;
static uint32_t setupActiveAt = 0;

static void qrKeep(esp_qrcode_handle_t q) {
  const int n = esp_qrcode_get_size(q); if (n > UI_QR_MAX) return;
  ui.qrSize = n;
  for (int y = 0; y < n; y++) { ui.qr[y] = 0; for (int x = 0; x < n; x++) if (esp_qrcode_get_module(q, x, y)) ui.qr[y] |= 1ULL << x; }
}
static void setupReply(const std::string &msg, bool ok) { setupActiveAt = millis(); web.sendHeader("Cache-Control", "no-store"); web.send(ok ? 200 : 400, "text/html", setupPage(S, msg, ok).c_str()); }
static void setupRoutes() {
  web.on("/", HTTP_GET, []() { setupReply("", true); });
  web.on("/save", HTTP_POST, []() {
    std::string msg;
    const bool ok = settingsForm(S, [](const char *k, std::string &v) { if (!web.hasArg(k)) return false; v = web.arg(k).c_str(); return true; }, msg);
    if (ok) { applyAll(); save(); }
    setupReply(msg, ok);
  });
  web.onNotFound([]() { web.sendHeader("Location", "http://192.168.4.1/", true); web.send(302, "text/plain", ""); });     // phones try a few addresses of their own: send them to the page
}
// Speaks the password, a phonetic word for each letter. The page keeps being served meanwhile; a press of the button stops it.
static void speakPassword() {
  char text[16]; snprintf(text, sizeof text, "*%s", ui.apPass);      // '*' is "The password is"
  const int16_t *pcm = (const int16_t *)spellingStart;
  const char *c = text; uint32_t at = 0, left = 0, gap = 0; bool released = false;
  static int none = 0;
  spkPlayStream(none, [&](SpkSend &send) {
    feedLoopWDT(); dns.processNextRequest(); web.handleClient();
    const bool down = digitalRead(PIN_BUTTON) == LOW; if (!down) released = true; else if (released) return false;
    if (left) { const uint32_t k = left > 512 ? 512 : left; send(pcm + at, k); at += k; left -= k; if (!left) gap = *(c - 1) == '*' ? 6400 : 5600; return true; }
    if (gap) { const uint32_t k = gap > 512 ? 512 : gap; send(nullptr, k); gap -= k; return true; }
    if (!*c) return false;
    for (const Spelled &w : SPELLED) if (w.c == *c) { at = w.at; left = w.n; }
    c++; return true;
  });
  Serial.println("phone setup: password spoken");
}
// Returns when the button is held, or 10 minutes after the last page. The radio is off the air meanwhile: nothing is transmitted.
static void runSetup() {
  static bool routed = false;
  uint8_t mac[6];
  static const char alpha[] = "abcdefghjkmnpqrstuvwxyz23456789";             // no look-alike characters
  WiFi.mode(WIFI_AP);                            // first: the random numbers are only truly random with the radio on
  if (prefs.getString("appass", ui.apPass, sizeof ui.apPass) != 9) {          // made once and kept, so a phone can remember it and a restart does not change it
    for (int i = 0; i < 8; i++) ui.apPass[i] = alpha[esp_random() % (sizeof alpha - 1)];
    ui.apPass[8] = 0; prefs.putString("appass", ui.apPass);
  }
  WiFi.softAPConfig(IPAddress(192, 168, 4, 1), IPAddress(192, 168, 4, 1), IPAddress(255, 255, 255, 0));
  WiFi.softAPmacAddress(mac); snprintf(ui.apName, sizeof ui.apName, "Walkie-%02X%02X", mac[4], mac[5]);
  const bool up = WiFi.softAP(ui.apName, ui.apPass);
  WiFi.setSleep(false);                          // Wi-Fi power saving makes phones drop or stall
  char join[64]; snprintf(join, sizeof join, "WIFI:T:WPA;S:%s;P:%s;;", ui.apName, ui.apPass);
  ui.qrSize = 0;
  esp_qrcode_config_t qc = ESP_QRCODE_CONFIG_DEFAULT(); qc.display_func = qrKeep; qc.max_qrcode_version = 3; qc.qrcode_ecc_level = ESP_QRCODE_ECC_LOW;
  esp_qrcode_generate(&qc, join);
  if (!routed) { setupRoutes(); routed = true; }
  web.begin(); dns.start(53, "*", WiFi.softAPIP());
  Serial.printf("phone setup: %s, network %s, page http://192.168.4.1, join code %d modules\n", up ? "open" : "Wi-Fi FAILED", ui.apName, ui.qrSize);
  setupActiveAt = millis(); wake();
  uint32_t drawn = 0;
  btn = Button(); if (digitalRead(PIN_BUTTON) == LOW) { btn.raw = btn.down = btn.holding = true; }       // the hold that opened setup does not close it
  while (millis() - setupActiveAt < 600000UL) {
    feedLoopWDT(); serialPoll(); dns.processNextRequest(); web.handleClient();
    const Button::Event e = btn.poll(digitalRead(PIN_BUTTON) == LOW, millis());
    if (e != Button::NONE) buzz(e == Button::DOUBLE_TAP ? 2 : 1);
    if (e == Button::HOLD_START) break;
    if (e == Button::TAP || e == Button::DOUBLE_TAP) { speakPassword(); setupActiveAt = millis(); btn = Button(); if (digitalRead(PIN_BUTTON) == LOW) { btn.raw = btn.down = btn.holding = true; } }     // the press that stopped it does nothing else
    if (millis() - drawn >= 300) { drawn = millis(); ui.screen = WiFi.softAPgetStationNum() ? SC_JOINED : SC_JOIN; ui.note = up ? nullptr : "Wi-Fi FAILED"; ui.hintExit = (millis() / 2500) % 2; uiDraw(oled.getU8g2(), ui); oled.sendBuffer(); }
    delay(2);
  }
  dns.stop(); web.stop(); WiFi.softAPdisconnect(true); WiFi.mode(WIFI_OFF);
  Serial.println("phone setup: closed");
}
