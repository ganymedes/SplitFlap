#include "BusMaster.h"

#include <Arduino.h>
#include <Wire.h>

#include "Board.h"

namespace busmaster {

namespace {

constexpr uint32_t kTickMs = 150;
// A module needs a moment to take a broadcast; its status is older until then.
constexpr uint32_t kQuietAfterBroadcastMs = 400;
constexpr uint8_t kSendTries = 3;
constexpr uint8_t kReadTries = 3;
// Rounds of a scan: the first two move modules without a position away from a
// shared address, the third also unplaces placed ones, the last only checks.
constexpr uint8_t kScanRounds = 4;
constexpr uint8_t kUnplaceFromRound = 2;
constexpr uint32_t kClockStretchUs = 40000;  // as the old firmware

sf::ModuleTable gTable;
uint32_t gLastTick = 0;
uint32_t gLastBroadcast = 0;
size_t gPollIndex = 0;
uint8_t gProbeAddress = sf::kI2cAddressMin;

enum class Reply { None, Ok, Mixed };

// None: nobody answers. Mixed: an answer that fails its check, usually two
// modules answering at once.
Reply readStatus(uint8_t address, sf::ModuleStatus& status, uint8_t tries) {
  Reply result = Reply::None;
  for (uint8_t i = 0; i < tries; i++) {
    if (Wire.requestFrom(address, sf::kStatusSize, true) != sf::kStatusSize) return result;
    uint8_t buf[sf::kStatusSize];
    for (size_t j = 0; j < sf::kStatusSize; j++) buf[j] = static_cast<uint8_t>(Wire.read());
    if (sf::decodeStatus(buf, sizeof(buf), status)) return Reply::Ok;
    result = Reply::Mixed;
  }
  return result;
}

bool sendFrame(uint8_t address, const uint8_t* frame, size_t len) {
  for (uint8_t i = 0; i < kSendTries; i++) {
    Wire.beginTransmission(address);
    Wire.write(frame, len);
    if (Wire.endTransmission() == 0) return true;
    delayMicroseconds(500);
  }
  return false;
}

void moveAway(uint8_t address, bool unplace, sf::Out& log) {
  const uint8_t a[] = {address};
  send(address, unplace ? sf::BusCommand::Unplace : sf::BusCommand::PickNewAddress, a, sizeof(a));
  if (unplace) {
    log.printf("Bus: two placed modules answer at 0x%02X; both forget their position (run the order wizard)\n",
               address);
  } else {
    log.printf("Bus: two modules answer at 0x%02X; the ones without a position move\n", address);
  }
}

void fixFlap(uint8_t address, const sf::ModuleStatus& st, const std::vector<uint8_t>* line) {
  if (!line || millis() - gLastBroadcast < kQuietAfterBroadcastMs) return;
  if (st.position == sf::kNoPosition || st.position >= line->size()) return;
  if (st.state == sf::MotorState::Stalled) return;
  const uint8_t flap = (*line)[st.position];
  if (st.targetFlap != flap) send(address, sf::BusCommand::ShowFlap, &flap, 1);
}

void pollNext(const std::vector<uint8_t>* line, sf::Out& log) {
  if (gTable.size() == 0) return;
  if (gPollIndex >= gTable.size()) gPollIndex = 0;
  const sf::BusModule polled = gTable.modules()[gPollIndex++];
  sf::ModuleStatus st;
  const Reply r = readStatus(polled.address, st, kReadTries);
  if (r == Reply::Ok) {
    gTable.answered(polled.address, st, millis());
    fixFlap(polled.address, st, line);
  } else {
    gTable.noAnswer(polled.address);
    if (r == Reply::Mixed) moveAway(polled.address, false, log);
  }

  const sf::BusModule* now = gTable.findChip(polled.status.chipId);
  if (now && now->missing() != polled.missing()) {
    log.printf("Bus: module %06X %s\n", static_cast<unsigned>(polled.status.chipId),
               now->missing() ? "doesn't answer any more" : "answers again");
  }
}

// Looks at the next address where no module is known to answer.
void probeNext(sf::Out& log) {
  for (int i = sf::kI2cAddressMin; i <= sf::kI2cAddressMax; i++) {
    const uint8_t a = gProbeAddress;
    gProbeAddress = a >= sf::kI2cAddressMax ? sf::kI2cAddressMin : a + 1;
    if (gTable.liveAt(a)) continue;

    sf::ModuleStatus st;
    const Reply r = readStatus(a, st, 1);
    if (r == Reply::Ok) {
      const bool known = gTable.findChip(st.chipId) != nullptr;
      gTable.answered(a, st, millis());
      log.printf("Bus: module %06X %s at 0x%02X\n", static_cast<unsigned>(st.chipId),
                 known ? "answers now" : "found", a);
    } else if (r == Reply::Mixed) {
      moveAway(a, false, log);
    }
    return;
  }
}

}  // namespace

void begin() {
  Wire.begin(board::kSda, board::kScl);  // also the ESP8266's weak pull-ups; the master board has 4.7 kΩ
  Wire.setClock(board::kI2cClock);
  Wire.setClockStretchLimit(kClockStretchUs);
}

void update(const std::vector<uint8_t>* line, sf::Out& log) {
  const uint32_t now = millis();
  if (now - gLastTick < kTickMs) return;
  gLastTick = now;
  pollNext(line, log);
  probeNext(log);
}

void broadcast(const std::vector<uint8_t>& line) {
  for (const std::vector<uint8_t>& f : sf::showFlapsFrames(line)) {
    sendFrame(sf::kGeneralCallAddress, f.data(), f.size());
  }
  gLastBroadcast = millis();
}

bool send(uint8_t address, sf::BusCommand command, const uint8_t* payload, size_t len) {
  uint8_t frame[sf::kMaxFrameSize];
  const size_t n = sf::encodeCommand(command, payload, len, frame, sizeof(frame));
  return n && sendFrame(address, frame, n);
}

ScanReport scan(sf::Out& log) {
  ScanReport report;
  gTable.clear();
  gPollIndex = 0;
  std::vector<uint8_t> mixed;
  for (uint8_t round = 0; round < kScanRounds; round++) {
    mixed.clear();
    for (uint8_t a = sf::kI2cAddressMin; a <= sf::kI2cAddressMax; a++) {
      sf::ModuleStatus st;
      const Reply r = readStatus(a, st, kReadTries);
      if (r == Reply::Ok) {
        gTable.answered(a, st, millis());
      } else if (r == Reply::Mixed) {
        mixed.push_back(a);
      }
      yield();
    }
    if (mixed.empty() || round + 1 == kScanRounds) break;
    for (uint8_t a : mixed) moveAway(a, round >= kUnplaceFromRound, log);
    report.moved += mixed.size();
    delay(100);  // the modules pick their new addresses in their loop()
  }
  report.unresolved = mixed;
  for (const sf::BusModule& m : gTable.modules()) {
    if (!m.missing()) report.found++;
  }
  return report;
}

const sf::ModuleTable& table() { return gTable; }

}  // namespace busmaster
