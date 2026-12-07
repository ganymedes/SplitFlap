#pragma once

// The master's recent log lines (bus, motor, network, web actions), for the
// web page: a ring buffer that keeps the last kEventLogSize lines.

#include <stddef.h>
#include <stdint.h>

#include "Console.h"

namespace sf {

constexpr size_t kEventLogSize = 32;
constexpr size_t kEventTextMax = 95;  // longer lines are cut

struct Event {
  uint32_t ms = 0;     // millis() when it was added
  uint32_t epoch = 0;  // Unix time then, 0 while the time wasn't known
  char text[kEventTextMax + 1] = {};
};

class EventLog {
 public:
  // Adds a line (without its newline; one at the end is dropped). Empty lines
  // are ignored. The oldest line goes when the log is full.
  void add(uint32_t ms, uint32_t epoch, const char* text, size_t len);

  size_t size() const { return size_; }
  const Event& at(size_t i) const;  // 0 = the oldest kept
  uint32_t total() const { return total_; }  // lines added since the start, cleared ones included
  void clear();

 private:
  Event events_[kEventLogSize];
  size_t first_ = 0;
  size_t size_ = 0;
  uint32_t total_ = 0;
};

// Writes to `next` and adds every complete line to `log`, with the time from
// `clock`.
class LogOut : public Out {
 public:
  using Clock = void (*)(uint32_t& ms, uint32_t& epoch);
  LogOut(Out& next, EventLog& log, Clock clock) : next_(next), log_(log), clock_(clock) {}
  void write(const char* data, size_t len) override;

 private:
  Out& next_;
  EventLog& log_;
  Clock clock_;
  char line_[kEventTextMax + 1] = {};
  size_t len_ = 0;
};

}  // namespace sf
