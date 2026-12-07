#include <unity.h>

#include "FlapSet.h"
#include "FlapTest.h"
#include "ModuleConfig.h"
#include "Protocol.h"

using sf::FlapTest;
using sf::RowTest;

void setUp() {}
void tearDown() {}

static const uint8_t U = sf::kUnknownFlap;

static void test_nothing_tested() {
  FlapTest t;
  TEST_ASSERT_FALSE(t.active());
  TEST_ASSERT_FALSE(t.update(0));
  TEST_ASSERT_EQUAL_UINT8(U, t.flapFor(0xA1, 0));
  TEST_ASSERT_EQUAL_UINT32(0, t.msLeft(0));
  t.stop();
  TEST_ASSERT_FALSE(t.update(0));
}

static void test_module_test_with_blank_first() {
  FlapTest t;
  t.startModule(0xA1, 5, 3000, 10000, 1000);
  TEST_ASSERT_TRUE(t.active());
  TEST_ASSERT_TRUE(t.update(1000));
  TEST_ASSERT_EQUAL_UINT8(sf::kBlankFlap, t.flapFor(0xA1, 2));
  TEST_ASSERT_EQUAL_UINT8(U, t.flapFor(0xB2, 3));  // another module
  TEST_ASSERT_EQUAL_UINT32(13000, t.msLeft(1000));

  TEST_ASSERT_FALSE(t.update(3999));
  TEST_ASSERT_TRUE(t.update(4000));  // blank over
  TEST_ASSERT_EQUAL_UINT8(5, t.flapFor(0xA1, 2));
  TEST_ASSERT_FALSE(t.update(5000));
  TEST_ASSERT_TRUE(t.takeEnded().empty());

  TEST_ASSERT_TRUE(t.update(14000));  // over
  TEST_ASSERT_FALSE(t.active());
  TEST_ASSERT_EQUAL_UINT8(U, t.flapFor(0xA1, 2));
  std::vector<uint32_t> ended = t.takeEnded();
  TEST_ASSERT_EQUAL_size_t(1, ended.size());
  TEST_ASSERT_EQUAL_UINT32(0xA1, ended[0]);
  TEST_ASSERT_TRUE(t.takeEnded().empty());
}

static void test_module_test_replaces_and_is_capped() {
  FlapTest t;
  t.startModule(0xA1, 5, 0, 1000, 0);
  t.startModule(0xA1, 7, 0, 2000, 500);  // the same module again
  t.update(500);
  TEST_ASSERT_EQUAL_size_t(1, t.modules().size());
  TEST_ASSERT_EQUAL_UINT8(7, t.flapFor(0xA1, sf::kNoPosition));
  TEST_ASSERT_FALSE(t.update(1500));  // the first one's end doesn't count any more
  TEST_ASSERT_TRUE(t.takeEnded().empty());

  t.startModule(0xB2, 1, 0, 0xFFFFFFFF, 0);
  TEST_ASSERT_EQUAL_UINT32(sf::kMaxTestMs, t.msLeft(0));

  FlapTest many;
  for (uint32_t chip = 1; chip <= sf::kMaxModuleTests + 1; chip++) many.startModule(chip, 1, 0, 1000, 0);
  TEST_ASSERT_EQUAL_size_t(sf::kMaxModuleTests, many.modules().size());
  TEST_ASSERT_EQUAL_UINT8(U, many.flapFor(1, 0));  // the oldest went
  std::vector<uint32_t> ended = many.takeEnded();
  TEST_ASSERT_EQUAL_size_t(1, ended.size());
  TEST_ASSERT_EQUAL_UINT32(1, ended[0]);
}

