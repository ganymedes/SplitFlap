#pragma once

// The master: what the display shows, its settings, the network, the web
// server, and the other modules over I2C (BusMaster).

#include <stdint.h>

#include <string>
#include <vector>

#include "Console.h"
#include "DisplayEngine.h"
#include "Settings.h"

namespace master {

// Call once at boot, after module::begin(). `console` is offered on the web.
void begin(sf::Out& log, sf::Console& console);

// Call from loop().
void update(sf::Out& log);

// Shows a text or clock, permanently (saved, shown again after a reboot) or
// for request.seconds.
void display(const sf::DisplayRequest& request);
void clear();

// Sends the line shown now to all modules again (after the order wizard).
void resendLine();

const sf::DisplayEngine& engine();
const sf::DisplaySettings& settings();

// Applies a JSON patch to the settings (see sf::applySettingsJson), saves and
// uses them. Returns "" or the problem.
std::string patchSettings(const std::string& json);

// The master's own place in the row (0 if none is set).
uint8_t ownPosition();

// The flap labels of a line, e.g. "  HELLO   ".
std::string lineText(const std::vector<uint8_t>& line);

}  // namespace master
