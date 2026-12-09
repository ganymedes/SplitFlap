#pragma once

// The I2C messages between the master and the modules.
//
// Master -> module: an I2C write to the module's address, or to address 0
// (general call) for every module at once:
//   [command][payload][CRC-16 of command and payload, little endian]
// Module -> master: an I2C read of kReplySize bytes, a status or an info
// reply (see ModuleStatus). The module sends an info reply on every 4th read
// and right after its info changed, else a status reply.
//
// Size limits: the ESP8266 I2C slave takes at most 32 bytes per transfer, and
// it drops a transfer that isn't finished 10 ms after its start (twi_timeout_ms
// in the core). At our 40 kHz a byte takes 0.33 ms (measured on the row of 10:
// 20 bytes with the address took 6.5 ms; at 25 kHz 10.4 ms, so they never
// arrived). So a write is at most kMaxFrameSize bytes (7.5 ms with the address
// byte), and a reply kReplySize (5.2 ms): during a read the module also holds
// the clock until its loop() has prepared the reply. All numbers are little
// endian.

#include <stddef.h>
#include <stdint.h>

#include <string>
#include <vector>

#include "ModuleConfig.h"

namespace sf {

constexpr uint8_t kProtocolVersion = 2;
constexpr size_t kMaxFrameSize = 22;
constexpr uint8_t kGeneralCallAddress = 0;

// Modules without a position pick a random address in this range. The order
// wizard gives each placed module the address addressForPosition().
constexpr uint8_t kTempAddressMin = 0x40;
constexpr uint8_t kTempAddressMax = 0x77;

// 0x08 + position: positions 0-55 lie below the temporary range. A higher
// position can share an address with an unplaced module for a while; the
// master's scan then moves the unplaced one (PickNewAddress).
inline uint8_t addressForPosition(uint8_t position) {
  return static_cast<uint8_t>(kI2cAddressMin + position);
}

enum class BusCommand : uint8_t {
  ShowFlap = 0x01,        // [flap]
  ShowFlaps = 0x02,       // [first position][count][flap]...: each module takes the flap for its position
  Calibrate = 0x03,       // []: find the magnet again, then show the last flap again
  SetZeroOffset = 0x04,   // [steps u16]
  SetSpeed = 0x05,        // [rpm]
  SetDriveMode = 0x06,    // [DriveMode]
  Assign = 0x07,          // [chip id u32][position][address]: only the module with that chip id;
                          // address 0: pick a temporary one (with position kNoPosition)
  PickNewAddress = 0x08,  // [address]: modules without a position at that address pick another
  Reboot = 0x09,          // []
  FactoryReset = 0x0A,    // [chip id u32]: only the module with that chip id
  Unplace = 0x0B,         // [address]: modules at that address forget their position and pick
                          // a temporary address (two placed modules answered at one address)
  Jog = 0x0C,             // [steps u16]: turn that many steps forward (to find the zero offset)
  ZeroHere = 0x0D,        // []: the position now becomes the blank flap (saves the zero offset)
  UpdateFirmware = 0x0E,  // [UpdateOffer]: join the master's update WiFi and download its firmware
};

const char* commandName(BusCommand command);

// The payload of UpdateFirmware: the master's update WiFi (it opens it for
// the update, see FirmwareUpdate.h) and the build the module will get. The
// module downloads http://<the WiFi's gateway>/firmware.bin.
constexpr size_t kUpdatePasswordLength = 8;  // WPA2 needs at least 8
struct UpdateOffer {
  uint32_t buildId = 0;  // the master's build
  uint32_t networkId = 0;  // the WiFi's name is updateNetworkName(networkId) (24 bits)
  uint8_t channel = 0;     // the WiFi's channel (the master's), 0: unknown
  char password[kUpdatePasswordLength + 1] = {};  // letters a-z and digits
};
constexpr size_t kUpdateOfferSize = 4 + 3 + 1 + kUpdatePasswordLength;
static_assert(1 + kUpdateOfferSize + 2 <= kMaxFrameSize, "an offer must fit one message");

// Fills `out` (kUpdateOfferSize bytes).
void encodeUpdateOffer(const UpdateOffer& offer, uint8_t* out);
// Checks the password's characters too.
bool decodeUpdateOffer(const uint8_t* payload, size_t len, UpdateOffer& offer);
// "SplitFlap-update-4D2C53"
std::string updateNetworkName(uint32_t networkId);

// Most flaps one ShowFlaps message can carry.
constexpr size_t kMaxFlapsPerFrame = kMaxFrameSize - 1 - 2 - 2;  // command, first, count, CRC

// Builds a message. Returns its length, or 0 if it doesn't fit or the
// payload length is wrong for the command.
size_t encodeCommand(BusCommand command, const uint8_t* payload, size_t payloadLen, uint8_t* out,
                     size_t outSize);

// Checks a received message: known command, payload length, CRC.
// On success, payload points into frame.
bool decodeCommand(const uint8_t* frame, size_t len, BusCommand& command, const uint8_t*& payload,
                   size_t& payloadLen);

// Whether the payload has the right length for the command (for ShowFlaps:
// the count byte matches the flaps that follow).
bool payloadOk(BusCommand command, const uint8_t* payload, size_t payloadLen);

// For a ShowFlaps payload: the flap for `position`, if the message has one.
bool flapForPosition(const uint8_t* payload, size_t payloadLen, uint8_t position, uint8_t& flap);

// Builds the ShowFlaps messages for a whole line (flap per position, from 0),
// kMaxFlapsPerFrame positions per message.
std::vector<std::vector<uint8_t>> showFlapsFrames(const std::vector<uint8_t>& line);

enum class MotorState : uint8_t {
  Idle = 0,     // standing still, flap known
  Moving = 1,   // turning to a flap
  Homing = 2,   // turning to find the magnet
  Stalled = 3,  // the magnet didn't come; waits for Calibrate
};

const char* motorStateName(MotorState state);

constexpr uint8_t kUnknownFlap = 0xFF;

// Bits in ModuleStatus::flags
constexpr uint8_t kFlagHomed = 0x01;       // the motor knows its position
constexpr uint8_t kFlagHallActive = 0x02;  // the magnet is at the sensor now
constexpr uint8_t kFlagMaster = 0x04;      // this module is the master
constexpr uint8_t kFlagUpdating = 0x08;    // took an UpdateFirmware offer; doesn't answer while it downloads
constexpr uint8_t kFlagUpdateNoWifi = 0x10;  // its last update couldn't join the master's update WiFi
constexpr uint8_t kFlagUpdateFailed = 0x20;  // its last update failed (download or flashing)

// What the master knows about a module, from its two kinds of reply.
struct ModuleStatus {
  // In both replies
  uint32_t chipId = 0;  // unique per D1 Mini (24 bits)

