#pragma once

// Helpers shared by the unit tests in test/*/ (run with `pio test -e native`).

#include <string.h>

#include <string>
#include <vector>

#include "FlapSet.h"

namespace sftest {

// Flap numbers as text: each flap's label, '|' for a line break.
inline std::string show(const std::vector<uint8_t>& flaps,
                        sf::FlapSetVariant variant = sf::FlapSetVariant::Umlauts) {
  std::string s;
  for (uint8_t f : flaps) {
    if (f == sf::kLineBreak) {
      s += '|';
    } else {
      const char* label = sf::flapLabel(f, variant);
      s += label ? label : "<bad>";
    }
  }
  return s;
}

inline std::vector<uint8_t> flaps(const char* text,
                                  sf::FlapSetVariant variant = sf::FlapSetVariant::Umlauts) {
  return sf::textToFlaps(text, strlen(text), variant);
}

}  // namespace sftest
