#include "FirmwareUpdate.h"

namespace sf {

const char* updateResultName(UpdateResult result) {
  switch (result) {
    case UpdateResult::Waiting: return "waiting";
    case UpdateResult::Running: return "running";
    case UpdateResult::Updated: return "updated";
    case UpdateResult::OldFirmware: return "old firmware";
    case UpdateResult::NoWifi: return "no wifi";
    case UpdateResult::Failed: return "failed";
    case UpdateResult::NoAnswer: return "no answer";
    case UpdateResult::Stopped: return "stopped";
  }
  return "?";
}

size_t FirmwareUpdate::start(const ModuleTable& table, uint32_t buildId) {
  std::vector<UpdateEntry> entries;
  for (const BusModule& m : table.modules()) {
    if (m.missing() || !m.hasInfo || m.status.buildId == buildId) continue;
    UpdateEntry e;
    e.chipId = m.status.chipId;
    entries.push_back(e);
  }
  if (entries.empty()) return 0;
  entries_ = entries;
  current_ = 0;
  running_ = true;
  build_ = buildId;
  sent_ = false;
  return entries_.size();
}

void FirmwareUpdate::finish(UpdateResult result) {
  entries_[current_].result = result;
  current_++;
  sent_ = false;
  if (current_ >= entries_.size()) running_ = false;
}

uint32_t FirmwareUpdate::update(const ModuleTable& table, uint32_t nowMs) {
  while (running_) {
    UpdateEntry& e = entries_[current_];
    const BusModule* m = table.findChip(e.chipId);

    if (!sent_) {
      if (!m || m->missing()) {
        finish(UpdateResult::NoAnswer);
        continue;
      }
      if (m->status.buildId == build_) {  // flashed meanwhile
        finish(UpdateResult::Updated);
        continue;
      }
      e.result = UpdateResult::Running;
      sent_ = true;
      resent_ = false;
      retried_ = false;
      busy_ = false;
      sentAt_ = nowMs;
      return e.chipId;
    }

    const uint32_t age = nowMs - sentAt_;
    if (m) {
      // An answer after the offer (or after sending it again)
      const bool fresh = !m->missing() && static_cast<int32_t>(m->lastSeenMs - sentAt_) > 0;
      if (m->missing()) busy_ = true;  // it downloads: no answers meanwhile
      if (fresh && (m->status.flags & kFlagUpdating)) busy_ = true;
      if (fresh && m->hasInfo && m->status.buildId == build_) {
        finish(UpdateResult::Updated);
        continue;
      }
      // Failed after it had started: the flags are from this attempt
      if (fresh && busy_ && !(m->status.flags & kFlagUpdating)) {
        if (m->status.flags & kFlagUpdateNoWifi) {
          if (!retried_) {  // seen on hardware: the first try can fail, the next works
            retried_ = true;
            resent_ = false;
            busy_ = false;
            sentAt_ = nowMs;
            return e.chipId;
          }
          finish(UpdateResult::NoWifi);
          continue;
        }
        if (m->status.flags & kFlagUpdateFailed) {
          finish(UpdateResult::Failed);
          continue;
        }
      }
    }

    if (!busy_ && age >= kUpdateStartMs) {
      if (!resent_ && m && !m->missing()) {  // the offer may have been lost
        resent_ = true;
        sentAt_ = nowMs;
        return e.chipId;
      }
      finish(m && !m->missing() ? UpdateResult::OldFirmware : UpdateResult::NoAnswer);
      continue;
    }
    if (age >= kUpdateTimeoutMs) {
      finish(busy_ ? UpdateResult::Failed : UpdateResult::NoAnswer);
      continue;
    }
    return 0;
  }
  return 0;
}

void FirmwareUpdate::stop() {
  if (!running_) return;
  for (size_t i = current_; i < entries_.size(); i++) entries_[i].result = UpdateResult::Stopped;
  current_ = entries_.size();
  running_ = false;
  sent_ = false;
}

size_t FirmwareUpdate::count(UpdateResult result) const {
  size_t n = 0;
  for (const UpdateEntry& e : entries_) {
    if (e.result == result) n++;
  }
  return n;
}

}  // namespace sf
