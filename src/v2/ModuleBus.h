#pragma once

// The module's side of the I2C bus: answers status reads and runs the
// master's commands (lib/sfcore/src/Protocol.h).

#include <stdint.h>

#include "Console.h"

namespace bus {

void begin(uint8_t address);
void setAddress(uint8_t address);

// Call from loop(): runs received commands and refreshes the status reply.
void update(sf::Out& log);

uint8_t badFrames();

}  // namespace bus
