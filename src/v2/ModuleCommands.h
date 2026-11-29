#pragma once

#include "Console.h"

// Adds the module's serial commands (status, flap, calibrate, zero, ...).
void addModuleCommands(sf::Console& console);

// Prints what `status` prints.
void printModuleStatus(sf::Out& out);
