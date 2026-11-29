#pragma once

// The order wizard on the master: every module shows a letter, the user types
// the letters from left to right, and every module gets its position and the
// address for it (sf::addressForPosition).

#include <stdint.h>

#include <string>
#include <vector>

#include "Console.h"
#include "Protocol.h"

namespace wizard {

struct Entry {
  char letter = 0;
  uint32_t chipId = 0;
  bool isMaster = false;
  uint8_t address = 0;  // on the bus
  bool shown = false;   // it took the letter (a stalled module can't show it)
};

// Scans the bus, then shows a letter on every module (the master first).
// While the wizard is open, the display's text waits. Returns "" or the problem.
std::string start(sf::Out& log);

// Gives every module its position from the letters typed (sf::parseOrder; a
// module whose letter is left out gets none), sets the display width to the
// places typed, ends the wizard and scans again. Returns "" or the problem;
// on a typing mistake the wizard stays open.
std::string finish(const std::string& typed, sf::Out& log);

void cancel();
bool active();
const std::vector<Entry>& entries();

// Call from loop(): closes the wizard after 10 minutes.
void update(sf::Out& log);

}  // namespace wizard