  // Status reply
  uint8_t position = 0xFF;
  MotorState state = MotorState::Idle;
  uint8_t flags = 0;
  uint8_t flap = kUnknownFlap;        // shown now; kUnknownFlap while moving or not homed
  uint8_t targetFlap = kUnknownFlap;  // last flap asked for
  uint8_t stalls = 0;     // stalls since boot, stops at 255
  uint8_t badFrames = 0;  // messages rejected since boot (bad CRC, length or command), stops at 255
  uint16_t uptimeMinutes = 0;  // since boot, stops at 65535

  // Info reply
  uint32_t buildId = 0;  // firmware build, see BuildInfo
  uint16_t zeroOffset = 0;
  uint16_t stepsPerRev = 0;  // measured, or the nominal value until measured
  uint8_t rpm = 0;
  uint8_t driveMode = 0;
};

bool operator==(const ModuleStatus& a, const ModuleStatus& b);

enum class ReplyKind : uint8_t { Status = 1, Info = 2 };

// Both replies: [protocol version << 4 | kind][chip id, 3 bytes][fields][CRC-16]
constexpr size_t kReplySize = 15;
static_assert(kReplySize <= 32, "a reply must fit one I2C transfer");

// Write the status or the info reply of `status`. Return kReplySize, or 0 if
// outSize is too small.
size_t encodeStatus(const ModuleStatus& status, uint8_t* out, size_t outSize);
size_t encodeInfo(const ModuleStatus& status, uint8_t* out, size_t outSize);

// Checks length, protocol version, kind and CRC, then sets `kind` and the
// fields of that reply (and chipId) in `status`; the others stay.
bool decodeReply(const uint8_t* in, size_t len, ReplyKind& kind, ModuleStatus& status);

// Little-endian helpers.
inline uint16_t getU16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | p[1] << 8); }
inline uint32_t getU32(const uint8_t* p) {
  return static_cast<uint32_t>(p[0]) | static_cast<uint32_t>(p[1]) << 8 |
         static_cast<uint32_t>(p[2]) << 16 | static_cast<uint32_t>(p[3]) << 24;
}
inline void putU16(uint8_t* p, uint16_t v) {
  p[0] = static_cast<uint8_t>(v);
  p[1] = static_cast<uint8_t>(v >> 8);
}
inline void putU32(uint8_t* p, uint32_t v) {
  for (int i = 0; i < 4; i++) p[i] = static_cast<uint8_t>(v >> (8 * i));
}

}  // namespace sf
