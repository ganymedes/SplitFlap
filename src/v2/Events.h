#pragma once

// The log: every line goes to the serial port and into the event log, which
// the web page shows (GET /api/log). Console output doesn't go through it.

#include <string>

#include "Console.h"
#include "EventLog.h"

namespace events {

// Call first in setup(), after Serial.begin().
void begin(sf::Out& serial);

sf::Out& log();
const sf::EventLog& entries();
void clear();

// "2026-12-07 14:03:12" in the display's time zone, or "" if the time of the
// event wasn't known.
std::string timeText(const sf::Event& e);

}  // namespace events
