#pragma once

// The order wizard: every module shows a letter, and the user types the
// letters as seen from left to right. That gives each module its position.

#include <stddef.h>
#include <stdint.h>

#include <string>
#include <vector>

namespace sf {

// Letters the wizard shows: A-Z, then 0-9.
constexpr size_t kMaxOrderModules = 36;

// The letter of the module with this index, or 0 if index >= kMaxOrderModules.
char orderLetter(size_t index);

// Reads what the user typed: the letters from left to right, '-' for a place
// without a module (or whose flap doesn't move). Lowercase is fine, spaces
// are ignored. On success, positions has one entry per module (`modules` of
// them): its place in the row, or kNoPosition if its letter wasn't typed, and
// width is the number of places typed. Returns "" or the problem.
std::string parseOrder(const std::string& typed, size_t modules, std::vector<uint8_t>& positions,
                       uint8_t& width);

}  // namespace sf
