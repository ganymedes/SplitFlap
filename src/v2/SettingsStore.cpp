#include "SettingsStore.h"

#include <LittleFS.h>

namespace settings_store {

namespace {

constexpr const char* kPath = "/settings.json";
constexpr const char* kTempPath = "/settings.tmp";

bool gMounted = false;
std::string gLastJson;

}  // namespace

sf::DisplaySettings load(sf::Out& log) {
  sf::DisplaySettings settings;
  gMounted = LittleFS.begin();  // formats an empty filesystem
  if (!gMounted) {
    log.println("Settings: the filesystem doesn't work, using the defaults (not saved)");
    return settings;
  }

  File f = LittleFS.open(kPath, "r");
  if (!f) {
    log.println("Settings: none saved yet, using the defaults");
    gLastJson = sf::settingsToJson(settings);
    return settings;
  }
  std::string json;
  json.reserve(f.size());
  while (f.available()) json += static_cast<char>(f.read());
  f.close();

  std::string error = sf::applySettingsJson(json, settings);
  if (!error.empty()) {
    log.printf("Settings: %s, using the defaults\n", error.c_str());
    settings = sf::DisplaySettings();
  }
  gLastJson = sf::settingsToJson(settings);
  return settings;
}

bool save(const sf::DisplaySettings& settings) {
  if (!gMounted) return false;
  std::string json = sf::settingsToJson(settings);
  if (json == gLastJson) return true;

  File f = LittleFS.open(kTempPath, "w");
  if (!f) return false;
  size_t written = f.write(reinterpret_cast<const uint8_t*>(json.data()), json.size());
  f.close();
  if (written != json.size()) return false;
  LittleFS.remove(kPath);
  if (!LittleFS.rename(kTempPath, kPath)) return false;
  gLastJson = json;
  return true;
}

}  // namespace settings_store
