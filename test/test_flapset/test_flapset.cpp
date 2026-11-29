#include <unity.h>

#include "../SfTestHelpers.h"
#include "FlapSet.h"

using sf::FlapSetVariant;
using sftest::flaps;
using sftest::show;

void setUp() {}
void tearDown() {}

static void test_flap_numbers_match_the_printed_flaps() {
  std::vector<uint8_t> expected = {0, 1, 26, 30, 39, 40, 41, 42, 43, 44};
  std::vector<uint8_t> actual = flaps(" AZ09:.-?!");
  TEST_ASSERT_EQUAL_size_t(expected.size(), actual.size());
  TEST_ASSERT_EQUAL_UINT8_ARRAY(expected.data(), actual.data(), expected.size());
}

static void test_lowercase_becomes_uppercase() {
  TEST_ASSERT_EQUAL_STRING("HELLO WORLD", show(flaps("Hello world")).c_str());
}

static void test_umlaut_set_has_umlaut_flaps() {
  std::vector<uint8_t> f = flaps("\xC3\x84\xC3\x96\xC3\x9C\xC3\xA4\xC3\xB6\xC3\xBC");  // ÄÖÜäöü
  std::vector<uint8_t> expected = {27, 28, 29, 27, 28, 29};
  TEST_ASSERT_EQUAL_size_t(expected.size(), f.size());
  TEST_ASSERT_EQUAL_UINT8_ARRAY(expected.data(), f.data(), expected.size());
}

static void test_umlaut_set_has_no_symbol_flaps() {
  TEST_ASSERT_EQUAL_STRING("A   B", show(flaps("A$&#B")).c_str());
}

static void test_symbol_set_has_symbol_flaps() {
  std::vector<uint8_t> f = flaps("$&#", FlapSetVariant::Symbols);
  std::vector<uint8_t> expected = {27, 28, 29};
  TEST_ASSERT_EQUAL_size_t(expected.size(), f.size());
  TEST_ASSERT_EQUAL_UINT8_ARRAY(expected.data(), f.data(), expected.size());
}

static void test_symbol_set_spells_out_umlauts() {
  TEST_ASSERT_EQUAL_STRING(
      "AEOEUE ZUERICH",
      show(flaps("\xC3\x84\xC3\x96\xC3\x9C Z\xC3\xBCrich", FlapSetVariant::Symbols),
           FlapSetVariant::Symbols)
          .c_str());
}

static void test_accents_are_dropped() {
  // Crème brûlée à Genève, façade, señor
  TEST_ASSERT_EQUAL_STRING(
      "CREME BRULEE A GENEVE FACADE SENOR",
      show(flaps("Cr\xC3\xA8me br\xC3\xBBl\xC3\xA9" "e \xC3\xA0 Gen\xC3\xA8ve fa\xC3\xA7" "ade se\xC3\xB1or"))
          .c_str());
}

static void test_special_letters_are_spelled_out() {
  // Straße, Œuvre, Æ, ÿ
  TEST_ASSERT_EQUAL_STRING(
      "STRASSE OEUVRE AE Y",
      show(flaps("Stra\xC3\x9F" "e \xC5\x92uvre \xC3\x86 \xC3\xBF")).c_str());
}

static void test_dashes_and_ellipsis() {
  // en dash, em dash, minus sign, ellipsis
  TEST_ASSERT_EQUAL_STRING("A-B-C-D...",
                           show(flaps("A\xE2\x80\x93" "B\xE2\x80\x94" "C\xE2\x88\x92" "D\xE2\x80\xA6")).c_str());
}

static void test_characters_without_a_flap_become_blank() {
  TEST_ASSERT_EQUAL_STRING("A B C D", show(flaps("A@B,C\tD")).c_str());
  // An emoji (4 bytes) becomes one blank
  TEST_ASSERT_EQUAL_STRING("A B", show(flaps("A\xF0\x9F\x98\x80" "B")).c_str());
}

static void test_line_breaks() {
  TEST_ASSERT_EQUAL_STRING("A|B|C", show(flaps("A|B\nC")).c_str());
  TEST_ASSERT_EQUAL_STRING("A|B", show(flaps("A\r\nB")).c_str());
}

