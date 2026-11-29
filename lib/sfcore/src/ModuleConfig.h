#pragma once

// The settings every module keeps in its EEPROM, and their byte format.
//
// Format (little endian): "SFCG", format version, payload length, payload,
// CRC-32 of everything before it. A later firmware adds fields at the end of
// the payload, so the length grows: it reads shorter payloads with defaults for
// the missing fields, and older firmware ignores fields it doesn't know. Saved
// settings survive updates both ways. The version changes only if the format
// becomes incompatible.

#include <stddef.h>
#include <stdint.h>

namespace sf {

enum class Role : uint8_t { Module = 0, Master = 1 };

// How the motor coils are driven.
enum class DriveMode : uint8_t {
  Wave = 0,  // one coil at a time: less current
  Full = 1,  // two coils at a time: more torque, about twice the current
};

constexpr uint8_t kNoPosition = 0xFF;  // the order hasn't been set
constexpr uint8_t kNoAddress = 0;      // no I2C address picked yet
constexpr uint8_t kI2cAddressMin = 0x08;
constexpr uint8_t kI2cAddressMax = 0x77;
constexpr uint8_t kMaxPosition = 0x6F;  // 112 places (positions 0-111)
constexpr uint8_t kDefaultRpm = 15;
constexpr uint8_t kMaxRpm = 30;
constexpr uint16_t kMaxZeroOffset = 4095;  // motor steps

struct ModuleConfig {
  Role role = Role::Module;
  uint8_t position = kNoPosition;  // place in the row, 0 = leftmost
  uint8_t address = kNoAddress;    // I2C address
  uint16_t zeroOffset = 0;         // motor steps from the magnet to flap 0
  uint8_t rpm = kDefaultRpm;
  DriveMode driveMode = DriveMode::Wave;
};

bool operator==(const ModuleConfig& a, const ModuleConfig& b);
inline bool operator!=(const ModuleConfig& a, const ModuleConfig& b) { return !(a == b); }

// EEPROM bytes reserved for the config. Leaves room for later fields.
constexpr size_t kConfigStorageSize = 64;

enum class ConfigStatus : uint8_t {
  Ok,
  Blank,       // erased flash (all 0xFF), e.g. a new D1 Mini
  BadMagic,    // something else is stored there, e.g. the old firmware's config
  BadVersion,  // saved in an incompatible format
  BadCrc,      // damaged
};

const char* configStatusName(ConfigStatus status);

// Writes config to buf. Returns the bytes written, or 0 if size is too small.
size_t encodeConfig(const ModuleConfig& config, uint8_t* buf, size_t size);

// Reads a config from buf. On any status but Ok, config is set to the defaults.
// Out-of-range values are replaced by defaults (see sanitizeConfig).
ConfigStatus decodeConfig(const uint8_t* buf, size_t size, ModuleConfig& config);

// Replaces out-of-range values with defaults. Returns true if it changed anything.
bool sanitizeConfig(ModuleConfig& config);

}  // namespace sf
