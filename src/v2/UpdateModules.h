#pragma once

// The master updating the other modules' firmware to its own, one module
// after the other (see lib/sfcore/src/FirmwareUpdate.h): it opens a WiFi of
// its own for the time of the update (WPA2, a new random password each
// time), and the modules download /firmware.bin from its web server.

#include <string>

#include "Console.h"
#include "FirmwareUpdate.h"

namespace updates {

// Returns "" or why it can't start.
std::string start(sf::Out& log);
void stop(sf::Out& log);

// Call from loop().
void update(sf::Out& log);

const sf::FirmwareUpdate& state();
// The name of the update WiFi while it's open, else "".
std::string networkName();

}  // namespace updates