static void test_all_flaps_steps_through_and_ends() {
  FlapTest t;
  t.startAllFlaps(10, 2000, 100);
  TEST_ASSERT_TRUE(t.update(100));
  TEST_ASSERT_EQUAL(RowTest::AllFlaps, t.row());
  TEST_ASSERT_EQUAL_UINT8(0, t.flapFor(0xA1, 0));
  TEST_ASSERT_EQUAL_UINT8(0, t.flapFor(0xA1, 9));
  TEST_ASSERT_EQUAL_UINT8(U, t.flapFor(0xA1, 10));  // outside the row
  TEST_ASSERT_EQUAL_UINT8(U, t.flapFor(0xA1, sf::kNoPosition));

  TEST_ASSERT_FALSE(t.update(2099));
  TEST_ASSERT_TRUE(t.update(2100));
  TEST_ASSERT_EQUAL_UINT8(1, t.rowFlap());
  TEST_ASSERT_TRUE(t.update(100 + 44 * 2000));
  TEST_ASSERT_EQUAL_UINT8(44, t.flapFor(0xA1, 3));
  TEST_ASSERT_EQUAL_UINT32(2000, t.msLeft(100 + 44 * 2000));
  TEST_ASSERT_TRUE(t.update(100 + 45 * 2000));
  TEST_ASSERT_FALSE(t.active());
  TEST_ASSERT_EQUAL_UINT8(U, t.flapFor(0xA1, 3));
}

static void test_same_flap_and_positions() {
  FlapTest t;
  t.startSameFlap(10, 12, 5000, 0);
  t.update(0);
  TEST_ASSERT_EQUAL_UINT8(12, t.flapFor(0xA1, 0));
  TEST_ASSERT_TRUE(t.update(5000));
  TEST_ASSERT_EQUAL_UINT8(U, t.flapFor(0xA1, 0));

  t.startPositions(12, 5000, 0);
  t.update(0);
  TEST_ASSERT_EQUAL_UINT8(sf::kFirstDigitFlap + 0, t.flapFor(0xA1, 0));
  TEST_ASSERT_EQUAL_UINT8(sf::kFirstDigitFlap + 7, t.flapFor(0xA1, 7));
  TEST_ASSERT_EQUAL_UINT8(sf::kFirstDigitFlap + 1, t.flapFor(0xA1, 11));
  TEST_ASSERT_EQUAL_UINT8(U, t.flapFor(0xA1, 12));
  TEST_ASSERT_EQUAL_STRING("positions", sf::rowTestName(t.row()));
}

static void test_module_wins_and_row_ends_module_tests() {
  FlapTest t;
  t.startSameFlap(10, 12, 60000, 0);
  t.startModule(0xA1, 3, 0, 60000, 0);
  t.update(0);
  TEST_ASSERT_EQUAL_UINT8(3, t.flapFor(0xA1, 1));
  TEST_ASSERT_EQUAL_UINT8(12, t.flapFor(0xB2, 2));

  t.startPositions(10, 60000, 10);
  TEST_ASSERT_TRUE(t.update(10));
  TEST_ASSERT_EQUAL_UINT8(sf::kFirstDigitFlap + 1, t.flapFor(0xA1, 1));
  TEST_ASSERT_EQUAL_size_t(1, t.takeEnded().size());

  t.startModule(0xA1, 3, 0, 60000, 20);
  t.update(20);
  t.stop();
  TEST_ASSERT_TRUE(t.update(30));
  TEST_ASSERT_FALSE(t.active());
  TEST_ASSERT_EQUAL_UINT8(U, t.flapFor(0xA1, 1));
  TEST_ASSERT_EQUAL_UINT8(U, t.flapFor(0xB2, 2));
  TEST_ASSERT_EQUAL_size_t(1, t.takeEnded().size());
}

static void test_millis_wrap() {
  FlapTest t;
  const uint32_t start = 0xFFFFF000u;
  t.startModule(0xA1, 5, 0, 0x2000, start);
  t.update(start);
  TEST_ASSERT_FALSE(t.update(0x00000100u));  // past the wrap, not over yet
  TEST_ASSERT_EQUAL_UINT8(5, t.flapFor(0xA1, 0));
  TEST_ASSERT_TRUE(t.update(0x00001000u));
  TEST_ASSERT_FALSE(t.active());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_nothing_tested);
  RUN_TEST(test_module_test_with_blank_first);
  RUN_TEST(test_module_test_replaces_and_is_capped);
  RUN_TEST(test_all_flaps_steps_through_and_ends);
  RUN_TEST(test_same_flap_and_positions);
  RUN_TEST(test_module_wins_and_row_ends_module_tests);
  RUN_TEST(test_millis_wrap);
  return UNITY_END();
}
