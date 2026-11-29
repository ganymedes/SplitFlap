#include <unity.h>

#include "StatusLed.h"

using sf::LedPattern;
using sf::ledLit;
using sf::ledPatternFor;

void setUp() {}
void tearDown() {}

static void test_pattern_priority() {
  TEST_ASSERT_TRUE(ledPatternFor(false, false) == LedPattern::Off);
  TEST_ASSERT_TRUE(ledPatternFor(false, true) == LedPattern::SlowBlink);
  TEST_ASSERT_TRUE(ledPatternFor(true, false) == LedPattern::FastBlink);
  TEST_ASSERT_TRUE(ledPatternFor(true, true) == LedPattern::FastBlink);  // stalled comes first
}

static void test_off_is_never_lit() {
  for (uint32_t ms = 0; ms < 5000; ms += 50) TEST_ASSERT_FALSE(ledLit(LedPattern::Off, ms));
}

static void test_slow_blink() {
  TEST_ASSERT_TRUE(ledLit(LedPattern::SlowBlink, 0));
  TEST_ASSERT_TRUE(ledLit(LedPattern::SlowBlink, 999));
  TEST_ASSERT_FALSE(ledLit(LedPattern::SlowBlink, 1000));
  TEST_ASSERT_FALSE(ledLit(LedPattern::SlowBlink, 1999));
  TEST_ASSERT_TRUE(ledLit(LedPattern::SlowBlink, 2000));
}

static void test_fast_blink() {
  int changes = 0;
  bool last = ledLit(LedPattern::FastBlink, 0);
  for (uint32_t ms = 1; ms < 1000; ms++) {
    const bool lit = ledLit(LedPattern::FastBlink, ms);
    if (lit != last) changes++;
    last = lit;
  }
  TEST_ASSERT_EQUAL_INT(7, changes);  // 4 flashes a second: on/off 8 times, the first at 0
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_pattern_priority);
  RUN_TEST(test_off_is_never_lit);
  RUN_TEST(test_slow_blink);
  RUN_TEST(test_fast_blink);
  return UNITY_END();
}
