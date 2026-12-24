// Radio duty-cycling: while the processor sleeps, the radio also sleeps and listens in short bursts. A sleeping unit only catches a transmission
// whose preamble lasts long enough, so the announcement that starts every transmission carries a long one. Plain C++, tested in test/test_duty.cpp.
#pragma once
#include <math.h>
#include "pager/rxduty.h"

static const int DUTY_NORMAL_PREAMBLE = 8, DUTY_MIN_SYMBOLS = 8;      // every other packet; symbols the radio must hear while awake to lock on
static const uint32_t DUTY_TCXO_US = 5000;                            // RadioLib's start-up delay for the crystal oscillator

// The announcement's preamble, in symbols: at least 64, and at least 64 ms.
inline int wakePreamble(int sf, float bwKHz) {
  const int ms64 = (int)ceilf(64.0f * bwKHz / (float)(1 << sf));
  return ms64 > 64 ? ms64 : 64;
}
// The bursts for these settings; .usable false = too little to gain, listen all the time.
inline RxDutyPlan dutyPlan(int sf, float bwKHz) { return rxDutyPlan(sf, bwKHz, wakePreamble(sf, bwKHz), DUTY_MIN_SYMBOLS, DUTY_TCXO_US); }
