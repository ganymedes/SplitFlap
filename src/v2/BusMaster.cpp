#include "BusMaster.h"

#include <Arduino.h>
#include <Wire.h>

#include <bitset>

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
// After a settings change: time for the module to take the command and save
// it in its EEPROM (it can't answer meanwhile), then the master reads it.
constexpr uint32_t kReadSoonMs = 200;

sf::ModuleTable gTable;
uint32_t gLastTick = 0;
uint32_t gLastBroadcast = 0;
size_t gPollIndex = 0;
uint8_t gProbeAddress = sf::kI2cAddressMin;
std::bitset<128> gSoon;  // the addresses readSoon() asked for
uint32_t gSoonAt = 0;     // when it was asked last
uint32_t gPausedUntil = 0;  // pause()
bool gPaused = false;

bool paused() {
  if (gPaused && static_cast<int32_t>(gPausedUntil - millis()) <= 0) gPaused = false;
  return gPaused;
}

enum class Reply { None, Ok, Mixed };

}  // namespace

size_t readRaw(uint8_t address, uint8_t* buf, size_t len);

namespace {

// None: nobody answers. Mixed: an answer that fails its check, usually two
// modules answering at once. Ok: `reply` holds the fields of that kind.
Reply readReply(uint8_t address, sf::ReplyKind& kind, sf::ModuleStatus& reply, uint8_t tries) {
  Reply result = Reply::None;
  for (uint8_t i = 0; i < tries; i++) {
    uint8_t buf[sf::kReplySize];
    if (readRaw(address, buf, sizeof(buf)) != sizeof(buf)) return result;
    sf::ModuleStatus s;
    if (sf::decodeReply(buf, sizeof(buf), kind, s)) {
      reply = s;
      return Reply::Ok;
    }
    result = Reply::Mixed;
  }
  return result;
}

// Reads until the module at `address` gave both replies (at most 4 reads).
void complete(uint8_t address) {
  for (uint8_t i = 0; i < 4; i++) {
    const sf::BusModule* m = nullptr;
    for (const sf::BusModule& b : gTable.modules()) {
      if (b.address == address && !b.missing()) m = &b;
    }
    if (!m || (m->hasStatus && m->hasInfo)) return;
    sf::ReplyKind kind;
    sf::ModuleStatus reply;
    if (readReply(address, kind, reply, kReadTries) != Reply::Ok) return;
    gTable.answered(address, kind, reply, millis());
  }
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

void fixFlap(uint8_t address, const sf::ModuleStatus& st, WantedFlap wanted) {
  if (!wanted || millis() - gLastBroadcast < kQuietAfterBroadcastMs) return;
  if (st.state == sf::MotorState::Stalled) return;
  const uint8_t flap = wanted(st);
  if (flap != sf::kUnknownFlap && st.targetFlap != flap) send(address, sf::BusCommand::ShowFlap, &flap, 1);
}

void report(uint8_t noticed, const sf::ModuleStatus& st, sf::Out& log) {
  const unsigned chip = static_cast<unsigned>(st.chipId);
  if (noticed & sf::kNoticedRestart) log.printf("Bus: module %06X restarted\n", chip);
  if (noticed & sf::kNoticedStall) {
    log.printf("Bus: module %06X stalled (%u times since its start)%s\n", chip, st.stalls,
               st.state == sf::MotorState::Stalled ? ", stopped: check it, then calibrate" : ", trying again");
  }
  if (noticed & sf::kNoticedBadFrames) {
    log.printf("Bus: module %06X rejected a message (%u since its start)\n", chip, st.badFrames);
  }
}

// A copy: answered() may add a module and move the table.
void poll(const sf::BusModule polled, WantedFlap wanted, sf::Out& log) {
  sf::ReplyKind kind;
  sf::ModuleStatus reply;
  const Reply r = readReply(polled.address, kind, reply, kReadTries);
  if (r == Reply::Ok) {
    const uint8_t noticed = gTable.answered(polled.address, kind, reply, millis());
    if (kind == sf::ReplyKind::Status) {
      report(noticed, reply, log);
      fixFlap(polled.address, reply, wanted);
    }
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

void pollNext(WantedFlap wanted, sf::Out& log) {
  if (gTable.size() == 0) return;
  if (gPollIndex >= gTable.size()) gPollIndex = 0;
  poll(gTable.modules()[gPollIndex++], wanted, log);
}

// One module per call, so loop() isn't held up for long.
void pollSoon(WantedFlap wanted, sf::Out& log) {
  if (gSoon.none() || millis() - gSoonAt < kReadSoonMs) return;
  for (size_t a = 0; a < gSoon.size(); a++) {
    if (!gSoon[a]) continue;
    gSoon.reset(a);
    for (const sf::BusModule& m : gTable.modules()) {
      if (m.address == a && !m.missing()) {
        poll(m, wanted, log);
        return;
      }
    }
  }
}

// Looks at the next address where no module is known to answer.
void probeNext(sf::Out& log) {
  for (int i = sf::kI2cAddressMin; i <= sf::kI2cAddressMax; i++) {
    const uint8_t a = gProbeAddress;
    gProbeAddress = a >= sf::kI2cAddressMax ? sf::kI2cAddressMin : a + 1;
    if (gTable.liveAt(a)) continue;

    sf::ReplyKind kind;
    sf::ModuleStatus reply;
    const Reply r = readReply(a, kind, reply, 1);
    if (r == Reply::Ok) {
      const bool known = gTable.findChip(reply.chipId) != nullptr;
      gTable.answered(a, kind, reply, millis());
      complete(a);
      log.printf("Bus: module %06X %s at 0x%02X\n", static_cast<unsigned>(reply.chipId),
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

void update(WantedFlap wanted, sf::Out& log) {
  if (paused()) return;
  pollSoon(wanted, log);
  const uint32_t now = millis();
  if (now - gLastTick < kTickMs) return;
  gLastTick = now;
  pollNext(wanted, log);
  probeNext(log);
}

void broadcast(const std::vector<uint8_t>& line) {
  for (const std::vector<uint8_t>& f : sf::showFlapsFrames(line)) {
    sendFrame(sf::kGeneralCallAddress, f.data(), f.size());
  }
  gLastBroadcast = millis();
}

void readSoon(uint8_t address) {
  if (address >= gSoon.size()) return;
  gSoon.set(address);
  gSoonAt = millis();
}

void pause(uint32_t ms) {
  gPausedUntil = millis() + ms;
  gPaused = true;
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
  gSoon.reset();
  std::vector<uint8_t> mixed;
  for (uint8_t round = 0; round < kScanRounds; round++) {
    mixed.clear();
    for (uint8_t a = sf::kI2cAddressMin; a <= sf::kI2cAddressMax; a++) {
      sf::ReplyKind kind;
      sf::ModuleStatus reply;
      const Reply r = readReply(a, kind, reply, kReadTries);
      if (r == Reply::Ok) {
        gTable.answered(a, kind, reply, millis());
        complete(a);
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

size_t readRaw(uint8_t address, uint8_t* buf, size_t len) {
  const size_t n = Wire.requestFrom(address, len, true);
  for (size_t i = 0; i < n; i++) buf[i] = static_cast<uint8_t>(Wire.read());
  return n;
}

}  // namespace busmaster
