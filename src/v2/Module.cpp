#include "Module.h"

#include <Arduino.h>

#include "BuildInfo.h"
#include "ConfigStore.h"
#include "ModuleBus.h"
#include "Motor.h"
#include "SelfUpdate.h"
#include "Settings.h"

namespace module {

namespace {

bool gBusOn = false;
uint32_t gRebootAt = 0;

uint8_t randomTempAddress(uint8_t avoid) {
  const uint32_t range = sf::kTempAddressMax - sf::kTempAddressMin + 1;
  uint8_t a;
  do {
    a = static_cast<uint8_t>(sf::kTempAddressMin + ESP.random() % range);
  } while (a == avoid);
  return a;
}

}  // namespace

void begin(sf::Out& log) {
  sf::ModuleConfig& cfg = config::current();
  motor::begin(cfg);

  if (cfg.role == sf::Role::Module) {
    if (cfg.address == sf::kNoAddress) {
      cfg.address = randomTempAddress(0);
      config::save();
      log.printf("Picked the I2C address 0x%02X\n", cfg.address);
    }
    bus::begin(cfg.address);
    gBusOn = true;
  } else {
    log.println("Master: WiFi, web page, API, and the other modules over I2C");
  }

  motor::calibrate();  // find the magnet, then show flap 0
}

void update(sf::Out& log) {
  motor::update(log);
  if (gBusOn) bus::update(log);
  selfupdate::update(log);
  if (gRebootAt && static_cast<int32_t>(millis() - gRebootAt) >= 0) {
    Serial.flush();
    ESP.restart();
  }
}

bool isMaster() { return config::current().role == sf::Role::Master; }

// While it updates its firmware, the motor stays still.
bool showFlap(uint8_t flap) { return !selfupdate::active() && motor::showFlap(flap); }

void calibrate() {
  if (!selfupdate::active()) motor::calibrate();
}

bool jog(uint16_t steps) { return !selfupdate::active() && steps <= sf::kMaxJogSteps && motor::jog(steps); }

int32_t zeroHere() {
  if (selfupdate::active()) return -1;
  const int32_t offset = motor::zeroHere();
  if (offset < 0) return -1;
  config::current().zeroOffset = static_cast<uint16_t>(offset);
  config::save();
  return offset;
}

bool setZeroOffset(uint16_t steps) {
  if (steps > sf::kMaxZeroOffset) return false;
  config::current().zeroOffset = steps;
  config::save();
  motor::setZeroOffset(steps);
  return true;
}

bool setSpeed(uint8_t rpm) {
  if (rpm < 1 || rpm > sf::kMaxRpm) return false;
  config::current().rpm = rpm;
  config::save();
  motor::setRpm(rpm);
  return true;
}

bool setDriveMode(sf::DriveMode mode) {
  if (mode != sf::DriveMode::Wave && mode != sf::DriveMode::Full) return false;
  config::current().driveMode = mode;
  config::save();
  motor::setDriveMode(mode);
  return true;
}

bool setAddress(uint8_t address) {
  if (address < sf::kI2cAddressMin || address > sf::kI2cAddressMax) return false;
  config::current().address = address;
  config::save();
  if (gBusOn) bus::setAddress(address);
  return true;
}

bool setPosition(uint8_t position) {
  if (position != sf::kNoPosition && position > sf::kMaxPosition) return false;
  config::current().position = position;
  config::save();
  return true;
}

bool setRole(sf::Role role) {
  if (role != sf::Role::Module && role != sf::Role::Master) return false;
  config::current().role = role;
  config::save();
  rebootSoon();
  return true;
}

void pickNewAddress() { setAddress(randomTempAddress(config::current().address)); }

void rebootSoon() { gRebootAt = (millis() + 300) | 1; }

void factoryReset() {
  config::erase();
  rebootSoon();
}

sf::ModuleStatus status() {
  const sf::ModuleConfig& cfg = config::current();
  const motor::Status m = motor::status();
  sf::ModuleStatus st;
  st.buildId = build::id;
  st.chipId = ESP.getChipId();
  st.position = cfg.position;
  st.state = m.state;
  st.flap = m.flap;
  st.targetFlap = m.targetFlap;
  st.zeroOffset = cfg.zeroOffset;
  st.stepsPerRev = m.stepsPerRev;
  st.rpm = cfg.rpm;
  st.driveMode = static_cast<uint8_t>(cfg.driveMode);
  // The sensor now: the motor only reads it while it turns
  st.flags = (m.homed ? sf::kFlagHomed : 0) | (motor::hallNow() ? sf::kFlagHallActive : 0) |
             (cfg.role == sf::Role::Master ? sf::kFlagMaster : 0) | selfupdate::flags();
  const uint32_t minutes = millis() / 60000;
  st.uptimeMinutes = static_cast<uint16_t>(minutes > 0xFFFF ? 0xFFFF : minutes);
  st.badFrames = bus::badFrames();
  st.stalls = m.stalls;
  return st;
}

}  // namespace module
