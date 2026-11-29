#pragma once

#include <Arduino.h>

#include "Console.h"

// Sends console output to an Arduino Print, such as Serial.
class PrintOut : public sf::Out {
 public:
  explicit PrintOut(Print& print) : print_(print) {}
  void write(const char* data, size_t len) override {
    print_.write(reinterpret_cast<const uint8_t*>(data), len);
  }

 private:
  Print& print_;
};
