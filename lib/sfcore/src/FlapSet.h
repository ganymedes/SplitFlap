#pragma once

// The characters on the flaps, and the conversion of UTF-8 text to flap numbers.
//
// Flap numbers as the motor counts them, 0 = home position:
//   0 blank, 1-26 A-Z, 27-29 see FlapSetVariant, 30-39 0-9,
//   40 ':', 41 '.', 42 '-', 43 '?', 44 '!'

#include <stddef.h>
#include <stdint.h>

#include <vector>

namespace sf {

constexpr uint8_t kFlapCount = 45;
constexpr uint8_t kBlankFlap = 0;
constexpr uint8_t kFirstDigitFlap = 30;  // 0; 1-9 follow

// Marks a line break inside a flap sequence. Never sent to a module.
constexpr uint8_t kLineBreak = 0xFF;

// Longest flap sequence textToFlaps() returns.
constexpr size_t kMaxTextFlaps = 256;

// David Königsmann's flaps come in two versions that differ only in flaps 27-29.
enum class FlapSetVariant : uint8_t {
  Umlauts = 0,  // 27 Ä, 28 Ö, 29 Ü
  Symbols = 1,  // 27 $, 28 &, 29 #
};

// The character on a flap as UTF-8, for example "A", "Ä" or " ".
// Returns nullptr for a flap number >= kFlapCount.
const char* flapLabel(uint8_t flap, FlapSetVariant variant);

// Decodes one UTF-8 character from s (len > 0 bytes available) into cp and
// returns the number of bytes used (at least 1). Invalid or truncated
// sequences give U+FFFD and use one byte.
size_t decodeUtf8(const char* s, size_t len, char32_t& cp);

// Converts UTF-8 text to flap numbers:
// - lowercase becomes uppercase, accents are dropped (é -> E, ß -> SS)
// - Ä Ö Ü use their flaps with FlapSetVariant::Umlauts and become AE OE UE
//   with FlapSetVariant::Symbols
// - '|' and '\n' become kLineBreak, '\r' is dropped
// - every other character without a flap becomes a blank
// The result is cut after maxFlaps entries.
std::vector<uint8_t> textToFlaps(const char* utf8, size_t len, FlapSetVariant variant,
                                 size_t maxFlaps = kMaxTextFlaps);

}  // namespace sf
