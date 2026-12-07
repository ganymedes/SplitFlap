#pragma once

// Test flaps, for finding problems: for a while, one module or the whole row
// shows test flaps instead of the display's text. The master asks flapFor()
// what each module should show.
//
// A module test (by chip ID) wins over a row test. Starting a row test ends
// the module tests. Every test ends by itself after kMaxTestMs at the latest.

#include <stddef.h>
#include <stdint.h>

#include <vector>

namespace sf {

constexpr uint32_t kMaxTestMs = 10u * 60u * 1000u;
constexpr size_t kMaxModuleTests = 16;

enum class RowTest : uint8_t {
  None = 0,
  AllFlaps = 1,   // every module shows flap 0, 1, ... 44, one step at a time, then the test ends
  SameFlap = 2,   // every module shows one flap
  Positions = 3,  // every module shows the last digit of its position (0 = leftmost)
};

const char* rowTestName(RowTest test);  // "flaps", "same", "positions" ("" for None)

struct ModuleTest {
  uint32_t chipId = 0;
  uint8_t flap = 0;
  uint32_t blankUntilMs = 0;  // shows the blank flap until then
  uint32_t endMs = 0;
  bool blankNow = false;      // as of the last update()
};

class FlapTest {
 public:
  // The module shows `flap` for `ms`, after the blank flap for `blankMs` (0:
  // none). Replaces an earlier test of that module. With kMaxModuleTests
  // modules tested, the oldest test ends.
  void startModule(uint32_t chipId, uint8_t flap, uint32_t blankMs, uint32_t ms, uint32_t nowMs);

  // Row tests, for the places 0 to width - 1.
  void startAllFlaps(uint8_t width, uint32_t stepMs, uint32_t nowMs);
  void startSameFlap(uint8_t width, uint8_t flap, uint32_t ms, uint32_t nowMs);
  void startPositions(uint8_t width, uint32_t ms, uint32_t nowMs);

  // Ends every test.
  void stop();

  // Call often. Moves the tests on (blank flap to test flap, the next step of
  // AllFlaps) and ends those whose time is up. Returns true if what a module
  // should show changed since the last call, including starts and stops.
  bool update(uint32_t nowMs);

  bool active() const { return row_ != RowTest::None || !modules_.empty(); }

  // The flap the module should show for a test, or kUnknownFlap if it isn't
  // tested (it shows the display's flap). `position` may be kNoPosition.
  uint8_t flapFor(uint32_t chipId, uint8_t position) const;

  RowTest row() const { return row_; }
  uint8_t rowFlap() const { return rowFlap_; }  // AllFlaps, SameFlap: the flap shown now
  const std::vector<ModuleTest>& modules() const { return modules_; }

  // Until the last test ends.
  uint32_t msLeft(uint32_t nowMs) const;

  // The chip IDs of the modules whose test ended since the last call. Modules
  // without a position get no flap from the display, so the master sends them
  // the blank flap.
  std::vector<uint32_t> takeEnded();

 private:
  void startRow(RowTest test, uint8_t width, uint32_t ms, uint32_t nowMs);
  void endModuleTests();

  RowTest row_ = RowTest::None;
  uint8_t width_ = 0;
  uint8_t rowFlap_ = 0;
  uint32_t rowStartMs_ = 0;
  uint32_t rowEndMs_ = 0;
  uint32_t stepMs_ = 1;
  std::vector<ModuleTest> modules_;
  std::vector<uint32_t> ended_;
  bool changed_ = false;
};

}  // namespace sf
