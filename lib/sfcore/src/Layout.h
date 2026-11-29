#pragma once

// Splits a flap sequence (from textToFlaps) into lines that fit the display.

#include <stddef.h>
#include <stdint.h>

#include <vector>

namespace sf {

enum class Align : uint8_t {
  None,    // no word wrap: the text is cut every `width` flaps, blanks are kept
  Left,    // word wrap, runs of blanks shrink to one, lines are aligned
  Center,  // like Left; an odd leftover blank goes to the right
  Right,
};

using Line = std::vector<uint8_t>;

// Returns the lines, each exactly `width` flaps long.
// - kLineBreak ends a line. A break right after a line that was filled up
//   (or wrapped) doesn't add an empty line; two breaks in a row do.
// - With word wrap, a word longer than `width` is split over several lines.
// - Empty text gives one blank line. width 0 gives no lines.
std::vector<Line> layoutLines(const std::vector<uint8_t>& flaps, uint8_t width, Align align);

}  // namespace sf
