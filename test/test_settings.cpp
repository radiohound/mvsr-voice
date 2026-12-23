// c++ -std=c++17 -Isrc test/test_settings.cpp -o /tmp/t && /tmp/t
#include <assert.h>
#include <map>
#include "settings.h"

int main() {
  Settings s = DEFAULTS; std::string msg;
  auto form = [&](std::map<std::string, std::string> m) { return settingsForm(s, [&](const char *k, std::string &v) { if (!m.count(k)) return false; v = m[k]; return true; }, msg); };
  assert(form({{"call", " k6atv-8 "}, {"freq", "433.2"}, {"power", "10"}}) && !strcmp(s.call, "K6ATV-8") && s.freq == 433.2 && s.power == 10 && msg == "Saved.");
  const Settings before = s;
  for (auto bad : {std::pair<const char *, const char *>{"call", "<b>"}, {"call", "ABC"}, {"call", "K6ATV-8 X"}, {"freq", "915x"}, {"freq", "600"}, {"freq", "nan"}, {"sf", "9"}, {"sf", "7.5"}, {"power", ""}, {"gain", "99"}})
    assert(!form({{"volume", "3"}, {bad.first, bad.second}}) && !memcmp(&s, &before, sizeof s));       // all or nothing
  assert(s.beep == 1 && s.blank == 1 && form({{"beep", "0"}, {"blank", "0"}}) && !s.beep && !s.blank && !form({{"beep", "2"}}));
  assert(form({{"parrot", "1"}}) && s.parrot == 1 && !form({{"parrot", "2"}}));
  assert(form({{"sf", "8"}, {"rate", "3200"}}) && s.sf == 8 && s.rate == 1600 && msg != "Saved.");
  // unlicensed: any name, 902.3 to 927.7 only, and every speech rate keeps up at 500 kHz SF9
  s = DEFAULTS;
  assert(form({{"unlicensed", "1"}, {"call", "bob"}}) && txReady(s) && sfOf(s) == 9 && s.sf == 7 && bwOf(s) == 500);
  for (int r : {1600, 2400, 3200, vl::RATE_2400EC}) assert(vl::fitsRealTime(9, r));
  assert(!form({{"freq", "433.2"}}) && !form({{"freq", "902.1"}}) && s.freq == 915.0);
  assert(!form({{"unlicensed", "0"}}) && s.unlicensed == 1);                       // "BOB" is not a call sign
  assert(form({{"unlicensed", "0"}, {"call", "K1ABC"}}) && vl::airBw == 125 && !vl::fitsRealTime(9, 1600));
  s = DEFAULTS; assert(form({{"call", "K6ATV-8"}, {"sf", "8"}, {"rate", "1600"}}));
  const std::string page = setupPage(s, msg, true);
  assert(page.find("value='K6ATV-8'") != std::string::npos && page.find("915.000") != std::string::npos);
  puts("settings: ok");
}
