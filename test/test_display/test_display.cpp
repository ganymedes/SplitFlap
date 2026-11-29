#include <unity.h>

#include <string.h>
#include <time.h>

#include "../SfTestHelpers.h"
#include "DisplayEngine.h"

using sf::Align;
using sf::Content;
using sf::ContentKind;
using sf::DisplayEngine;
using sftest::show;

void setUp() {}
void tearDown() {}

static Content text(const char* t, Align a = Align::Center) {
  Content c;
  c.text = t;
  c.align = a;
  return c;
}

static Content clock(const char* format) {
  Content c;
  c.kind = ContentKind::Clock;
  c.text = format;
  return c;
}

static struct tm at(int hour, int minute, int second = 0) {
  struct tm t;
  memset(&t, 0, sizeof(t));
  t.tm_year = 126;  // 2026
  t.tm_mon = 10;    // November
  t.tm_mday = 29;
  t.tm_hour = hour;
  t.tm_min = minute;
  t.tm_sec = second;
  return t;
}

static void test_first_update_shows_the_content() {
  DisplayEngine d;
  d.show(text("Hello"), 0);
  TEST_ASSERT_TRUE(d.update(0, nullptr));
  TEST_ASSERT_EQUAL_STRING("  HELLO   ", show(d.line()).c_str());
  TEST_ASSERT_FALSE(d.update(10, nullptr));  // nothing changed
}

static void test_empty_engine_shows_blank() {
  DisplayEngine d;
  TEST_ASSERT_TRUE(d.update(0, nullptr));
  TEST_ASSERT_EQUAL_STRING("          ", show(d.line()).c_str());
}

static void test_pages_change_every_page_ms() {
  DisplayEngine d;
  d.setPageMs(6000);
  d.show(text("Hello|World|Third"), 1000);
  d.update(1000, nullptr);
  TEST_ASSERT_EQUAL_STRING("  HELLO   ", show(d.line()).c_str());
  TEST_ASSERT_EQUAL_size_t(3, d.pages().size());
  TEST_ASSERT_FALSE(d.update(6999, nullptr));
  TEST_ASSERT_TRUE(d.update(7000, nullptr));
  TEST_ASSERT_EQUAL_STRING("  WORLD   ", show(d.line()).c_str());
  TEST_ASSERT_TRUE(d.update(13000, nullptr));
  TEST_ASSERT_EQUAL_STRING("  THIRD   ", show(d.line()).c_str());
  TEST_ASSERT_TRUE(d.update(19000, nullptr));  // back to the first page
  TEST_ASSERT_EQUAL_STRING("  HELLO   ", show(d.line()).c_str());
  TEST_ASSERT_EQUAL_size_t(0, d.pageIndex());
}

static void test_temporary_content_returns_to_the_permanent() {
  DisplayEngine d;
  d.show(text("Base"), 0);
  d.update(0, nullptr);
  d.showFor(text("Hi"), 5, 1000);
  TEST_ASSERT_TRUE(d.update(1000, nullptr));
  TEST_ASSERT_EQUAL_STRING("    HI    ", show(d.line()).c_str());
  TEST_ASSERT_TRUE(d.temporaryActive());
  TEST_ASSERT_EQUAL_UINT32(2000, d.temporaryLeftMs(4000));
  TEST_ASSERT_FALSE(d.update(5999, nullptr));
  TEST_ASSERT_TRUE(d.update(6000, nullptr));
  TEST_ASSERT_EQUAL_STRING("   BASE   ", show(d.line()).c_str());
  TEST_ASSERT_FALSE(d.temporaryActive());
}

static void test_show_replaces_a_temporary_content() {
  DisplayEngine d;
  d.show(text("Base"), 0);
  d.showFor(text("Hi"), 60, 0);
  d.show(text("New"), 100);
  d.update(100, nullptr);
  TEST_ASSERT_EQUAL_STRING("   NEW    ", show(d.line()).c_str());
  TEST_ASSERT_FALSE(d.temporaryActive());
  TEST_ASSERT_TRUE(d.update(100000, nullptr) == false);  // no timer brings "Hi" back
}

static void test_show_for_zero_seconds_is_permanent() {
  DisplayEngine d;
  d.showFor(text("Hi"), 0, 0);
  TEST_ASSERT_FALSE(d.temporaryActive());
  TEST_ASSERT_EQUAL_STRING("Hi", d.permanent().text.c_str());
}

static void test_clock() {
  DisplayEngine d;
  d.show(clock("%H:%M"), 0);
  struct tm t = at(9, 5, 0);
  TEST_ASSERT_TRUE(d.update(0, &t));
  TEST_ASSERT_EQUAL_STRING("  09:05   ", show(d.line()).c_str());
  t = at(9, 5, 30);
  TEST_ASSERT_FALSE(d.update(1000, &t));  // same minute
  t = at(9, 6, 0);
  TEST_ASSERT_TRUE(d.update(2000, &t));
  TEST_ASSERT_EQUAL_STRING("  09:06   ", show(d.line()).c_str());
}

