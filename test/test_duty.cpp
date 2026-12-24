#include <cassert>
#include <cstdio>
#include "../src/duty.h"
int main() {
  assert(wakePreamble(7, 125) == 64 && wakePreamble(9, 500) == 64 && wakePreamble(8, 125) == 64 && wakePreamble(5, 125) == 250);
  for (int sf = 5; sf <= 9; sf++) {
    const float bw = sf == 9 ? 500 : 125;
    const RxDutyPlan p = dutyPlan(sf, bw);
    const float symUs = (1 << sf) * 1000.0f / bw, preUs = wakePreamble(sf, bw) * symUs;
    if (!p.usable) continue;
    assert(p.wakeUs >= DUTY_MIN_SYMBOLS * symUs);
    assert(p.sleepUs + 2 * DUTY_MIN_SYMBOLS * symUs <= preUs + 1);     // a whole listening burst fits inside the preamble
    assert(2 * p.wakeUs + p.sleepUs >= preUs);                         // and the radio's own timeout outlasts it
  }
  const RxDutyPlan a = dutyPlan(7, 125), u = dutyPlan(9, 500);
  assert(a.usable && u.usable && a.savingPct > 60 && u.savingPct > 60);
  printf("duty: ok (SF7 and SF9/500: asleep %d%% of the time)\n", u.savingPct);
  return 0;
}
