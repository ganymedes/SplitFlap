#include <unity.h>

#include <string>

#include "../SfTestHelpers.h"
#include "FlapSet.h"
#include "Layout.h"

using sf::Align;
using sftest::flaps;
using sftest::show;

void setUp() {}
void tearDown() {}

// Lays out text and returns the lines joined with '/', for example "HELLO     /WORLD     ".
static std::string layout(const char* text, Align align, uint8_t width = 10) {
  std::vector<sf::Line> lines = sf::layoutLines(flaps(text), width, align);
  std::string s;
  for (size_t i = 0; i < lines.size(); i++) {
    TEST_ASSERT_EQUAL_size_t(width, lines[i].size());
    if (i) s += '/';
    s += show(lines[i]);
  }
  return s;
}

static void test_empty_text_gives_one_blank_line() {
  TEST_ASSERT_EQUAL_STRING("          ", layout("", Align::None).c_str());
  TEST_ASSERT_EQUAL_STRING("          ", layout("", Align::Center).c_str());
  TEST_ASSERT_EQUAL_STRING("          ", layout("   ", Align::Left).c_str());
}

static void test_width_zero_gives_no_lines() {
  TEST_ASSERT_EQUAL_size_t(0, sf::layoutLines(flaps("HELLO"), 0, Align::Left).size());
}

static void test_none_cuts_every_width_flaps_and_keeps_blanks() {
  TEST_ASSERT_EQUAL_STRING("HELLO     ", layout("HELLO", Align::None).c_str());
  TEST_ASSERT_EQUAL_STRING("HELLO WORL/D         ", layout("HELLO WORLD", Align::None).c_str());
  TEST_ASSERT_EQUAL_STRING("  A  B    ", layout("  A  B", Align::None).c_str());
}

static void test_alignment() {
  TEST_ASSERT_EQUAL_STRING("HELLO     ", layout("HELLO", Align::Left).c_str());
  TEST_ASSERT_EQUAL_STRING("  HELLO   ", layout("HELLO", Align::Center).c_str());
  TEST_ASSERT_EQUAL_STRING("     HELLO", layout("HELLO", Align::Right).c_str());
  TEST_ASSERT_EQUAL_STRING("    HI    ", layout("Hi", Align::Center).c_str());
}

static void test_word_wrap() {
  TEST_ASSERT_EQUAL_STRING("HELLO     /WORLD FOO ", layout("Hello world foo", Align::Left).c_str());
  TEST_ASSERT_EQUAL_STRING("  HELLO   /WORLD FOO ", layout("Hello world foo", Align::Center).c_str());
  TEST_ASSERT_EQUAL_STRING("     HELLO/ WORLD FOO", layout("Hello world foo", Align::Right).c_str());
}

static void test_word_wrap_uses_the_full_width() {
  // Two words that fill exactly 10 flaps stay on one line
  TEST_ASSERT_EQUAL_STRING("GOOD NIGHT", layout("good night", Align::Center).c_str());
}

static void test_runs_of_blanks_shrink_to_one() {
  TEST_ASSERT_EQUAL_STRING("A B       ", layout("   A    B   ", Align::Left).c_str());
}

static void test_long_word_is_split() {
  TEST_ASSERT_EQUAL_STRING("ABCDEFGHIJ/KLMNO     ", layout("ABCDEFGHIJKLMNO", Align::Left).c_str());
  TEST_ASSERT_EQUAL_STRING("HI        /ABCDEFGHIJ/KL        ",
                           layout("HI ABCDEFGHIJKL", Align::Left).c_str());
  TEST_ASSERT_EQUAL_STRING("ABCDEFGHIJ/    KL    ", layout("ABCDEFGHIJKL", Align::Center).c_str());
}

static void test_forced_line_break() {
  TEST_ASSERT_EQUAL_STRING("HELLO     /WORLD     ", layout("HELLO|WORLD", Align::Left).c_str());
  TEST_ASSERT_EQUAL_STRING("  HELLO   /  WORLD   ", layout("HELLO\nWORLD", Align::Center).c_str());
  TEST_ASSERT_EQUAL_STRING("A         /B         ", layout("A|B", Align::None).c_str());
}

static void test_break_after_a_full_line_adds_no_empty_line() {
  TEST_ASSERT_EQUAL_STRING("ABCDEFGHIJ/K         ", layout("ABCDEFGHIJ|K", Align::None).c_str());
  TEST_ASSERT_EQUAL_STRING("ABCDEFGHIJ/K         ", layout("ABCDEFGHIJ|K", Align::Left).c_str());
  TEST_ASSERT_EQUAL_STRING("ABCDEFGHIJ/KLMNOPQRST/U         ",
                           layout("ABCDEFGHIJKLMNOPQRST|U", Align::Left).c_str());
}

static void test_two_breaks_add_an_empty_line() {
  TEST_ASSERT_EQUAL_STRING("A         /          /B         ", layout("A||B", Align::Left).c_str());
  TEST_ASSERT_EQUAL_STRING("ABCDEFGHIJ/          /K         ",
                           layout("ABCDEFGHIJ||K", Align::None).c_str());
}

static void test_leading_and_trailing_breaks() {
  TEST_ASSERT_EQUAL_STRING("A         ", layout("A|", Align::Left).c_str());
  TEST_ASSERT_EQUAL_STRING("          /A         ", layout("|A", Align::Left).c_str());
}

static void test_width_one() {
  TEST_ASSERT_EQUAL_STRING("A/B", layout("AB", Align::Left, 1).c_str());
  TEST_ASSERT_EQUAL_STRING("A/B", layout("A B", Align::Center, 1).c_str());
}

static void test_umlauts_take_one_flap() {
  // ÄÖÜ centered in 9 flaps
  TEST_ASSERT_EQUAL_STRING("   \xC3\x84\xC3\x96\xC3\x9C   ",
                           layout("\xC3\xA4\xC3\xB6\xC3\xBC", Align::Center, 9).c_str());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_empty_text_gives_one_blank_line);
  RUN_TEST(test_width_zero_gives_no_lines);
  RUN_TEST(test_none_cuts_every_width_flaps_and_keeps_blanks);
  RUN_TEST(test_alignment);
  RUN_TEST(test_word_wrap);
  RUN_TEST(test_word_wrap_uses_the_full_width);
  RUN_TEST(test_runs_of_blanks_shrink_to_one);
  RUN_TEST(test_long_word_is_split);
  RUN_TEST(test_forced_line_break);
  RUN_TEST(test_break_after_a_full_line_adds_no_empty_line);
  RUN_TEST(test_two_breaks_add_an_empty_line);
  RUN_TEST(test_leading_and_trailing_breaks);
  RUN_TEST(test_width_one);
  RUN_TEST(test_umlauts_take_one_flap);
  return UNITY_END();
}
