#pragma once

// What the D1 Mini's onboard LED shows. It's an error light: off while
// everything works, blinking when the board needs attention.

#include <stdint.h>

namespace sf {

enum class LedPattern : uint8_t {
  Off,        // everything works
  SlowBlink,  // the master has no WiFi: connecting, or the setup network is open
  FastBlink,  // the motor stalled: check the motor and the hall sensor, then calibrate
};

// The pattern for the board's state. A stalled motor comes first.
LedPattern ledPatternFor(bool motorStalled, bool masterWithoutWifi);

// Whether the LED is lit `ms` milliseconds after the start.
// Slow: 1 s on, 1 s off. Fast: 4 times a second.
bool ledLit(LedPattern pattern, uint32_t ms);

}  // namespace sf
