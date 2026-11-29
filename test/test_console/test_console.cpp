#include <unity.h>

#include <string.h>

#include <string>
#include <vector>

#include "Console.h"

using sf::Args;
using sf::CommandResult;
using sf::Console;
using sf::StringOut;
using sf::TokenizeResult;

void setUp() {}
void tearDown() {}

// Tokenizes and returns the words joined with '/', or the error as "!N".
static std::string words(const char* line) {
  char buf[sf::kMaxLineLength + 1];
  const char* w[sf::kMaxWords];
  size_t count = 0;
  TokenizeResult r = sf::tokenize(line, buf, sizeof(buf), w, sf::kMaxWords, count);
  if (r != TokenizeResult::Ok) return "!" + std::to_string(static_cast<int>(r));
  std::string s;
  for (size_t i = 0; i < count; i++) {
    if (i) s += '/';
    s += w[i];
  }
  return s;
}

static void test_tokenize_splits_at_blanks() {
  TEST_ASSERT_EQUAL_STRING("f/12", words("f 12").c_str());
  TEST_ASSERT_EQUAL_STRING("f/12", words("  f \t 12  \r\n").c_str());
  TEST_ASSERT_EQUAL_STRING("", words("").c_str());
  TEST_ASSERT_EQUAL_STRING("", words("   ").c_str());
}

static void test_tokenize_quotes() {
  TEST_ASSERT_EQUAL_STRING("msg/hello world/0", words("msg \"hello world\" 0").c_str());
  TEST_ASSERT_EQUAL_STRING("a//b", words("a \"\" b").c_str());              // empty word
  TEST_ASSERT_EQUAL_STRING("abcd e", words("ab\"cd e\"").c_str());          // joined to the word
  TEST_ASSERT_EQUAL_STRING("say \"hi\"", words("\"say \\\"hi\\\"\"").c_str());  // escaped quotes
  TEST_ASSERT_EQUAL_STRING("a\\b", words("a\\\\b").c_str());               // escaped backslash
  TEST_ASSERT_EQUAL_STRING("a\\b", words("a\\b").c_str());                 // lone backslash stays
}

static void test_tokenize_errors() {
  TEST_ASSERT_EQUAL_STRING("!2", words("msg \"hello").c_str());  // unclosed quote
  std::string many;
  for (int i = 0; i < 17; i++) many += "w ";
  TEST_ASSERT_EQUAL_STRING("!1", words(many.c_str()).c_str());  // 17 words
  many = "";
  for (int i = 0; i < 16; i++) many += "w ";
  TEST_ASSERT_EQUAL_size_t(16 * 2 - 1, words(many.c_str()).size());  // 16 words are fine
}

static void test_tokenize_never_writes_past_the_buffer() {
  char buf[4];
  const char* w[4];
  size_t count = 0;
  TEST_ASSERT_EQUAL(TokenizeResult::TooLong, sf::tokenize("abcd", buf, sizeof(buf), w, 4, count));
  TEST_ASSERT_EQUAL(TokenizeResult::Ok, sf::tokenize("abc", buf, sizeof(buf), w, 4, count));
  TEST_ASSERT_EQUAL_STRING("abc", w[0]);
}

static void test_parse_uint() {
  uint32_t v = 99;
  TEST_ASSERT_TRUE(sf::parseUint("0", 0, 44, v));
  TEST_ASSERT_EQUAL_UINT32(0, v);
  TEST_ASSERT_TRUE(sf::parseUint("44", 0, 44, v));
  TEST_ASSERT_EQUAL_UINT32(44, v);
  TEST_ASSERT_TRUE(sf::parseUint("4294967295", 0, 0xFFFFFFFF, v));
  TEST_ASSERT_EQUAL_UINT32(0xFFFFFFFF, v);
  v = 7;
  TEST_ASSERT_FALSE(sf::parseUint("45", 0, 44, v));
  TEST_ASSERT_FALSE(sf::parseUint("4", 5, 44, v));
  TEST_ASSERT_FALSE(sf::parseUint("-1", 0, 44, v));
  TEST_ASSERT_FALSE(sf::parseUint("+1", 0, 44, v));
  TEST_ASSERT_FALSE(sf::parseUint("1a", 0, 44, v));
  TEST_ASSERT_FALSE(sf::parseUint(" 1", 0, 44, v));
  TEST_ASSERT_FALSE(sf::parseUint("", 0, 44, v));
  TEST_ASSERT_FALSE(sf::parseUint(nullptr, 0, 44, v));
  TEST_ASSERT_FALSE(sf::parseUint("99999999999999999999999", 0, 0xFFFFFFFF, v));
  TEST_ASSERT_EQUAL_UINT32(7, v);  // unchanged on failure
}

