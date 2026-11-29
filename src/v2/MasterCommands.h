#pragma once

#include "Console.h"

// Adds the master's serial commands (text, clock, clear, net, settings, set,
// wifi-reset). They only exist on the master.
void addMasterCommands(sf::Console& console);
