#include "ConfigStore.h"

#include <EEPROM.h>
#include <string.h>

namespace config {

namespace {

sf::ModuleConfig gConfig;
bool gBegun = false;

void begin() {
  if (!gBegun) {
    EEPROM.begin(sf::kConfigStorageSize);
    gBegun = true;
  }
}

}  // namespace

sf::ModuleConfig& current() { return gConfig; }

sf::ConfigStatus load() {
  begin();
  return sf::decodeConfig(EEPROM.getConstDataPtr(), sf::kConfigStorageSize, gConfig);
}

bool save() {
  begin();
  sf::sanitizeConfig(gConfig);
  uint8_t buf[sf::kConfigStorageSize];
  memset(buf, 0xFF, sizeof(buf));
  if (!sf::encodeConfig(gConfig, buf, sizeof(buf))) return false;
  if (memcmp(buf, EEPROM.getConstDataPtr(), sizeof(buf)) == 0) return true;  // spare the flash
  memcpy(EEPROM.getDataPtr(), buf, sizeof(buf));
  return EEPROM.commit();
}

bool erase() {
  begin();
  memset(EEPROM.getDataPtr(), 0xFF, sf::kConfigStorageSize);
  return EEPROM.commit();
}

}  // namespace config
