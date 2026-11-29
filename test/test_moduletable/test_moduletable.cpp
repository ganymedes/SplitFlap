#include <unity.h>

#include "ModuleTable.h"

using sf::BusModule;
using sf::ModuleStatus;
using sf::ModuleTable;

static const sf::ReplyKind S = sf::ReplyKind::Status;

void setUp() {}
void tearDown() {}

static ModuleStatus module(uint32_t chip, uint8_t position) {
  ModuleStatus s;
  s.chipId = chip;
  s.position = position;
  return s;
}

static void test_add_and_update_by_chip() {
  ModuleTable t;
  t.answered(0x41, S, module(0xA1, sf::kNoPosition), 100);
  t.answered(0x0A, S, module(0xB2, 2), 110);
  TEST_ASSERT_EQUAL_size_t(2, t.size());

  // A1 moved to 0x09 and got position 1: still one entry
  t.answered(0x09, S, module(0xA1, 1), 200);
  TEST_ASSERT_EQUAL_size_t(2, t.size());
  const BusModule* a = t.findChip(0xA1);
  TEST_ASSERT_NOT_NULL(a);
  TEST_ASSERT_EQUAL_UINT8(0x09, a->address);
  TEST_ASSERT_EQUAL_UINT8(1, a->status.position);
  TEST_ASSERT_EQUAL_UINT32(200, a->lastSeenMs);
  TEST_ASSERT_TRUE(t.liveAt(0x09));
  TEST_ASSERT_FALSE(t.liveAt(0x41));
  TEST_ASSERT_EQUAL_PTR(a, t.findPosition(1));
  TEST_ASSERT_NULL(t.findPosition(5));
  TEST_ASSERT_NULL(t.findChip(0xC3));
}

static void test_missing_after_three_polls_without_answer() {
  ModuleTable t;
  t.answered(0x0A, S, module(0xB2, 2), 0);
  t.noAnswer(0x0A);
  t.noAnswer(0x0A);
  TEST_ASSERT_FALSE(t.findChip(0xB2)->missing());
  t.noAnswer(0x0A);
  TEST_ASSERT_TRUE(t.findChip(0xB2)->missing());
  TEST_ASSERT_FALSE(t.liveAt(0x0A));

  t.answered(0x0A, S, module(0xB2, 2), 500);  // back
  TEST_ASSERT_FALSE(t.findChip(0xB2)->missing());
}

static void test_another_module_at_the_address() {
  ModuleTable t;
  t.answered(0x0A, S, module(0xB2, 2), 0);
  t.answered(0x0A, S, module(0xC3, 2), 10);  // B2 isn't there any more
  TEST_ASSERT_TRUE(t.findChip(0xB2)->missing());
  TEST_ASSERT_FALSE(t.findChip(0xC3)->missing());
  TEST_ASSERT_EQUAL_UINT32(0xC3, t.findPosition(2)->status.chipId);  // the one that answers
}

static void test_position_taken() {
  ModuleTable t;
  t.answered(0x0A, S, module(0xB2, 2), 0);
  TEST_ASSERT_TRUE(t.positionTaken(2, 0xA1));
  TEST_ASSERT_FALSE(t.positionTaken(2, 0xB2));  // itself
  TEST_ASSERT_FALSE(t.positionTaken(3, 0xA1));
  for (int i = 0; i < 3; i++) t.noAnswer(0x0A);
  TEST_ASSERT_FALSE(t.positionTaken(2, 0xA1));  // missing
}

static void test_status_and_info_merge() {
  ModuleTable t;
  ModuleStatus info;
  info.chipId = 0xA1;
  info.zeroOffset = 77;
  info.buildId = 0x1234;
  t.answered(0x41, sf::ReplyKind::Info, info, 0);  // info first: a new entry without status
  const BusModule* a = t.findChip(0xA1);
  TEST_ASSERT_TRUE(a->hasInfo);
  TEST_ASSERT_FALSE(a->hasStatus);
  TEST_ASSERT_EQUAL_UINT8(sf::kNoPosition, a->status.position);

  t.answered(0x41, S, module(0xA1, 3), 10);
  a = t.findChip(0xA1);
  TEST_ASSERT_TRUE(a->hasStatus);
  TEST_ASSERT_EQUAL_UINT8(3, a->status.position);
  TEST_ASSERT_EQUAL_UINT16(77, a->status.zeroOffset);  // kept from the info reply
  TEST_ASSERT_EQUAL_UINT32(0x1234, a->status.buildId);

  ModuleStatus info2 = info;
  info2.zeroOffset = 80;
  t.answered(0x41, sf::ReplyKind::Info, info2, 20);
  a = t.findChip(0xA1);
  TEST_ASSERT_EQUAL_UINT16(80, a->status.zeroOffset);
  TEST_ASSERT_EQUAL_UINT8(3, a->status.position);  // kept from the status reply
  TEST_ASSERT_EQUAL_size_t(1, t.size());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_add_and_update_by_chip);
  RUN_TEST(test_missing_after_three_polls_without_answer);
  RUN_TEST(test_another_module_at_the_address);
  RUN_TEST(test_position_taken);
  RUN_TEST(test_status_and_info_merge);
  return UNITY_END();
}
