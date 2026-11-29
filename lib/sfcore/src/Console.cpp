#include "Console.h"

#include <stdio.h>
#include <string.h>

namespace sf {

namespace {

bool equalsIgnoreCase(const char* a, const char* b) {
  for (; *a && *b; a++, b++) {
    char ca = (*a >= 'A' && *a <= 'Z') ? static_cast<char>(*a + 32) : *a;
    char cb = (*b >= 'A' && *b <= 'Z') ? static_cast<char>(*b + 32) : *b;
    if (ca != cb) return false;
  }
  return *a == *b;
}

bool isBlank(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

}  // namespace

// ---- Out ----

void Out::print(const char* s) { write(s, strlen(s)); }

void Out::println(const char* s) {
  print(s);
  write("\n", 1);
}

void Out::printf(const char* fmt, ...) {
  char buf[256];
  va_list args;
  va_start(args, fmt);
  int n = vsnprintf(buf, sizeof(buf), fmt, args);
  va_end(args);
  if (n <= 0) return;
  write(buf, static_cast<size_t>(n) < sizeof(buf) ? static_cast<size_t>(n) : sizeof(buf) - 1);
}

// ---- Arguments ----

bool parseUint(const char* s, uint32_t min, uint32_t max, uint32_t& value) {
  if (!s || !*s) return false;
  uint64_t v = 0;
  for (; *s; s++) {
    if (*s < '0' || *s > '9') return false;
    v = v * 10 + static_cast<uint64_t>(*s - '0');
    if (v > max) return false;  // also stops overflow
  }
  if (v < min) return false;
  value = static_cast<uint32_t>(v);
  return true;
}

bool Args::getUint(size_t i, uint32_t min, uint32_t max, uint32_t& value) const {
  return parseUint((*this)[i], min, max, value);
}

TokenizeResult tokenize(const char* line, char* buf, size_t bufSize, const char** words,
                        size_t maxWords, size_t& count) {
  size_t used = 0;
  bool inWord = false;
  bool quoted = false;
  count = 0;

  for (const char* p = line; *p; p++) {
    char c = *p;
    if (!quoted && isBlank(c)) {
      if (inWord) {
        if (used >= bufSize) return TokenizeResult::TooLong;
        buf[used++] = '\0';
        inWord = false;
      }
      continue;
    }
    if (!inWord) {
      if (count == maxWords) return TokenizeResult::TooManyWords;
      words[count++] = buf + used;
      inWord = true;
    }
    if (c == '"') {
      quoted = !quoted;
      continue;
    }
    if (c == '\\' && (p[1] == '"' || p[1] == '\\')) c = *++p;
    if (used >= bufSize) return TokenizeResult::TooLong;
    buf[used++] = c;
  }

  if (quoted) return TokenizeResult::UnclosedQuote;
  if (inWord) {
    if (used >= bufSize) return TokenizeResult::TooLong;
    buf[used++] = '\0';
  }
  return TokenizeResult::Ok;
}

// ---- Console ----

Console::Console() {
  add({"help", "", "List the commands", 0, 0, false, [this](const Args&, Out& out) {
         printHelp(out);
         return true;
       }});
}

void Console::add(Command command) { commands_.push_back(std::move(command)); }

const Command* Console::find(const char* name) const {
  for (const Command& c : commands_) {
    if ((!c.masterOnly || master_) && equalsIgnoreCase(c.name, name)) return &c;
  }
  return nullptr;
}

CommandResult Console::execute(const char* line, Out& out) {
  if (!line) return CommandResult::Empty;
  if (strlen(line) > kMaxLineLength) {
    out.printf("Line too long (at most %u characters)\n", static_cast<unsigned>(kMaxLineLength));
    return CommandResult::TooLong;
  }

  char buf[kMaxLineLength + 1];
  const char* words[kMaxWords];
  size_t count = 0;
  switch (tokenize(line, buf, sizeof(buf), words, kMaxWords, count)) {
    case TokenizeResult::Ok:
      break;
    case TokenizeResult::TooManyWords:
      out.printf("Too many words (at most %u)\n", static_cast<unsigned>(kMaxWords));
      return CommandResult::TooManyWords;
    case TokenizeResult::UnclosedQuote:
      out.println("Missing closing quote");
      return CommandResult::UnclosedQuote;
    case TokenizeResult::TooLong:
      out.println("Line too long");
      return CommandResult::TooLong;
  }
  if (count == 0) return CommandResult::Empty;

  const Command* command = find(words[0]);
  if (!command) {
    out.printf("Unknown command \"%s\". Type help for a list.\n", words[0]);
    return CommandResult::UnknownCommand;
  }

  size_t argCount = count - 1;
  if (argCount < command->minArgs || argCount > command->maxArgs) {
    out.printf("Usage: %s %s\n", command->name, command->usage);
    return CommandResult::WrongArgumentCount;
  }

  Args args(words + 1, argCount);
  return command->run(args, out) ? CommandResult::Ok : CommandResult::Failed;
}

void Console::printHelp(Out& out) const {
  std::vector<std::string> syntax;
  size_t width = 0;
  for (const Command& c : commands_) {
    std::string s = c.name;
    if (*c.usage) {
      s += ' ';
      s += c.usage;
    }
    if ((!c.masterOnly || master_) && s.size() > width) width = s.size();
    syntax.push_back(s);
  }
  out.println("Commands:");
  for (size_t i = 0; i < commands_.size(); i++) {
    if (commands_[i].masterOnly && !master_) continue;
    out.printf("  %-*s  %s\n", static_cast<int>(width), syntax[i].c_str(), commands_[i].help);
  }
}

// ---- LineReader ----

bool LineReader::feed(char c) {
  if (complete_) {
    len_ = 0;
    buf_[0] = '\0';
    overflowed_ = false;
    complete_ = false;
  }

  if (c == '\r' || c == '\n' || c == '\0') {
    if (len_ == 0 && !overflow_) return false;  // empty line, or the \n of \r\n
    buf_[len_] = '\0';
    overflowed_ = overflow_;
    overflow_ = false;
    complete_ = true;
    return true;
  }

  if (c == '\b' || c == 0x7F) {
    if (len_) len_--;
    return false;
  }
  if (static_cast<unsigned char>(c) < 0x20 && c != '\t') return false;

  if (len_ < kMaxLineLength) {
    buf_[len_++] = c;
  } else {
    overflow_ = true;
  }
  return false;
}

}  // namespace sf
