#include "Led.h"

#include <Arduino.h>

#include "Board.h"

namespace led {

namespace {

bool gLit = false;

void write(bool lit) {
  digitalWrite(board::kLed, lit ? LOW : HIGH);  // the LED lights when the pin is low
  gLit = lit;
}

}  // namespace

void begin() {
  pinMode(board::kLed, OUTPUT);
  write(false);
}

void update(sf::LedPattern pattern) {
  const bool lit = sf::ledLit(pattern, millis());
  if (lit != gLit) write(lit);
}

}  // namespace led
