#pragma once

// The display's modules for the master's console and API: the master's own
// flap and the modules on the bus, found by position or chip ID.

#include <stdint.h>

#include <string>
#include <vector>

#include "ModuleConfig.h"
#include "Protocol.h"

namespace ops {

struct Target {
  bool isMaster = false;
  uint8_t address = 0;  // on the bus
  uint32_t chipId = 0;
};

// `id` is a position ("3") or a chip ID in hex ("4D2C53"). Returns "" or the problem.
std::string find(const std::string& id, Target& target);

// The master and every module on the bus that answers.
std::vector<Target> all();

// Return false if the module didn't take it.
bool calibrate(const Target& t);
bool setZeroOffset(const Target& t, uint16_t steps);
bool setSpeed(const Target& t, uint8_t rpm);
bool setDriveMode(const Target& t, sf::DriveMode mode);
bool reboot(const Target& t);
// Only while the module stands still after homing (a module on the bus can't
// say that it refused; its state comes with its next status).
bool jog(const Target& t, uint16_t steps);
bool zeroHere(const Target& t);

void calibrateAll();

struct Info {
  bool isMaster = false;
  bool missing = false;    // was found, doesn't answer now
  bool hasInfo = true;     // the info fields are known (build, zero offset, ...)
  uint8_t address = 0;     // on the bus; 0 for the master
  sf::ModuleStatus status; // the master's own, or the module's last reply
  uint32_t lastSeenMs = 0;   // its last reply (the master: now)
  uint32_t missedPolls = 0;  // since the last scan (sf::BusModule)
  uint16_t restarts = 0;     // noticed since the last scan
};

// The master, then the bus modules by position (those without one last).
std::vector<Info> list();

}  // namespace ops
