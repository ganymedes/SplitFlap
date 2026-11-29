#include "Protocol.h"

#include "Crc.h"

namespace sf {

namespace {

constexpr size_t kCrcSize = 2;

bool knownCommand(uint8_t c) {
  return c >= static_cast<uint8_t>(BusCommand::ShowFlap) &&
         c <= static_cast<uint8_t>(BusCommand::Unplace);
}

}  // namespace

const char* commandName(BusCommand command) {
  switch (command) {
    case BusCommand::ShowFlap: return "show flap";
    case BusCommand::ShowFlaps: return "show flaps";
    case BusCommand::Calibrate: return "calibrate";
    case BusCommand::SetZeroOffset: return "set zero offset";
    case BusCommand::SetSpeed: return "set speed";
    case BusCommand::SetDriveMode: return "set drive mode";
    case BusCommand::Assign: return "assign";
    case BusCommand::PickNewAddress: return "pick new address";
    case BusCommand::Reboot: return "reboot";
    case BusCommand::FactoryReset: return "factory reset";
    case BusCommand::Unplace: return "unplace";
  }
  return "?";
}

bool payloadOk(BusCommand command, const uint8_t* payload, size_t len) {
  switch (command) {
    case BusCommand::ShowFlap: return len == 1;
    case BusCommand::ShowFlaps: return len >= 2 && payload[1] == len - 2 && payload[1] <= kMaxFlapsPerFrame;
    case BusCommand::Calibrate: return len == 0;
    case BusCommand::SetZeroOffset: return len == 2;
    case BusCommand::SetSpeed: return len == 1;
    case BusCommand::SetDriveMode: return len == 1;
    case BusCommand::Assign: return len == 6;
    case BusCommand::PickNewAddress: return len == 1;
    case BusCommand::Reboot: return len == 0;
    case BusCommand::FactoryReset: return len == 4;
    case BusCommand::Unplace: return len == 1;
  }
  return false;
}

size_t encodeCommand(BusCommand command, const uint8_t* payload, size_t payloadLen, uint8_t* out,
                     size_t outSize) {
  const size_t total = 1 + payloadLen + kCrcSize;
  if (total > kMaxFrameSize || total > outSize) return 0;
  if (!payloadOk(command, payload, payloadLen)) return 0;
  out[0] = static_cast<uint8_t>(command);
  for (size_t i = 0; i < payloadLen; i++) out[1 + i] = payload[i];
  putU16(out + 1 + payloadLen, crc16(out, 1 + payloadLen));
  return total;
}

bool decodeCommand(const uint8_t* frame, size_t len, BusCommand& command, const uint8_t*& payload,
                   size_t& payloadLen) {
  if (len < 1 + kCrcSize || len > kMaxFrameSize) return false;
  if (getU16(frame + len - kCrcSize) != crc16(frame, len - kCrcSize)) return false;
  if (!knownCommand(frame[0])) return false;
  BusCommand c = static_cast<BusCommand>(frame[0]);
  const uint8_t* p = frame + 1;
  size_t n = len - 1 - kCrcSize;
  if (!payloadOk(c, p, n)) return false;
  command = c;
  payload = p;
  payloadLen = n;
  return true;
}

bool flapForPosition(const uint8_t* payload, size_t payloadLen, uint8_t position, uint8_t& flap) {
  if (payloadLen < 2) return false;
  const uint8_t first = payload[0];
  const uint8_t count = payload[1];
  if (count != payloadLen - 2 || position < first || position - first >= count) return false;
  flap = payload[2 + (position - first)];
  return true;
}

std::vector<std::vector<uint8_t>> showFlapsFrames(const std::vector<uint8_t>& line) {
  std::vector<std::vector<uint8_t>> frames;
  for (size_t first = 0; first < line.size() && first <= 0xFF; first += kMaxFlapsPerFrame) {
    const size_t count = line.size() - first < kMaxFlapsPerFrame ? line.size() - first : kMaxFlapsPerFrame;
    uint8_t payload[2 + kMaxFlapsPerFrame];
    payload[0] = static_cast<uint8_t>(first);
    payload[1] = static_cast<uint8_t>(count);
    for (size_t i = 0; i < count; i++) payload[2 + i] = line[first + i];
    uint8_t frame[kMaxFrameSize];
    const size_t n = encodeCommand(BusCommand::ShowFlaps, payload, 2 + count, frame, sizeof(frame));
    frames.emplace_back(frame, frame + n);
  }
  return frames;
}

const char* motorStateName(MotorState state) {
  switch (state) {
    case MotorState::Idle: return "idle";
    case MotorState::Moving: return "moving";
    case MotorState::Homing: return "homing";
    case MotorState::Stalled: return "stalled";
  }
  return "?";
}

bool operator==(const ModuleStatus& a, const ModuleStatus& b) {
  return a.buildId == b.buildId && a.chipId == b.chipId && a.position == b.position &&
         a.address == b.address && a.state == b.state && a.flap == b.flap &&
         a.targetFlap == b.targetFlap && a.zeroOffset == b.zeroOffset &&
         a.stepsPerRev == b.stepsPerRev && a.rpm == b.rpm && a.driveMode == b.driveMode &&
         a.flags == b.flags && a.uptime == b.uptime && a.badFrames == b.badFrames &&
         a.stalls == b.stalls;
}

size_t encodeStatus(const ModuleStatus& s, uint8_t* out, size_t outSize) {
  if (outSize < kStatusSize) return 0;
  out[0] = kProtocolVersion;
  putU32(out + 1, s.buildId);
  putU32(out + 5, s.chipId);
  out[9] = s.position;
  out[10] = s.address;
  out[11] = static_cast<uint8_t>(s.state);
  out[12] = s.flap;
  out[13] = s.targetFlap;
  putU16(out + 14, s.zeroOffset);
  putU16(out + 16, s.stepsPerRev);
  out[18] = s.rpm;
  out[19] = s.driveMode;
  out[20] = s.flags;
  putU32(out + 21, s.uptime);
  out[25] = s.badFrames;
  out[26] = s.stalls;
  putU16(out + 27, crc16(out, kStatusSize - kCrcSize));
  return kStatusSize;
}

bool decodeStatus(const uint8_t* in, size_t len, ModuleStatus& s) {
  if (len != kStatusSize) return false;
  if (getU16(in + kStatusSize - kCrcSize) != crc16(in, kStatusSize - kCrcSize)) return false;
  if (in[0] != kProtocolVersion) return false;
  s.buildId = getU32(in + 1);
  s.chipId = getU32(in + 5);
  s.position = in[9];
  s.address = in[10];
  s.state = static_cast<MotorState>(in[11]);
  s.flap = in[12];
  s.targetFlap = in[13];
  s.zeroOffset = getU16(in + 14);
  s.stepsPerRev = getU16(in + 16);
  s.rpm = in[18];
  s.driveMode = in[19];
  s.flags = in[20];
  s.uptime = getU32(in + 21);
  s.badFrames = in[25];
  s.stalls = in[26];
  return true;
}

}  // namespace sf
