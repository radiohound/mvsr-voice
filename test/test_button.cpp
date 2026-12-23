// c++ -std=c++17 test/test_button.cpp -o /tmp/t && /tmp/t
#include <assert.h>
#include <stdio.h>
#include <vector>
#include "../src/button.h"

// (pressed, milliseconds) steps -> the events seen
static std::vector<int> run(std::vector<std::pair<bool, int>> steps) {
  Button b; std::vector<int> ev; uint32_t t = 1000;
  for (auto &s : steps) for (int i = 0; i < s.second; i += 5, t += 5) { int e = b.poll(s.first, t); if (e) ev.push_back(e); }
  return ev;
}
int main() {
  using V = std::vector<int>;
  assert(run({{true, 100}, {false, 500}}) == V{Button::TAP});
  assert(run({{true, 100}, {false, 100}, {true, 100}, {false, 500}}) == V{Button::DOUBLE_TAP});
  assert(run({{true, 1000}, {false, 500}}) == V{Button::HOLD_START});
  assert((run({{true, 100}, {false, 500}, {true, 100}, {false, 500}}) == V{Button::TAP, Button::TAP}));
  assert(run({{true, 100}, {false, 100}, {true, 800}, {false, 500}}) == V{Button::HOLD_START});      // tap then hold: talk
  assert(run({{true, 10}, {false, 500}}) == V{});                                                   // bounce
  puts("button: ok");
}