// A console with a command "f <flap>" that records its argument.
struct Fixture {
  Console console;
  StringOut out;
  uint32_t flap = 999;
  std::vector<std::string> seen;

  Fixture() {
    console.add({"f", "<flap 0-44>", "Move to a flap", 1, 1, false, [this](const Args& a, sf::Out& o) {
                   if (!a.getUint(0, 0, 44, flap)) {
                     o.println("Flap must be 0-44");
                     return false;
                   }
                   return true;
                 }});
    console.add({"echo", "<words...>", "Print the words", 0, 3, false, [this](const Args& a, sf::Out&) {
                   for (size_t i = 0; i < a.count(); i++) seen.push_back(a[i]);
                   return true;
                 }});
    console.add({"tz", "<zone>", "Set the time zone", 1, 1, true, [](const Args&, sf::Out&) { return true; }});
  }
};

static void test_execute_runs_the_command() {
  Fixture fx;
  TEST_ASSERT_EQUAL(CommandResult::Ok, fx.console.execute("f 12", fx.out));
  TEST_ASSERT_EQUAL_UINT32(12, fx.flap);
  TEST_ASSERT_EQUAL(CommandResult::Ok, fx.console.execute("F 13\r\n", fx.out));  // any case
  TEST_ASSERT_EQUAL_UINT32(13, fx.flap);
  TEST_ASSERT_EQUAL_STRING("", fx.out.text.c_str());
}

static void test_execute_passes_the_arguments() {
  Fixture fx;
  TEST_ASSERT_EQUAL(CommandResult::Ok, fx.console.execute("echo \"a b\" \"\" c", fx.out));
  TEST_ASSERT_EQUAL_size_t(3, fx.seen.size());
  TEST_ASSERT_EQUAL_STRING("a b", fx.seen[0].c_str());
  TEST_ASSERT_EQUAL_STRING("", fx.seen[1].c_str());
  TEST_ASSERT_EQUAL_STRING("c", fx.seen[2].c_str());
}

static void test_blank_lines_do_nothing() {
  Fixture fx;
  TEST_ASSERT_EQUAL(CommandResult::Empty, fx.console.execute("", fx.out));
  TEST_ASSERT_EQUAL(CommandResult::Empty, fx.console.execute("  \r\n", fx.out));
  TEST_ASSERT_EQUAL(CommandResult::Empty, fx.console.execute(nullptr, fx.out));
  TEST_ASSERT_EQUAL_STRING("", fx.out.text.c_str());
}

static void test_failures_are_explained() {
  Fixture fx;
  TEST_ASSERT_EQUAL(CommandResult::Failed, fx.console.execute("f 45", fx.out));
  TEST_ASSERT_EQUAL_UINT32(999, fx.flap);
  TEST_ASSERT_EQUAL_STRING("Flap must be 0-44\n", fx.out.text.c_str());

  fx.out.text.clear();
  TEST_ASSERT_EQUAL(CommandResult::WrongArgumentCount, fx.console.execute("f", fx.out));
  TEST_ASSERT_EQUAL_STRING("Usage: f <flap 0-44>\n", fx.out.text.c_str());
  TEST_ASSERT_EQUAL(CommandResult::WrongArgumentCount, fx.console.execute("f 1 2", fx.out));

  fx.out.text.clear();
  TEST_ASSERT_EQUAL(CommandResult::UnknownCommand, fx.console.execute("fly", fx.out));
  TEST_ASSERT_EQUAL_STRING("Unknown command \"fly\". Type help for a list.\n", fx.out.text.c_str());

  TEST_ASSERT_EQUAL(CommandResult::UnclosedQuote, fx.console.execute("echo \"a", fx.out));
  TEST_ASSERT_EQUAL(CommandResult::TooManyWords,
                    fx.console.execute("echo 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16", fx.out));
}

