#include <unity.h>

#include <string>

#include "EventLog.h"

using sf::EventLog;
using sf::LogOut;

void setUp() {}
void tearDown() {}

static void add(EventLog& log, const std::string& s, uint32_t ms = 0) { log.add(ms, 0, s.c_str(), s.size()); }

static void test_keeps_lines_in_order() {
  EventLog log;
  TEST_ASSERT_EQUAL_size_t(0, log.size());
  add(log, "one\n", 10);
  add(log, "two", 20);
  add(log, "\n");  // empty: ignored
  TEST_ASSERT_EQUAL_size_t(2, log.size());
  TEST_ASSERT_EQUAL_UINT32(2, log.total());
  TEST_ASSERT_EQUAL_STRING("one", log.at(0).text);
  TEST_ASSERT_EQUAL_UINT32(10, log.at(0).ms);
  TEST_ASSERT_EQUAL_STRING("two", log.at(1).text);
}

static void test_drops_the_oldest_when_full() {
  EventLog log;
  for (size_t i = 0; i < sf::kEventLogSize + 3; i++) add(log, "line " + std::to_string(i));
  TEST_ASSERT_EQUAL_size_t(sf::kEventLogSize, log.size());
  TEST_ASSERT_EQUAL_UINT32(sf::kEventLogSize + 3, log.total());
  TEST_ASSERT_EQUAL_STRING("line 3", log.at(0).text);
  TEST_ASSERT_EQUAL_STRING(("line " + std::to_string(sf::kEventLogSize + 2)).c_str(),
                           log.at(sf::kEventLogSize - 1).text);

  log.clear();
  TEST_ASSERT_EQUAL_size_t(0, log.size());
  TEST_ASSERT_EQUAL_UINT32(sf::kEventLogSize + 3, log.total());  // keeps counting
  add(log, "after");
  TEST_ASSERT_EQUAL_STRING("after", log.at(0).text);
}

static void test_cuts_long_lines() {
  EventLog log;
  add(log, std::string(200, 'x'));
  TEST_ASSERT_EQUAL_size_t(sf::kEventTextMax, std::string(log.at(0).text).size());
}

static void fakeClock(uint32_t& ms, uint32_t& epoch) {
  ms = 1234;
  epoch = 1765000000;
}

static void test_log_out_splits_lines_and_forwards() {
  EventLog log;
  sf::StringOut serial;
  LogOut out(serial, log, fakeClock);
  out.print("Bus: module ");
  out.printf("%06X found\nMotor", 0xA1B2C3u);
  TEST_ASSERT_EQUAL_size_t(1, log.size());
  TEST_ASSERT_EQUAL_STRING("Bus: module A1B2C3 found", log.at(0).text);
  TEST_ASSERT_EQUAL_UINT32(1234, log.at(0).ms);
  TEST_ASSERT_EQUAL_UINT32(1765000000, log.at(0).epoch);
  out.println(": stalled");
  TEST_ASSERT_EQUAL_STRING("Motor: stalled", log.at(1).text);
  TEST_ASSERT_EQUAL_STRING("Bus: module A1B2C3 found\nMotor: stalled\n", serial.text.c_str());

  out.println(std::string(150, 'y').c_str());  // cut, and the next line starts clean
  out.println("next");
  TEST_ASSERT_EQUAL_size_t(sf::kEventTextMax, std::string(log.at(2).text).size());
  TEST_ASSERT_EQUAL_STRING("next", log.at(3).text);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_keeps_lines_in_order);
  RUN_TEST(test_drops_the_oldest_when_full);
  RUN_TEST(test_cuts_long_lines);
  RUN_TEST(test_log_out_splits_lines_and_forwards);
  return UNITY_END();
}
