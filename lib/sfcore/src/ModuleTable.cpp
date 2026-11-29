#include "ModuleTable.h"

namespace sf {

void ModuleTable::answered(uint8_t address, const ModuleStatus& status, uint32_t nowMs) {
  BusModule* entry = nullptr;
  for (BusModule& m : modules_) {
    if (m.status.chipId == status.chipId) {
      entry = &m;
    } else if (m.address == address) {
      m.failures = kMissingAfterFailures;  // someone else answers there now
    }
  }
  if (!entry) {
    modules_.emplace_back();
    entry = &modules_.back();
  }
  entry->status = status;
  entry->address = address;
  entry->lastSeenMs = nowMs;
  entry->failures = 0;
}

void ModuleTable::noAnswer(uint8_t address) {
  for (BusModule& m : modules_) {
    if (m.address == address && m.failures < 255) m.failures++;
  }
}

const BusModule* ModuleTable::findChip(uint32_t chipId) const {
  for (const BusModule& m : modules_) {
    if (m.status.chipId == chipId) return &m;
  }
  return nullptr;
}

const BusModule* ModuleTable::findPosition(uint8_t position) const {
  const BusModule* found = nullptr;
  for (const BusModule& m : modules_) {
    if (m.status.position != position) continue;
    if (!m.missing()) return &m;
    if (!found) found = &m;
  }
  return found;
}

bool ModuleTable::liveAt(uint8_t address) const {
  for (const BusModule& m : modules_) {
    if (m.address == address && !m.missing()) return true;
  }
  return false;
}

bool ModuleTable::positionTaken(uint8_t position, uint32_t exceptChipId) const {
  for (const BusModule& m : modules_) {
    if (m.status.position == position && m.status.chipId != exceptChipId && !m.missing()) return true;
  }
  return false;
}

}  // namespace sf
