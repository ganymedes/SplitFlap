#include "ModuleOps.h"

#include <Arduino.h>

#include <algorithm>

#include "BusMaster.h"
#include "Master.h"
#include "Module.h"
#include "Settings.h"

namespace ops {

namespace {

bool isDecimal(const std::string& s) {
  return !s.empty() && s.size() <= 3 && std::all_of(s.begin(), s.end(), [](char c) { return c >= '0' && c <= '9'; });
}

bool parseHex(const std::string& s, uint32_t& out) {
  if (s.empty() || s.size() > 8) return false;
  uint32_t v = 0;
  for (char c : s) {
    int d;
    if (c >= '0' && c <= '9') {
      d = c - '0';
    } else if (c >= 'a' && c <= 'f') {
      d = c - 'a' + 10;
    } else if (c >= 'A' && c <= 'F') {
      d = c - 'A' + 10;
    } else {
      return false;
    }
    v = v << 4 | static_cast<uint32_t>(d);
  }
  out = v;
  return true;
}

Target fromBus(const sf::BusModule& m) {
  Target t;
  t.address = m.address;
  t.chipId = m.status.chipId;
  return t;
}

Target master() {
  Target t;
  t.isMaster = true;
  t.chipId = ESP.getChipId();
  return t;
}

// For a command that changes the module's info (its settings): the master
// then reads the module soon, so its table has the new values.
bool sendSetting(const Target& t, sf::BusCommand cmd, const uint8_t* payload, size_t len) {
  if (!busmaster::send(t.address, cmd, payload, len)) return false;
  busmaster::readSoon(t.address);
  return true;
}

bool sendU8(const Target& t, sf::BusCommand cmd, uint8_t v) { return sendSetting(t, cmd, &v, 1); }

// As the module's last status says: standing still after homing.
bool standsStill(const Target& t) {
  const sf::BusModule* m = busmaster::table().findChip(t.chipId);
  return m && m->status.state == sf::MotorState::Idle && (m->status.flags & sf::kFlagHomed);
}

}  // namespace

std::string find(const std::string& id, Target& target) {
  if (isDecimal(id)) {
    const uint8_t pos = static_cast<uint8_t>(atoi(id.c_str()));
    if (pos > sf::kMaxPosition) return "position must be 0-111";
    if (pos == master::ownPosition()) {
      target = master();
      return "";
    }
    const sf::BusModule* m = busmaster::table().findPosition(pos);
    if (!m) return "no module at position " + id;
    if (m->missing()) return "the module at position " + id + " doesn't answer";
    target = fromBus(*m);
    return "";
  }

  uint32_t chip;
  if (!parseHex(id, chip)) return "use a position (0-111) or a chip ID (hex)";
  if (chip == ESP.getChipId()) {
    target = master();
    return "";
  }
  const sf::BusModule* m = busmaster::table().findChip(chip);
  if (!m) return "no module with chip ID " + id;
  if (m->missing()) return "module " + id + " doesn't answer";
  target = fromBus(*m);
  return "";
}

std::vector<Target> all() {
  std::vector<Target> targets{master()};
  for (const sf::BusModule& m : busmaster::table().modules()) {
    if (!m.missing()) targets.push_back(fromBus(m));
  }
  return targets;
}

bool calibrate(const Target& t) {
  if (t.isMaster) {
    module::calibrate();
    return true;
  }
  return busmaster::send(t.address, sf::BusCommand::Calibrate);
}

bool setZeroOffset(const Target& t, uint16_t steps) {
  if (t.isMaster) return module::setZeroOffset(steps);
  uint8_t p[2];
  sf::putU16(p, steps);
  return sendSetting(t, sf::BusCommand::SetZeroOffset, p, sizeof(p));
}

bool setSpeed(const Target& t, uint8_t rpm) {
  if (t.isMaster) return module::setSpeed(rpm);
  return sendU8(t, sf::BusCommand::SetSpeed, rpm);
}

bool setDriveMode(const Target& t, sf::DriveMode mode) {
  if (t.isMaster) return module::setDriveMode(mode);
  return sendU8(t, sf::BusCommand::SetDriveMode, static_cast<uint8_t>(mode));
}

bool reboot(const Target& t) {
  if (t.isMaster) {
    module::rebootSoon();
    return true;
  }
  return busmaster::send(t.address, sf::BusCommand::Reboot);
}

bool jog(const Target& t, uint16_t steps) {
  if (t.isMaster) return module::jog(steps);
  if (steps == 0 || steps > sf::kMaxJogSteps || !standsStill(t)) return false;
  uint8_t p[2];
  sf::putU16(p, steps);
  return busmaster::send(t.address, sf::BusCommand::Jog, p, sizeof(p));
}

bool zeroHere(const Target& t) {
  if (t.isMaster) return module::zeroHere() >= 0;
  return standsStill(t) && sendSetting(t, sf::BusCommand::ZeroHere, nullptr, 0);
}

void calibrateAll() {
  busmaster::send(sf::kGeneralCallAddress, sf::BusCommand::Calibrate);
  module::calibrate();
}

std::vector<Info> list() {
  std::vector<Info> out;
  Info me;
  me.isMaster = true;
  me.status = module::status();
  me.status.position = master::ownPosition();  // without one it drives position 0
  me.lastSeenMs = millis();
  out.push_back(me);

  std::vector<Info> bus;
  for (const sf::BusModule& m : busmaster::table().modules()) {
    Info i;
    i.missing = m.missing();
    i.hasInfo = m.hasInfo;
    i.address = m.address;
    i.status = m.status;
    i.lastSeenMs = m.lastSeenMs;
    i.missedPolls = m.missedPolls;
    i.restarts = m.restarts;
    bus.push_back(i);
  }
  std::sort(bus.begin(), bus.end(), [](const Info& a, const Info& b) {
    if (a.status.position != b.status.position) return a.status.position < b.status.position;
    return a.status.chipId < b.status.chipId;
  });
  out.insert(out.end(), bus.begin(), bus.end());
  return out;
}

}  // namespace ops
