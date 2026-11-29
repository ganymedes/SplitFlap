#include "ResetCounter.h"

#include <Arduino.h>
#include <user_interface.h>

namespace reset_counter {

namespace {

// RTC user memory is addressed in 4-byte blocks. The first 128 bytes
// (blocks 0-31) are used by OTA updates (eboot), so stay well clear.
constexpr uint32_t kBlock = 64;
constexpr uint32_t kMagic = 0x5346524Bu;  // "SFRK"

struct Stored {
  uint32_t magic;
  uint32_t count;
};

bool gPending = false;

void write(uint32_t count) {
  Stored s = {kMagic, count};
  ESP.rtcUserMemoryWrite(kBlock, reinterpret_cast<uint32_t*>(&s), sizeof(s));
}

}  // namespace

uint8_t countBoot() {
  const rst_info* info = ESP.getResetInfoPtr();
  if (!info || info->reason != REASON_EXT_SYS_RST) {
    write(0);
    return 0;
  }

  Stored s = {0, 0};
  ESP.rtcUserMemoryRead(kBlock, reinterpret_cast<uint32_t*>(&s), sizeof(s));
  uint32_t count = (s.magic == kMagic && s.count < 100) ? s.count + 1 : 1;
  write(count);
  gPending = true;
  return static_cast<uint8_t>(count);
}

void update() {
  if (gPending && millis() > kWindowMs) {
    write(0);
    gPending = false;
  }
}

}  // namespace reset_counter
