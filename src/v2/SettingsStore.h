#pragma once

#include "Console.h"
#include "Settings.h"

// The master's display settings in /settings.json on the LittleFS filesystem.
namespace settings_store {

// Mounts the filesystem (formats it on first use) and reads the settings.
// Missing or unreadable settings give the defaults; problems go to log.
sf::DisplaySettings load(sf::Out& log);

// Writes the settings if they differ from what was last loaded or saved.
bool save(const sf::DisplaySettings& settings);

}  // namespace settings_store
