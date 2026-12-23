// Draws the screens with the firmware's own ui.h and U8g2, one PBM file each. Run: tools/preview.sh
#include <stdio.h>
extern "C" {
#include <u8g2.h>
}
#include "../src/ui.h"
static uint8_t none(u8x8_t *, uint8_t, uint8_t, void *) { return 1; }
static void save(u8g2_t *g, const UiState &u, const char *name) {
  uiDraw(g, u); char p[64]; snprintf(p, sizeof p, "%s.pbm", name); FILE *f = fopen(p, "w"); fprintf(f, "P1\n128 64\n");
  const uint8_t *b = u8g2_GetBufferPtr(g);
  for (int y = 0; y < 64; y++) { for (int x = 0; x < 128; x++) fprintf(f, "%d ", (b[(y / 8) * 128 + x] >> (y % 8)) & 1); fprintf(f, "\n"); }
  fclose(f);
}
int main() {
  u8g2_t g; u8g2_Setup_ssd1306_128x64_noname_f(&g, U8G2_R0, none, none);
  UiState u; snprintf(u.me, sizeof u.me, "K6ATV-8"); u.battery = 75;
  save(&g, u, "1");
  u.screen = SC_TALK; u.talkSec = 4; u.nbars = 36; for (int i = 0; i < 36; i++) u.bars[i] = 25 + (i * 37) % 70; save(&g, u, "2");
  u.screen = SC_RX; snprintf(u.peer, sizeof u.peer, "K6ATV-9"); u.rssi = -97; u.snr = 6; for (int i = 0; i < 36; i++) u.bars[i] = 40 + (i * 13) % 20; save(&g, u, "3");
  u.screen = SC_LAST; snprintf(u.lastFrom, sizeof u.lastFrom, "K6ATV-9"); u.lastAge = 12; u.lastRssi = -97; u.lastGot = 42; u.lastTotal = 42; save(&g, u, "4");
  u.screen = SC_MENU; u.menuRow = 0; save(&g, u, "5");
  u.screen = SC_NOCALL; u.me[0] = 0; save(&g, u, "6");
  u.screen = SC_MENU; u.menuRow = 4; save(&g, u, "7");
  u.screen = SC_JOIN; snprintf(u.apName, sizeof u.apName, "Walkie-CBDD"); snprintf(u.apPass, sizeof u.apPass, "k7mq2xpa"); u.qrSize = 29;
  for (int y = 0; y < 29; y++) { u.qr[y] = 0; for (int x = 0; x < 29; x++) if ((x * 7 + y * 13 + x * y) % 5 < 2) u.qr[y] |= 1ULL << x; }
  save(&g, u, "8");
  u.screen = SC_JOINED; save(&g, u, "9");
  snprintf(u.me, sizeof u.me, "K6ATV-8"); u.screen = SC_PARROT; u.echoed = 3; u.lastRssi = -97; save(&g, u, "10");
  u.screen = SC_ECHO; u.echoGot = 40; u.echoSent = 42; u.echoMine = -101; u.echoTheirs = -97; u.lastAge = 3; save(&g, u, "11");
}
