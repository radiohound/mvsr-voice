// The one button: tap, double tap, hold. Plain C++, tested in test/test_button.cpp.
#pragma once
#include <stdint.h>

struct Button {
  static const uint32_t DEBOUNCE = 20, HOLD = 300, GAP = 300;
  enum Event { NONE, TAP, DOUBLE_TAP, HOLD_START };
  bool raw = false, down = false, holding = false, pending = false, second = false;
  uint32_t rawAt = 0, downAt = 0, upAt = 0;
  // pressed: the pin now. Call often. HOLD_START comes once; `holding` stays true until release. A single tap is reported after GAP.
  Event poll(bool pressed, uint32_t now) {
    if (pressed != raw) { raw = pressed; rawAt = now; }
    if (raw != down && now - rawAt >= DEBOUNCE) {
      down = raw;
      if (down) { downAt = now; second = pending; pending = false; }
      else {
        if (holding) { holding = false; second = false; return NONE; }
        if (second) { second = false; return DOUBLE_TAP; }
        pending = true; upAt = now;
      }
    }
    if (down && !holding && now - downAt >= HOLD) { holding = true; second = false; return HOLD_START; }
    if (pending && !down && !raw && now - upAt >= GAP) { pending = false; return TAP; }
    return NONE;
  }
};
