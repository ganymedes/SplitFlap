#pragma once

#include <stdint.h>

// Counts presses of the reset button in a row, so the button can do more than
// reset: 6 presses make the module the master (later also: 3 forget the WiFi).
//
// The count lives in the RTC memory, which survives a reset but not a power
// cycle. A boot counts as a press if the reset pin caused it and it comes
// within kWindowMs of the previous boot.
namespace reset_counter {

constexpr uint32_t kWindowMs = 1500;

// Call once at boot. Returns the presses in a row including this one
// (0 after power-on or a software restart).
uint8_t countBoot();

// Call from loop(): ends the series once the window has passed.
void update();

}  // namespace reset_counter
