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
  assert(form({{"parrot", "1"}}) && s.parrot == 1 && !form({{"parrot", "2"}}));
  assert(form({{"sf", "8"}, {"rate", "3200"}}) && s.sf == 8 && s.rate == 1600 && msg != "Saved.");
  const std::string page = setupPage(s, msg, true);
  assert(page.find("value='K6ATV-8'") != std::string::npos && page.find("433.200") != std::string::npos);
  puts("settings: ok");
}