static void test_clock_without_time() {
  DisplayEngine d;
  d.show(clock("%H:%M"), 0);
  d.update(0, nullptr);
  TEST_ASSERT_EQUAL_STRING(" NO TIME  ", show(d.line()).c_str());
}

static void test_clock_with_two_pages() {
  DisplayEngine d;
  d.setPageMs(6000);
  d.show(clock("%H:%M|%d.%m.%Y"), 0);
  struct tm t = at(9, 5);
  d.update(0, &t);
  TEST_ASSERT_EQUAL_STRING("  09:05   ", show(d.line()).c_str());
  d.update(6000, &t);
  TEST_ASSERT_EQUAL_STRING("29.11.2026", show(d.line()).c_str());
  t = at(9, 6);
  d.update(7000, &t);  // the minute changes on the date page: stay on it
  TEST_ASSERT_EQUAL_STRING("29.11.2026", show(d.line()).c_str());
}

static void test_width_and_flap_set_changes() {
  DisplayEngine d;
  d.show(text("$"), 0);
  d.update(0, nullptr);
  TEST_ASSERT_EQUAL_STRING("          ", show(d.line()).c_str());  // no $ flap in the umlaut set
  d.setFlapSet(sf::FlapSetVariant::Symbols);
  TEST_ASSERT_TRUE(d.update(1, nullptr));
  TEST_ASSERT_EQUAL_STRING("    $     ", show(d.line(), sf::FlapSetVariant::Symbols).c_str());
  d.setWidth(4);
  TEST_ASSERT_TRUE(d.update(2, nullptr));
  TEST_ASSERT_EQUAL_size_t(4, d.line().size());
}

static void test_render_for_previews() {
  std::vector<sf::Line> pages =
      DisplayEngine::render(text("Hello world", Align::Left), 5, sf::FlapSetVariant::Umlauts, nullptr);
  TEST_ASSERT_EQUAL_size_t(2, pages.size());
  TEST_ASSERT_EQUAL_STRING("HELLO", show(pages[0]).c_str());
  TEST_ASSERT_EQUAL_STRING("WORLD", show(pages[1]).c_str());
}

static void test_millis_wrap() {
  DisplayEngine d;
  d.setPageMs(6000);
  const uint32_t start = 0xFFFFF000u;  // 4 s before millis() wraps
  d.show(text("A|B"), start);
  d.update(start, nullptr);
  TEST_ASSERT_TRUE(d.update(start + 6000, nullptr));  // wrapped past 0
  TEST_ASSERT_EQUAL_STRING("    B     ", show(d.line()).c_str());
}

static void test_ip_address_text() {
  TEST_ASSERT_EQUAL_STRING("10.0.0.5", sf::ipAddressText("10.0.0.5", 10).c_str());
  TEST_ASSERT_EQUAL_STRING("172.16.|11.226", sf::ipAddressText("172.16.11.226", 10).c_str());
  TEST_ASSERT_EQUAL_STRING("255.255.|255.255", sf::ipAddressText("255.255.255.255", 8).c_str());
  TEST_ASSERT_EQUAL_STRING("192.|168.|1.|20", sf::ipAddressText("192.168.1.20", 4).c_str());

  // Each part fits on one page, centered
  std::vector<sf::Line> pages = DisplayEngine::render(text(sf::ipAddressText("172.16.11.226", 10).c_str()),
                                                      10, sf::FlapSetVariant::Umlauts, nullptr);
  TEST_ASSERT_EQUAL_size_t(2, pages.size());
  TEST_ASSERT_EQUAL_STRING(" 172.16.  ", show(pages[0]).c_str());
  TEST_ASSERT_EQUAL_STRING("  11.226  ", show(pages[1]).c_str());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_first_update_shows_the_content);
  RUN_TEST(test_empty_engine_shows_blank);
  RUN_TEST(test_pages_change_every_page_ms);
  RUN_TEST(test_temporary_content_returns_to_the_permanent);
  RUN_TEST(test_show_replaces_a_temporary_content);
  RUN_TEST(test_show_for_zero_seconds_is_permanent);
  RUN_TEST(test_clock);
  RUN_TEST(test_clock_without_time);
  RUN_TEST(test_clock_with_two_pages);
  RUN_TEST(test_width_and_flap_set_changes);
  RUN_TEST(test_render_for_previews);
  RUN_TEST(test_millis_wrap);
  RUN_TEST(test_ip_address_text);
  return UNITY_END();
}
