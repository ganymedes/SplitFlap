#include "RowOrder.h"

#include "ModuleConfig.h"

namespace sf {

namespace {

constexpr char kLetters[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
static_assert(sizeof(kLetters) - 1 == kMaxOrderModules, "one letter per module");

int letterIndex(char c) {
  if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
  for (size_t i = 0; i < kMaxOrderModules; i++) {
    if (kLetters[i] == c) return static_cast<int>(i);
  }
  return -1;
}

}  // namespace

char orderLetter(size_t index) { return index < kMaxOrderModules ? kLetters[index] : 0; }

std::string parseOrder(const std::string& typed, size_t modules, std::vector<uint8_t>& positions,
                       uint8_t& width) {
  std::vector<uint8_t> result(modules, kNoPosition);
  size_t place = 0;
  for (char c : typed) {
    if (c == ' ') continue;
    if (place > kMaxPosition) return "too many places (at most " + std::to_string(kMaxPosition + 1) + ")";
    if (c != '-') {
      const int i = letterIndex(c);
      if (i < 0 || static_cast<size_t>(i) >= modules) {
        return std::string("no module shows \"") + c + "\"";
      }
      if (result[i] != kNoPosition) return std::string("\"") + kLetters[i] + "\" is there twice";
      result[i] = static_cast<uint8_t>(place);
    }
    place++;
  }
  if (place == 0) return "type the letters from left to right";
  positions.swap(result);
  width = static_cast<uint8_t>(place);
  return "";
}

}  // namespace sf
