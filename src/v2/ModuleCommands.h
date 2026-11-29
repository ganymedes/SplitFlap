#pragma once

#include "Console.h"

// Adds the module's serial commands (status, flap, calibrate, zero, ...).
void addModuleCommands(sf::Console& console);

// Prints what `status` prints; withBuild false leaves out the first line (build ID).
void printModuleStatus(sf::Out& out, bool withBuild = true);
