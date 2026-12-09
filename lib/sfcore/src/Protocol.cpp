#include "Protocol.h"

#include <stdio.h>

#include "Crc.h"

namespace sf {

namespace {

constexpr size_t kCrcSize = 2;

bool knownCommand(uint8_t c) {
  return c >= static_cast<uint8_t>(BusCommand::ShowFlap) &&
         c <= static_cast<uint8_t>(BusCommand::UpdateFirmware);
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
    case BusCommand::Jog: return "jog";
    case BusCommand::ZeroHere: return "zero here";
    case BusCommand::UpdateFirmware: return "update firmware";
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
    case BusCommand::Jog: return len == 2;
    case BusCommand::ZeroHere: return len == 0;
    case BusCommand::UpdateFirmware: return len == kUpdateOfferSize;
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
  return a.chipId == b.chipId && a.position == b.position && a.state == b.state && a.flags == b.flags &&
         a.flap == b.flap && a.targetFlap == b.targetFlap && a.stalls == b.stalls &&
         a.badFrames == b.badFrames && a.uptimeMinutes == b.uptimeMinutes && a.buildId == b.buildId &&
         a.zeroOffset == b.zeroOffset && a.stepsPerRev == b.stepsPerRev && a.rpm == b.rpm &&
         a.driveMode == b.driveMode;
}

namespace {

void putHeader(ReplyKind kind, uint32_t chipId, uint8_t* out) {
  out[0] = static_cast<uint8_t>(kProtocolVersion << 4 | static_cast<uint8_t>(kind));
  out[1] = static_cast<uint8_t>(chipId);
  out[2] = static_cast<uint8_t>(chipId >> 8);
  out[3] = static_cast<uint8_t>(chipId >> 16);
}

void putCrc(uint8_t* out) { putU16(out + kReplySize - kCrcSize, crc16(out, kReplySize - kCrcSize)); }

}  // namespace

size_t encodeStatus(const ModuleStatus& s, uint8_t* out, size_t outSize) {
  if (outSize < kReplySize) return 0;
  putHeader(ReplyKind::Status, s.chipId, out);
  out[4] = s.position;
  out[5] = static_cast<uint8_t>(s.state);
  out[6] = s.flags;
  out[7] = s.flap;
  out[8] = s.targetFlap;
  out[9] = s.stalls;
  out[10] = s.badFrames;
  putU16(out + 11, s.uptimeMinutes);
  putCrc(out);
  return kReplySize;
}

size_t encodeInfo(const ModuleStatus& s, uint8_t* out, size_t outSize) {
  if (outSize < kReplySize) return 0;
  putHeader(ReplyKind::Info, s.chipId, out);
  putU32(out + 4, s.buildId);
  putU16(out + 8, s.zeroOffset);
  putU16(out + 10, s.stepsPerRev);
  out[12] = static_cast<uint8_t>((s.rpm & 0x7F) | (s.driveMode ? 0x80 : 0));
  putCrc(out);
  return kReplySize;
}

bool decodeReply(const uint8_t* in, size_t len, ReplyKind& kind, ModuleStatus& s) {
  if (len != kReplySize) return false;
  if (getU16(in + kReplySize - kCrcSize) != crc16(in, kReplySize - kCrcSize)) return false;
  if (in[0] >> 4 != kProtocolVersion) return false;
  const uint8_t k = in[0] & 0x0F;
  if (k != static_cast<uint8_t>(ReplyKind::Status) && k != static_cast<uint8_t>(ReplyKind::Info)) return false;
  kind = static_cast<ReplyKind>(k);
  s.chipId = static_cast<uint32_t>(in[1]) | static_cast<uint32_t>(in[2]) << 8 | static_cast<uint32_t>(in[3]) << 16;
  if (kind == ReplyKind::Status) {
    s.position = in[4];
    s.state = static_cast<MotorState>(in[5]);
    s.flags = in[6];
    s.flap = in[7];
    s.targetFlap = in[8];
    s.stalls = in[9];
    s.badFrames = in[10];
    s.uptimeMinutes = getU16(in + 11);
  } else {
    s.buildId = getU32(in + 4);
    s.zeroOffset = getU16(in + 8);
    s.stepsPerRev = getU16(in + 10);
    s.rpm = in[12] & 0x7F;
    s.driveMode = in[12] & 0x80 ? 1 : 0;
  }
  return true;
}

void encodeUpdateOffer(const UpdateOffer& offer, uint8_t* out) {
  putU32(out, offer.buildId);
  out[4] = static_cast<uint8_t>(offer.networkId);
  out[5] = static_cast<uint8_t>(offer.networkId >> 8);
  out[6] = static_cast<uint8_t>(offer.networkId >> 16);
  out[7] = offer.channel;
  for (size_t i = 0; i < kUpdatePasswordLength; i++) out[8 + i] = static_cast<uint8_t>(offer.password[i]);
}

bool decodeUpdateOffer(const uint8_t* p, size_t len, UpdateOffer& offer) {
  if (len != kUpdateOfferSize) return false;
  UpdateOffer o;
  o.buildId = getU32(p);
  o.networkId = static_cast<uint32_t>(p[4]) | static_cast<uint32_t>(p[5]) << 8 | static_cast<uint32_t>(p[6]) << 16;
  o.channel = p[7];
  for (size_t i = 0; i < kUpdatePasswordLength; i++) {
    const char c = static_cast<char>(p[8 + i]);
    if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))) return false;
    o.password[i] = c;
  }
  o.password[kUpdatePasswordLength] = 0;
  offer = o;
  return true;
}

std::string updateNetworkName(uint32_t networkId) {
  char name[32];
  snprintf(name, sizeof(name), "SplitFlap-update-%06X", static_cast<unsigned>(networkId & 0xFFFFFF));
  return name;
}

}  // namespace sf
