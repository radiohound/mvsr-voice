// Records the words that spell the Wi-Fi password, with PicoTTS (the pager's voice), into src/spelling.pcm and src/spelling.h. Run: tools/make_spelling.sh
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>
#include <string>
extern "C" {
#include "picoapi.h"
}
#include "esp_picorsrc.h"
static void *slurp(const std::string &p) {
  FILE *f = fopen(p.c_str(), "rb"); if (!f) { perror(p.c_str()); exit(1); }
  fseek(f, 0, SEEK_END); long n = ftell(f); rewind(f); void *m = aligned_alloc(16, (n + 15) / 16 * 16);
  if (fread(m, 1, n, f) != (size_t)n) exit(1); fclose(f); return m;
}
#define OK(x) do { if ((x) != PICO_OK) { fprintf(stderr, "PicoTTS failed at line %d\n", __LINE__); exit(1); } } while (0)
int main(int argc, char **argv) {
  if (argc != 3) return 1;
  const std::string lang = argv[1], out = argv[2];
  static const struct { char c; const char *word; } WORDS[] = {
    {'a', "Alpha."}, {'b', "Bravo."}, {'c', "Charlie."}, {'d', "Delta."}, {'e', "Echo."}, {'f', "Foxtrot."}, {'g', "Golf."}, {'h', "Hotel."}, {'j', "Juliet."},
    {'k', "Kilo."}, {'m', "Mike."}, {'n', "November."}, {'p', "Papa."}, {'q', "Kebeck."}, {'r', "Romeo."}, {'s', "Sierra."}, {'t', "Tango."}, {'u', "Uniform."},
    {'v', "Victor."}, {'w', "Whiskey."}, {'x', "X ray."}, {'y', "Yankee."}, {'z', "Zulu."},
    {'2', "Two."}, {'3', "Three."}, {'4', "Four."}, {'5', "Five."}, {'6', "Six."}, {'7', "Seven."}, {'8', "Eight."}, {'9', "Nine."},
    {'*', "The password is."}};
  static char mem[4 << 20]; pico_System sys; pico_Resource ta, sg; pico_Engine engine; pico_Retstring name;
  static const pico_Char VOICE[] = "v";
  OK(pico_initialize(mem, sizeof mem, &sys));
  OK(esp_pico_loadResource(sys, slurp(lang + "/en_ta.bin"), &ta)); OK(esp_pico_loadResource(sys, slurp(lang + "/en_sg.bin"), &sg));
  OK(pico_createVoiceDefinition(sys, VOICE));
  OK(pico_getResourceName(sys, ta, name)); OK(pico_addResourceToVoiceDefinition(sys, VOICE, (const pico_Char *)name));
  OK(pico_getResourceName(sys, sg, name)); OK(pico_addResourceToVoiceDefinition(sys, VOICE, (const pico_Char *)name));
  OK(pico_newEngine(sys, VOICE, &engine));
  std::vector<int16_t> all; std::string table;
  for (const auto &w : WORDS) {
    std::vector<int16_t> s; const char *p = w.word; int left = (int)strlen(w.word) + 1;
    while (left > 0) {
      pico_Int16 put = 0; OK(pico_putTextUtf8(engine, (const pico_Char *)p, (pico_Int16)left, &put)); p += put; left -= put;
      pico_Status st;
      do { int16_t buf[256]; pico_Int16 got = 0, type = 0; st = pico_getData(engine, buf, sizeof buf, &got, &type); if (got > 0) s.insert(s.end(), buf, buf + got / 2); } while (st == PICO_STEP_BUSY);
    }
    size_t a = 0, b = s.size(); while (a < b && abs(s[a]) < 200) a++; while (b > a && abs(s[b - 1]) < 200) b--;       // the silence at both ends
    if (a == b) { fprintf(stderr, "no sound for %s\n", w.word); return 1; }
    char line[64]; snprintf(line, sizeof line, "  {'%c', %zu, %zu},\n", w.c, all.size(), b - a); table += line;
    all.insert(all.end(), s.begin() + a, s.begin() + b);
  }
  FILE *f = fopen((out + "/spelling.pcm").c_str(), "wb"); fwrite(all.data(), 2, all.size(), f); fclose(f);
  f = fopen((out + "/spelling.h").c_str(), "w");
  fprintf(f, "// Made by tools/make_spelling.sh: where each word is in spelling.pcm (16 kHz), in samples. '*' is \"The password is\".\n#pragma once\n#include <stdint.h>\nstruct Spelled { char c; uint32_t at, n; };\nstatic const Spelled SPELLED[] = {\n%s};\n", table.c_str());
  fclose(f); printf("%zu words, %.1f s, %zu KB\n", sizeof WORDS / sizeof WORDS[0], all.size() / 16000.0, all.size() * 2 / 1024);
}
