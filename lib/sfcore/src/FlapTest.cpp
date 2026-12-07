#include "FlapTest.h"

#include "FlapSet.h"
#include "ModuleConfig.h"
#include "Protocol.h"

namespace sf {

namespace {

// Whether `t` has come, also across the wrap of the millisecond counter.
bool reached(uint32_t nowMs, uint32_t t) { return static_cast<int32_t>(nowMs - t) >= 0; }

uint32_t capped(uint32_t ms) { return ms > kMaxTestMs ? kMaxTestMs : ms; }

}  // namespace

const char* rowTestName(RowTest test) {
  switch (test) {
    case RowTest::None: return "";
    case RowTest::AllFlaps: return "flaps";
    case RowTest::SameFlap: return "same";
    case RowTest::Positions: return "positions";
  }
  return "";
}

void FlapTest::startModule(uint32_t chipId, uint8_t flap, uint32_t blankMs, uint32_t ms, uint32_t nowMs) {
  for (auto it = modules_.begin(); it != modules_.end(); ++it) {
    if (it->chipId == chipId) {
      modules_.erase(it);
      break;
    }
  }
  if (modules_.size() >= kMaxModuleTests) {
    ended_.push_back(modules_.front().chipId);
    modules_.erase(modules_.begin());
  }
  ModuleTest t;
  t.chipId = chipId;
  t.flap = flap;
  blankMs = capped(blankMs);
  t.blankUntilMs = nowMs + blankMs;
  t.endMs = nowMs + blankMs + capped(ms);
  t.blankNow = blankMs > 0;
  modules_.push_back(t);
  changed_ = true;
}

void FlapTest::endModuleTests() {
  for (const ModuleTest& t : modules_) ended_.push_back(t.chipId);
  modules_.clear();
}

void FlapTest::startRow(RowTest test, uint8_t width, uint32_t ms, uint32_t nowMs) {
  endModuleTests();
  row_ = test;
  width_ = width;
  rowStartMs_ = nowMs;
  rowEndMs_ = nowMs + capped(ms);
  changed_ = true;
}

void FlapTest::startAllFlaps(uint8_t width, uint32_t stepMs, uint32_t nowMs) {
  if (stepMs == 0) stepMs = 1;
  if (stepMs > kMaxTestMs / kFlapCount) stepMs = kMaxTestMs / kFlapCount;
  stepMs_ = stepMs;
  rowFlap_ = 0;
  startRow(RowTest::AllFlaps, width, stepMs * kFlapCount, nowMs);
}

void FlapTest::startSameFlap(uint8_t width, uint8_t flap, uint32_t ms, uint32_t nowMs) {
  rowFlap_ = flap;
  startRow(RowTest::SameFlap, width, ms, nowMs);
}

void FlapTest::startPositions(uint8_t width, uint32_t ms, uint32_t nowMs) {
  startRow(RowTest::Positions, width, ms, nowMs);
}

void FlapTest::stop() {
  if (!active()) return;
  endModuleTests();
  row_ = RowTest::None;
  changed_ = true;
}

bool FlapTest::update(uint32_t nowMs) {
  bool changed = changed_;
  changed_ = false;

  if (row_ != RowTest::None) {
    if (reached(nowMs, rowEndMs_)) {
      row_ = RowTest::None;
      changed = true;
    } else if (row_ == RowTest::AllFlaps) {
      const uint32_t step = (nowMs - rowStartMs_) / stepMs_;
      const uint8_t flap = static_cast<uint8_t>(step < kFlapCount ? step : kFlapCount - 1);
      if (flap != rowFlap_) {
        rowFlap_ = flap;
        changed = true;
      }
    }
  }

  for (auto it = modules_.begin(); it != modules_.end();) {
    if (reached(nowMs, it->endMs)) {
      ended_.push_back(it->chipId);
      it = modules_.erase(it);
      changed = true;
      continue;
    }
    const bool blank = !reached(nowMs, it->blankUntilMs);
    if (blank != it->blankNow) {
      it->blankNow = blank;
      changed = true;
    }
    ++it;
  }
  return changed;
}

uint8_t FlapTest::flapFor(uint32_t chipId, uint8_t position) const {
  for (const ModuleTest& t : modules_) {
    if (t.chipId == chipId) return t.blankNow ? kBlankFlap : t.flap;
  }
  if (row_ == RowTest::None || position == kNoPosition || position >= width_) return kUnknownFlap;
  if (row_ == RowTest::Positions) return static_cast<uint8_t>(kFirstDigitFlap + position % 10);
  return rowFlap_;
}

uint32_t FlapTest::msLeft(uint32_t nowMs) const {
  uint32_t left = 0;
  auto until = [&](uint32_t endMs) {
    if (!reached(nowMs, endMs) && endMs - nowMs > left) left = endMs - nowMs;
  };
  if (row_ != RowTest::None) until(rowEndMs_);
  for (const ModuleTest& t : modules_) until(t.endMs);
  return left;
}

std::vector<uint32_t> FlapTest::takeEnded() {
  std::vector<uint32_t> out;
  out.swap(ended_);
  return out;
}

}  // namespace sf
