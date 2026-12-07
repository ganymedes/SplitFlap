#pragma once

// The master's list of the modules on the I2C bus, from their status replies.
// A module is known by its chip ID, so it stays one entry when it moves to
// another address.

#include <stddef.h>
#include <stdint.h>

#include <vector>

#include "Protocol.h"

namespace sf {

// Polls without an answer after which a module counts as missing.
constexpr uint8_t kMissingAfterFailures = 3;

// What ModuleTable::answered() noticed in a module's status reply, compared
// with its last one (bits; none for a module's first status reply).
constexpr uint8_t kNoticedRestart = 0x01;    // its uptime or a counter went back: it restarted
constexpr uint8_t kNoticedStall = 0x02;      // more stalls
constexpr uint8_t kNoticedBadFrames = 0x04;  // more rejected messages

struct BusModule {
  ModuleStatus status;     // from its last status and info replies
  bool hasStatus = false;  // a status reply came
  bool hasInfo = false;    // an info reply came
  uint8_t address = 0;     // where it answered last
  uint32_t lastSeenMs = 0;
  uint8_t failures = 0;    // polls without an answer since then
  uint32_t missedPolls = 0;  // polls without an answer, in all
  uint16_t restarts = 0;     // restarts noticed (see kNoticedRestart)

  bool missing() const { return failures >= kMissingAfterFailures; }
};

class ModuleTable {
 public:
  // A module answered at `address` with a reply of this kind (decoded into
  // `reply`): adds it, or updates the entry with its chip ID with the fields
  // of that reply. Another module listed at that address isn't there any more.
  // Returns what it noticed (kNoticed... bits). A restart within the module's
  // first minute, without stalls or rejected messages, goes unnoticed.
  uint8_t answered(uint8_t address, ReplyKind kind, const ModuleStatus& reply, uint32_t nowMs);

  // No valid answer at `address`.
  void noAnswer(uint8_t address);

  void clear() { modules_.clear(); }

  const std::vector<BusModule>& modules() const { return modules_; }
  size_t size() const { return modules_.size(); }

  // nullptr if there's none. findPosition prefers a module that isn't missing.
  const BusModule* findChip(uint32_t chipId) const;
  const BusModule* findPosition(uint8_t position) const;

  // A module that isn't missing answers at this address.
  bool liveAt(uint8_t address) const;

  // A module other than exceptChipId, and not missing, has this position.
  bool positionTaken(uint8_t position, uint32_t exceptChipId) const;

 private:
  std::vector<BusModule> modules_;
};

}  // namespace sf
