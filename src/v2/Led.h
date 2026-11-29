#pragma once

// Drives the D1 Mini's onboard LED (D4) with a pattern from StatusLed.h.

#include "StatusLed.h"

namespace led {

// Makes the pin an output, LED off.
void begin();

// Call every loop(): lights the LED as `pattern` says for now.
void update(sf::LedPattern pattern);

}  // namespace led
