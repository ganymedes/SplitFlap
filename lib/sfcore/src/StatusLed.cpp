#include "StatusLed.h"

namespace sf {

LedPattern ledPatternFor(bool motorStalled, bool masterWithoutWifi) {
  if (motorStalled) return LedPattern::FastBlink;
  if (masterWithoutWifi) return LedPattern::SlowBlink;
  return LedPattern::Off;
}

bool ledLit(LedPattern pattern, uint32_t ms) {
  switch (pattern) {
    case LedPattern::SlowBlink:
      return ms % 2000u < 1000u;
    case LedPattern::FastBlink:
      return ms % 250u < 125u;
    case LedPattern::Off:
      break;
  }
  return false;
}

}  // namespace sf
