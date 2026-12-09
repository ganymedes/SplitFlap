#pragma once

// The master updating the other modules' firmware, one module after the
// other. The master opens a WiFi of its own and sends a module an offer
// (BusCommand::UpdateFirmware); the module joins that WiFi, downloads the
// master's firmware, flashes it and restarts. This class only decides: whose
// turn it is, and what became of each module, from the module table.
//
// A module that took the offer sets kFlagUpdating in its status, then stops
// answering while it downloads and flashes (its loop() is busy). Firmware
// older than the offer rejects it (a rejected message), so its flag never
// comes: it needs one flash over USB.

#include <stddef.h>
#include <stdint.h>

#include <vector>

#include "ModuleTable.h"

namespace sf {

// A module that took the offer shows kFlagUpdating within this (else the
// offer is sent once more, then the module counts as OldFirmware).
constexpr uint32_t kUpdateStartMs = 5000;
// A module's whole update, from the offer until it answers with the new build.
constexpr uint32_t kUpdateTimeoutMs = 150000;

enum class UpdateResult : uint8_t {
  Waiting,      // its turn hasn't come yet
  Running,      // its turn: it got the offer
  Updated,      // answers with the master's build
  OldFirmware,  // didn't take the offer: its firmware is too old for this (flash it once over USB)
  NoWifi,       // couldn't join the master's update WiFi
  Failed,       // the download or the flashing failed, or it didn't come back in time
  NoAnswer,     // didn't answer when its turn came
  Stopped,      // the update was stopped before it was done
};

// "waiting", "running", "updated", "old firmware", "no wifi", "failed", "no answer", "stopped"
const char* updateResultName(UpdateResult result);

struct UpdateEntry {
  uint32_t chipId = 0;
  UpdateResult result = UpdateResult::Waiting;
};

class FirmwareUpdate {
 public:
  // Starts with every module in `table` that answers and has another build
  // than `buildId` (in table order). Returns how many; 0: nothing to do, and
  // it doesn't start.
  size_t start(const ModuleTable& table, uint32_t buildId);

  // Call often while running(). Returns the chip ID of the module to send
  // the offer to now (0: none); the caller sends it at once.
  uint32_t update(const ModuleTable& table, uint32_t nowMs);

  // The module at its turn goes on by itself (once the master closes its
  // WiFi, its download fails); it and the ones still waiting become Stopped.
  void stop();

  bool running() const { return running_; }
  uint32_t buildId() const { return build_; }
  const std::vector<UpdateEntry>& entries() const { return entries_; }
  size_t count(UpdateResult result) const;

 private:
  void finish(UpdateResult result);

  std::vector<UpdateEntry> entries_;
  size_t current_ = 0;
  bool running_ = false;
  uint32_t build_ = 0;
  // The module at its turn
  bool sent_ = false;
  bool resent_ = false;   // sent the offer again: the module didn't take it
  bool retried_ = false;  // offered again: the module couldn't join the WiFi
  uint32_t sentAt_ = 0;
  bool busy_ = false;  // showed kFlagUpdating, or stopped answering
};

}  // namespace sf
