#include "CrashLog.h"

#include <Arduino.h>
#include <user_interface.h>

namespace crashlog {

namespace {

// RTC memory survives a restart. Blocks 0-31 belong to the OTA update,
// ResetCounter uses block 64.
constexpr uint32_t kBlock = 80;
constexpr size_t kWords = 12;  // a marker, then up to 11 addresses
constexpr uint32_t kMarker = 0xC7A5E001;

bool isCode(uint32_t v) {
  return (v >= 0x40200000 && v < 0x40300000)     // flash
         || (v >= 0x40100000 && v < 0x40108000);  // IRAM
}

}  // namespace

void report(sf::Out& log) {
  const rst_info* reset = ESP.getResetInfoPtr();
  uint32_t saved[kWords];
  ESP.rtcUserMemoryRead(kBlock, saved, sizeof(saved));
  const bool haveStack = saved[0] == kMarker;
  if (haveStack) {
    saved[0] = 0;
    ESP.rtcUserMemoryWrite(kBlock, saved, sizeof(saved));
  }
  if (reset->reason != REASON_EXCEPTION_RST && reset->reason != REASON_SOFT_WDT_RST &&
      reset->reason != REASON_WDT_RST) {
    return;
  }
  log.printf("Crash: exception %u at 0x%08X, address 0x%08X\n", static_cast<unsigned>(reset->exccause),
             static_cast<unsigned>(reset->epc1), static_cast<unsigned>(reset->excvaddr));
  if (!haveStack) return;
  char line[kWords * 11 + 16] = "Crash: stack";
  size_t len = strlen(line);
  for (size_t i = 1; i < kWords && saved[i]; i++) {
    len += snprintf(line + len, sizeof(line) - len, " %08X", static_cast<unsigned>(saved[i]));
  }
  log.println(line);
}

}  // namespace crashlog

// The core calls this when the firmware crashes, just before the restart.
extern "C" void custom_crash_callback(struct rst_info*, uint32_t stack, uint32_t stackEnd) {
  uint32_t saved[crashlog::kWords] = {crashlog::kMarker};
  size_t n = 1;
  for (uint32_t p = stack; p + 4 <= stackEnd && n < crashlog::kWords; p += 4) {
    const uint32_t v = *reinterpret_cast<const uint32_t*>(p);
    if (crashlog::isCode(v)) saved[n++] = v;
  }
  ESP.rtcUserMemoryWrite(crashlog::kBlock, saved, sizeof(saved));
}
