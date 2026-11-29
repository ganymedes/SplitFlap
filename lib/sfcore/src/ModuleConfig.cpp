#include "ModuleConfig.h"

#include "Crc.h"

namespace sf {

namespace {

const uint8_t kMagic[4] = {'S', 'F', 'C', 'G'};
constexpr uint8_t kFormatVersion = 1;
constexpr size_t kHeaderSize = 6;  // magic, version, payload length
constexpr size_t kCrcSize = 4;

// Payload offsets. Append new fields only; never move or remove one.
constexpr size_t kRole = 0;
constexpr size_t kPosition = 1;
constexpr size_t kAddress = 2;
constexpr size_t kZeroOffset = 3;  // 2 bytes
constexpr size_t kRpm = 5;
constexpr size_t kDriveMode = 6;
constexpr size_t kPayloadSize = 7;

static_assert(kHeaderSize + kPayloadSize + kCrcSize <= kConfigStorageSize,
              "config doesn't fit its EEPROM space");

void putU32(uint8_t* p, uint32_t v) {
  for (int i = 0; i < 4; i++) p[i] = static_cast<uint8_t>(v >> (8 * i));
}

uint32_t getU32(const uint8_t* p) {
  return static_cast<uint32_t>(p[0]) | static_cast<uint32_t>(p[1]) << 8 |
         static_cast<uint32_t>(p[2]) << 16 | static_cast<uint32_t>(p[3]) << 24;
}

}  // namespace

bool operator==(const ModuleConfig& a, const ModuleConfig& b) {
  return a.role == b.role && a.position == b.position && a.address == b.address &&
         a.zeroOffset == b.zeroOffset && a.rpm == b.rpm && a.driveMode == b.driveMode;
}

const char* configStatusName(ConfigStatus status) {
  switch (status) {
    case ConfigStatus::Ok: return "ok";
    case ConfigStatus::Blank: return "blank";
    case ConfigStatus::BadMagic: return "not a config";
    case ConfigStatus::BadVersion: return "incompatible version";
    case ConfigStatus::BadCrc: return "damaged";
  }
  return "?";
}

size_t encodeConfig(const ModuleConfig& config, uint8_t* buf, size_t size) {
  const size_t total = kHeaderSize + kPayloadSize + kCrcSize;
  if (size < total) return 0;

  for (int i = 0; i < 4; i++) buf[i] = kMagic[i];
  buf[4] = kFormatVersion;
  buf[5] = kPayloadSize;

  uint8_t* p = buf + kHeaderSize;
  p[kRole] = static_cast<uint8_t>(config.role);
  p[kPosition] = config.position;
  p[kAddress] = config.address;
  p[kZeroOffset] = static_cast<uint8_t>(config.zeroOffset);
  p[kZeroOffset + 1] = static_cast<uint8_t>(config.zeroOffset >> 8);
  p[kRpm] = config.rpm;
  p[kDriveMode] = static_cast<uint8_t>(config.driveMode);

  putU32(buf + kHeaderSize + kPayloadSize, crc32(buf, kHeaderSize + kPayloadSize));
  return total;
}

ConfigStatus decodeConfig(const uint8_t* buf, size_t size, ModuleConfig& config) {
  config = ModuleConfig();
  if (size < kHeaderSize + kCrcSize) return ConfigStatus::BadMagic;

  bool blank = true;
  for (size_t i = 0; i < kHeaderSize; i++) blank = blank && buf[i] == 0xFF;
  if (blank) return ConfigStatus::Blank;

  for (int i = 0; i < 4; i++) {
    if (buf[i] != kMagic[i]) return ConfigStatus::BadMagic;
  }
  if (buf[4] != kFormatVersion) return ConfigStatus::BadVersion;

  const size_t len = buf[5];
  if (kHeaderSize + len + kCrcSize > size) return ConfigStatus::BadCrc;
  if (getU32(buf + kHeaderSize + len) != crc32(buf, kHeaderSize + len)) return ConfigStatus::BadCrc;

  const uint8_t* p = buf + kHeaderSize;
  if (len > kRole) config.role = static_cast<Role>(p[kRole]);
  if (len > kPosition) config.position = p[kPosition];
  if (len > kAddress) config.address = p[kAddress];
  if (len > kZeroOffset + 1) config.zeroOffset = static_cast<uint16_t>(p[kZeroOffset] | p[kZeroOffset + 1] << 8);
  if (len > kRpm) config.rpm = p[kRpm];
  if (len > kDriveMode) config.driveMode = static_cast<DriveMode>(p[kDriveMode]);

  sanitizeConfig(config);
  return ConfigStatus::Ok;
}

bool sanitizeConfig(ModuleConfig& config) {
  const ModuleConfig defaults;
  bool changed = false;

  if (config.role != Role::Module && config.role != Role::Master) {
    config.role = defaults.role;
    changed = true;
  }
  if (config.position != kNoPosition && config.position > kMaxPosition) {
    config.position = defaults.position;
    changed = true;
  }
  if (config.address != kNoAddress &&
      (config.address < kI2cAddressMin || config.address > kI2cAddressMax)) {
    config.address = defaults.address;
    changed = true;
  }
  if (config.zeroOffset > kMaxZeroOffset) {
    config.zeroOffset = defaults.zeroOffset;
    changed = true;
  }
  if (config.rpm < 1 || config.rpm > kMaxRpm) {
    config.rpm = defaults.rpm;
    changed = true;
  }
  if (config.driveMode != DriveMode::Wave && config.driveMode != DriveMode::Full) {
    config.driveMode = defaults.driveMode;
    changed = true;
  }
  return changed;
}

}  // namespace sf