static void test_invalid_utf8_gives_one_blank_per_bad_byte() {
  TEST_ASSERT_EQUAL_STRING("A B", show(flaps("A\x80" "B")).c_str());     // lone continuation byte
  TEST_ASSERT_EQUAL_STRING("A  B", show(flaps("A\xC0\x80" "B")).c_str());  // overlong NUL
  TEST_ASSERT_EQUAL_STRING("A B", show(flaps("A\xC3" "B")).c_str());     // missing continuation
  TEST_ASSERT_EQUAL_STRING("A  ", show(flaps("A\xE2\x80")).c_str());     // cut off at the end
  TEST_ASSERT_EQUAL_STRING("A   B", show(flaps("A\xED\xA0\x80" "B")).c_str());  // surrogate
}

static void test_decode_utf8() {
  char32_t cp;
  TEST_ASSERT_EQUAL_size_t(1, sf::decodeUtf8("A", 1, cp));
  TEST_ASSERT_EQUAL_UINT32('A', cp);
  TEST_ASSERT_EQUAL_size_t(2, sf::decodeUtf8("\xC3\xA4", 2, cp));
  TEST_ASSERT_EQUAL_UINT32(0xE4, cp);
  TEST_ASSERT_EQUAL_size_t(3, sf::decodeUtf8("\xE2\x80\xA6", 3, cp));
  TEST_ASSERT_EQUAL_UINT32(0x2026, cp);
  TEST_ASSERT_EQUAL_size_t(4, sf::decodeUtf8("\xF0\x9F\x98\x80", 4, cp));
  TEST_ASSERT_EQUAL_UINT32(0x1F600, cp);
  TEST_ASSERT_EQUAL_size_t(1, sf::decodeUtf8("\xC3\xA4", 1, cp));  // length cuts the sequence
  TEST_ASSERT_EQUAL_UINT32(0xFFFD, cp);
}

static void test_output_is_cut_at_max_flaps() {
  std::vector<uint8_t> f = sf::textToFlaps("ABCDEF", 6, FlapSetVariant::Umlauts, 4);
  TEST_ASSERT_EQUAL_STRING("ABCD", show(f).c_str());
  // An expansion is cut in the middle too
  f = sf::textToFlaps("A\xC3\x9F", 3, FlapSetVariant::Umlauts, 2);
  TEST_ASSERT_EQUAL_STRING("AS", show(f).c_str());
}

static void test_empty_text() {
  TEST_ASSERT_EQUAL_size_t(0, flaps("").size());
}

static void test_every_label_converts_back_to_its_flap() {
  for (FlapSetVariant v : {FlapSetVariant::Umlauts, FlapSetVariant::Symbols}) {
    for (uint8_t flap = 0; flap < sf::kFlapCount; flap++) {
      const char* label = sf::flapLabel(flap, v);
      TEST_ASSERT_NOT_NULL(label);
      std::vector<uint8_t> f = flaps(label, v);
      TEST_ASSERT_EQUAL_size_t(1, f.size());
      TEST_ASSERT_EQUAL_UINT8(flap, f[0]);
    }
    TEST_ASSERT_NULL(sf::flapLabel(sf::kFlapCount, v));
    TEST_ASSERT_NULL(sf::flapLabel(sf::kLineBreak, v));
  }
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_flap_numbers_match_the_printed_flaps);
  RUN_TEST(test_lowercase_becomes_uppercase);
  RUN_TEST(test_umlaut_set_has_umlaut_flaps);
  RUN_TEST(test_umlaut_set_has_no_symbol_flaps);
  RUN_TEST(test_symbol_set_has_symbol_flaps);
  RUN_TEST(test_symbol_set_spells_out_umlauts);
  RUN_TEST(test_accents_are_dropped);
  RUN_TEST(test_special_letters_are_spelled_out);
  RUN_TEST(test_dashes_and_ellipsis);
  RUN_TEST(test_characters_without_a_flap_become_blank);
  RUN_TEST(test_line_breaks);
  RUN_TEST(test_invalid_utf8_gives_one_blank_per_bad_byte);
  RUN_TEST(test_decode_utf8);
  RUN_TEST(test_output_is_cut_at_max_flaps);
  RUN_TEST(test_empty_text);
  RUN_TEST(test_every_label_converts_back_to_its_flap);
  return UNITY_END();
}
