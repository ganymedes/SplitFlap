#include "Events.h"

#include <Arduino.h>
#include <time.h>

namespace events {

namespace {

constexpr time_t kTimeKnownAfter = 1700000000;  // as network::localTime()

sf::EventLog gEvents;
sf::LogOut* gOut = nullptr;

void clock(uint32_t& ms, uint32_t& epoch) {
  ms = millis();
  const time_t now = time(nullptr);
  epoch = now >= kTimeKnownAfter ? static_cast<uint32_t>(now) : 0;
}

}  // namespace

void begin(sf::Out& serial) {
  static sf::LogOut out(serial, gEvents, clock);
  gOut = &out;
}

sf::Out& log() { return *gOut; }

const sf::EventLog& entries() { return gEvents; }

void clear() { gEvents.clear(); }

std::string timeText(const sf::Event& e) {
  if (!e.epoch) return "";
  const time_t t = static_cast<time_t>(e.epoch);
  struct tm local;
  localtime_r(&t, &local);
  char buf[24];
  strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &local);
  return buf;
}

}  // namespace events
