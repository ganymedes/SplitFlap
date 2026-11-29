#pragma once

// Text commands, as typed on the serial port or sent through the web console.
//
// A line is split into words at blanks. Double quotes keep blanks in a word
// ("hello world"), "" is an empty word, and \" and \\ give a literal quote and
// backslash. The first word names the command.

#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>

#include <functional>
#include <string>
#include <vector>

#if defined(__GNUC__)
#define SF_PRINTF_FORMAT(fmt, args) __attribute__((format(printf, fmt, args)))
#else
#define SF_PRINTF_FORMAT(fmt, args)
#endif

namespace sf {

// Where command output goes: the serial port, an HTTP response, a test string.
class Out {
 public:
  virtual ~Out() = default;
  virtual void write(const char* data, size_t len) = 0;

  void print(const char* s);
  void println(const char* s = "");
  // Output longer than 255 bytes is cut.
  void printf(const char* fmt, ...) SF_PRINTF_FORMAT(2, 3);
};

// Collects output in a string.
class StringOut : public Out {
 public:
  void write(const char* data, size_t len) override { text.append(data, len); }
  std::string text;
};

constexpr size_t kMaxLineLength = 255;
constexpr size_t kMaxWords = 16;  // command name included

// The words after the command name.
class Args {
 public:
  Args(const char* const* words, size_t count) : words_(words), count_(count) {}

  size_t count() const { return count_; }
  // Returns "" for i >= count().
  const char* operator[](size_t i) const { return i < count_ ? words_[i] : ""; }

  // Reads word i as a decimal number in [min, max]. Only digits are accepted.
  bool getUint(size_t i, uint32_t min, uint32_t max, uint32_t& value) const;

 private:
  const char* const* words_;
  size_t count_;
};

// Parses a decimal number in [min, max]; only digits, no sign, no blanks.
bool parseUint(const char* s, uint32_t min, uint32_t max, uint32_t& value);

enum class TokenizeResult : uint8_t { Ok, TooManyWords, UnclosedQuote, TooLong };

// Splits line into words. The words are written to buf (bufSize must be at
// least strlen(line) + 1 bytes for every line to fit) and words[] points into it.
TokenizeResult tokenize(const char* line, char* buf, size_t bufSize, const char** words,
                        size_t maxWords, size_t& count);

struct Command {
  const char* name;
  const char* usage;  // the arguments, for example "<flap 0-44>"; "" if none
  const char* help;
  uint8_t minArgs;
  uint8_t maxArgs;
  bool masterOnly;
  // Returns false if the command failed; it has printed why.
  std::function<bool(const Args&, Out&)> run;
};

enum class CommandResult : uint8_t {
  Ok,
  Empty,  // blank line, nothing done
  Failed,
  UnknownCommand,
  WrongArgumentCount,
  TooManyWords,
  UnclosedQuote,
  TooLong,
};

class Console {
 public:
  Console();
  Console(const Console&) = delete;  // the help command points back to its console
  Console& operator=(const Console&) = delete;

  // Adds a command. Names must be unique; "help" is built in.
  void add(Command command);

  // Commands marked masterOnly only exist while this is true.
  void setMaster(bool master) { master_ = master; }

  // Runs one line. Errors are explained on out.
  CommandResult execute(const char* line, Out& out);

  void printHelp(Out& out) const;

 private:
  const Command* find(const char* name) const;

  std::vector<Command> commands_;
  bool master_ = false;
};

// Collects characters from a serial port into lines.
class LineReader {
 public:
  // Returns true when c completed a non-empty line, which line() then holds
  // until the next call. '\r', '\n' and '\0' end a line; backspace deletes.
  bool feed(char c);

  const char* line() const { return buf_; }

  // The completed line was longer than kMaxLineLength and was cut.
  bool overflowed() const { return overflowed_; }

 private:
  char buf_[kMaxLineLength + 1] = {0};
  size_t len_ = 0;
  bool overflow_ = false;
  bool overflowed_ = false;
  bool complete_ = false;
};

}  // namespace sf
