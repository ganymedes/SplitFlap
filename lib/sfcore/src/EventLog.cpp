#include "EventLog.h"

#include <string.h>

namespace sf {

void EventLog::add(uint32_t ms, uint32_t epoch, const char* text, size_t len) {
  while (len > 0 && (text[len - 1] == '\n' || text[len - 1] == '\r')) len--;
  if (len == 0) return;
  if (len > kEventTextMax) len = kEventTextMax;

  Event* e;
  if (size_ < kEventLogSize) {
    e = &events_[(first_ + size_) % kEventLogSize];
    size_++;
  } else {
    e = &events_[first_];
    first_ = (first_ + 1) % kEventLogSize;
  }
  e->ms = ms;
  e->epoch = epoch;
  memcpy(e->text, text, len);
  e->text[len] = '\0';
  total_++;
}

const Event& EventLog::at(size_t i) const { return events_[(first_ + i) % kEventLogSize]; }

void EventLog::clear() {
  first_ = 0;
  size_ = 0;
}

void LogOut::write(const char* data, size_t len) {
  next_.write(data, len);
  for (size_t i = 0; i < len; i++) {
    if (data[i] == '\n') {
      uint32_t ms = 0;
      uint32_t epoch = 0;
      if (clock_) clock_(ms, epoch);
      log_.add(ms, epoch, line_, len_);
      len_ = 0;
    } else if (len_ < kEventTextMax) {
      line_[len_++] = data[i];
    }
  }
}

}  // namespace sf
