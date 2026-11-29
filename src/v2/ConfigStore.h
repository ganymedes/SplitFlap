#pragma once

#include "ModuleConfig.h"

// The module's settings in EEPROM (format: lib/sfcore/src/ModuleConfig.h).
namespace config {

// The settings in use. Change them, then call save().
sf::ModuleConfig& current();

// Reads the settings at boot. Anything but Ok means the defaults are in use.
sf::ConfigStatus load();

// Writes the settings if they changed. Returns false if the flash write failed.
bool save();

// Erases the stored settings; the next boot starts with the defaults.
bool erase();

}  // namespace config