static void test_too_long_lines_are_refused() {
  Fixture fx;
  std::string line = "echo " + std::string(sf::kMaxLineLength, 'x');
  TEST_ASSERT_EQUAL(CommandResult::TooLong, fx.console.execute(line.c_str(), fx.out));
  TEST_ASSERT_EQUAL_size_t(0, fx.seen.size());
}

static void test_master_only_commands() {
  Fixture fx;
  TEST_ASSERT_EQUAL(CommandResult::UnknownCommand, fx.console.execute("tz CET", fx.out));
  fx.out.text.clear();
  fx.console.printHelp(fx.out);
  TEST_ASSERT_NULL(strstr(fx.out.text.c_str(), "tz"));

  fx.console.setMaster(true);
  TEST_ASSERT_EQUAL(CommandResult::Ok, fx.console.execute("tz CET", fx.out));
  fx.out.text.clear();
  fx.console.printHelp(fx.out);
  TEST_ASSERT_NOT_NULL(strstr(fx.out.text.c_str(), "tz <zone>"));
}

static void test_help_lists_the_commands() {
  Fixture fx;
  TEST_ASSERT_EQUAL(CommandResult::Ok, fx.console.execute("help", fx.out));
  TEST_ASSERT_EQUAL_STRING(
      "Commands:\n"
      "  help             List the commands\n"
      "  f <flap 0-44>    Move to a flap\n"
      "  echo <words...>  Print the words\n",
      fx.out.text.c_str());
}

static void test_printf_cuts_long_output() {
  StringOut out;
  out.printf("%s", std::string(300, 'x').c_str());
  TEST_ASSERT_EQUAL_size_t(255, out.text.size());
}

// Feeds a string to a LineReader and returns the completed lines joined with '/'.
static std::string readLines(const std::string& input, bool* overflowed = nullptr) {
  sf::LineReader reader;
  std::string lines;
  for (char c : input) {
    if (reader.feed(c)) {
      if (!lines.empty()) lines += '/';
      lines += reader.line();
      if (overflowed && reader.overflowed()) *overflowed = true;
    }
  }
  return lines;
}

static void test_line_reader() {
  TEST_ASSERT_EQUAL_STRING("f 1/f 2/f 3", readLines("f 1\r\nf 2\nf 3\r").c_str());
  TEST_ASSERT_EQUAL_STRING("f 1", readLines(std::string("f 1\0", 4)).c_str());
  TEST_ASSERT_EQUAL_STRING("", readLines("\r\n\r\n\n").c_str());     // empty lines are skipped
  TEST_ASSERT_EQUAL_STRING("f 12", readLines("f 13\b2\n").c_str());  // backspace
  TEST_ASSERT_EQUAL_STRING("ab", readLines("a\x01" "b\n").c_str());  // control characters dropped
  TEST_ASSERT_EQUAL_STRING("", readLines("abc").c_str());            // no line end yet
}

static void test_line_reader_cuts_long_lines() {
  bool overflowed = false;
  std::string lines = readLines(std::string(300, 'x') + "\nok\n", &overflowed);
  TEST_ASSERT_TRUE(overflowed);
  TEST_ASSERT_EQUAL_STRING((std::string(sf::kMaxLineLength, 'x') + "/ok").c_str(), lines.c_str());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_tokenize_splits_at_blanks);
  RUN_TEST(test_tokenize_quotes);
  RUN_TEST(test_tokenize_errors);
  RUN_TEST(test_tokenize_never_writes_past_the_buffer);
  RUN_TEST(test_parse_uint);
  RUN_TEST(test_execute_runs_the_command);
  RUN_TEST(test_execute_passes_the_arguments);
  RUN_TEST(test_blank_lines_do_nothing);
  RUN_TEST(test_failures_are_explained);
  RUN_TEST(test_too_long_lines_are_refused);
  RUN_TEST(test_master_only_commands);
  RUN_TEST(test_help_lists_the_commands);
  RUN_TEST(test_printf_cuts_long_output);
  RUN_TEST(test_line_reader);
  RUN_TEST(test_line_reader_cuts_long_lines);
  return UNITY_END();
}
