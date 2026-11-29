#include <unity.h>

#include <string>
#include <vector>

#include "ModuleConfig.h"
#include "RowOrder.h"

using sf::kNoPosition;
using sf::parseOrder;

void setUp() {}
void tearDown() {}

static void test_letters() {
  TEST_ASSERT_EQUAL_CHAR('A', sf::orderLetter(0));
  TEST_ASSERT_EQUAL_CHAR('Z', sf::orderLetter(25));
  TEST_ASSERT_EQUAL_CHAR('0', sf::orderLetter(26));
  TEST_ASSERT_EQUAL_CHAR('9', sf::orderLetter(35));
  TEST_ASSERT_EQUAL_CHAR(0, sf::orderLetter(36));
}

static void test_order() {
  std::vector<uint8_t> pos;
  uint8_t width = 0;
  // Module 0 shows A, 1 shows B, 2 shows C; seen as C A B
  TEST_ASSERT_EQUAL_STRING("", parseOrder("CAB", 3, pos, width).c_str());
  TEST_ASSERT_EQUAL_size_t(3, pos.size());
  TEST_ASSERT_EQUAL_UINT8(1, pos[0]);
  TEST_ASSERT_EQUAL_UINT8(2, pos[1]);
  TEST_ASSERT_EQUAL_UINT8(0, pos[2]);
  TEST_ASSERT_EQUAL_UINT8(3, width);
}

static void test_gaps_lowercase_spaces_and_left_out_modules() {
  std::vector<uint8_t> pos;
  uint8_t width = 0;
  TEST_ASSERT_EQUAL_STRING("", parseOrder("b - a -", 3, pos, width).c_str());
  TEST_ASSERT_EQUAL_UINT8(2, pos[0]);
  TEST_ASSERT_EQUAL_UINT8(0, pos[1]);
  TEST_ASSERT_EQUAL_UINT8(kNoPosition, pos[2]);  // C wasn't typed
  TEST_ASSERT_EQUAL_UINT8(4, width);
}

static void test_problems() {
  std::vector<uint8_t> pos = {7};
  uint8_t width = 9;
  TEST_ASSERT_EQUAL_STRING("no module shows \"D\"", parseOrder("ABD", 3, pos, width).c_str());
  TEST_ASSERT_EQUAL_STRING("\"A\" is there twice", parseOrder("ABA", 3, pos, width).c_str());
  TEST_ASSERT_EQUAL_STRING("no module shows \"?\"", parseOrder("A?", 3, pos, width).c_str());
  TEST_ASSERT_EQUAL_STRING("type the letters from left to right", parseOrder("  ", 3, pos, width).c_str());
  TEST_ASSERT_EQUAL_STRING("too many places (at most 112)", parseOrder(std::string(113, '-'), 3, pos, width).c_str());
  TEST_ASSERT_EQUAL_STRING("", parseOrder(std::string(112, '-'), 3, pos, width).c_str());
  TEST_ASSERT_EQUAL_UINT8(112, width);
}

static void test_nothing_changes_on_a_problem() {
  std::vector<uint8_t> pos = {7};
  uint8_t width = 9;
  parseOrder("AA", 2, pos, width);
  TEST_ASSERT_EQUAL_size_t(1, pos.size());
  TEST_ASSERT_EQUAL_UINT8(7, pos[0]);
  TEST_ASSERT_EQUAL_UINT8(9, width);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_letters);
  RUN_TEST(test_order);
  RUN_TEST(test_gaps_lowercase_spaces_and_left_out_modules);
  RUN_TEST(test_problems);
  RUN_TEST(test_nothing_changes_on_a_problem);
  return UNITY_END();
}
