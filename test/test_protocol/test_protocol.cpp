#include <string.h>
#include <unity.h>

#include <vector>

#include "Crc.h"
#include "FlapSet.h"
#include "Protocol.h"

using sf::BusCommand;
using sf::ModuleStatus;

void setUp() {}
void tearDown() {}

static std::vector<uint8_t> encode(BusCommand c, std::vector<uint8_t> payload) {
  uint8_t buf[sf::kMaxFrameSize];
  size_t n = sf::encodeCommand(c, payload.data(), payload.size(), buf, sizeof(buf));
  return std::vector<uint8_t>(buf, buf + n);
}

static void test_command_round_trip() {
  std::vector<uint8_t> f = encode(BusCommand::ShowFlap, {12});
  TEST_ASSERT_EQUAL_size_t(4, f.size());
  TEST_ASSERT_EQUAL_UINT8(0x01, f[0]);
  TEST_ASSERT_EQUAL_UINT8(12, f[1]);

  BusCommand c;
  const uint8_t* p = nullptr;
  size_t n = 99;
  TEST_ASSERT_TRUE(sf::decodeCommand(f.data(), f.size(), c, p, n));
  TEST_ASSERT_EQUAL(BusCommand::ShowFlap, c);
  TEST_ASSERT_EQUAL_size_t(1, n);
  TEST_ASSERT_EQUAL_UINT8(12, p[0]);

  f = encode(BusCommand::Calibrate, {});
  TEST_ASSERT_EQUAL_size_t(3, f.size());
  TEST_ASSERT_TRUE(sf::decodeCommand(f.data(), f.size(), c, p, n));
  TEST_ASSERT_EQUAL(BusCommand::Calibrate, c);
  TEST_ASSERT_EQUAL_size_t(0, n);
}

static void test_encode_refuses_wrong_payloads() {
  TEST_ASSERT_EQUAL_size_t(0, encode(BusCommand::ShowFlap, {}).size());
  TEST_ASSERT_EQUAL_size_t(0, encode(BusCommand::ShowFlap, {1, 2}).size());
  TEST_ASSERT_EQUAL_size_t(0, encode(BusCommand::Assign, {1, 2, 3}).size());
  TEST_ASSERT_EQUAL_size_t(0, encode(BusCommand::ShowFlaps, {0, 3, 1, 2}).size());  // count says 3, has 2
  uint8_t small[3];
  uint8_t flap = 1;
  TEST_ASSERT_EQUAL_size_t(0, sf::encodeCommand(BusCommand::ShowFlap, &flap, 1, small, sizeof(small)));
}

static void test_decode_rejects_damage() {
  std::vector<uint8_t> f = encode(BusCommand::SetZeroOffset, {0x34, 0x12});
  BusCommand c;
  const uint8_t* p;
  size_t n;
  for (size_t i = 0; i < f.size(); i++) {
    std::vector<uint8_t> bad = f;
    bad[i] ^= 0x10;
    TEST_ASSERT_FALSE(sf::decodeCommand(bad.data(), bad.size(), c, p, n));
  }
  TEST_ASSERT_FALSE(sf::decodeCommand(f.data(), f.size() - 1, c, p, n));  // cut short
  TEST_ASSERT_FALSE(sf::decodeCommand(f.data(), 2, c, p, n));
  TEST_ASSERT_FALSE(sf::decodeCommand(f.data(), 0, c, p, n));
  // An I2C read of a missing device gives 0xFF bytes
  std::vector<uint8_t> ff(8, 0xFF);
  TEST_ASSERT_FALSE(sf::decodeCommand(ff.data(), ff.size(), c, p, n));
}

// A frame with a correct CRC, whatever the bytes.
static std::vector<uint8_t> rawFrame(std::vector<uint8_t> bytes) {
  uint16_t crc = sf::crc16(bytes.data(), bytes.size());
  bytes.push_back(static_cast<uint8_t>(crc));
  bytes.push_back(static_cast<uint8_t>(crc >> 8));
  return bytes;
}

static void test_decode_rejects_unknown_commands_and_wrong_lengths() {
  BusCommand c;
  const uint8_t* p;
  size_t n;
  std::vector<uint8_t> f = rawFrame({0x01, 12});
  TEST_ASSERT_TRUE(sf::decodeCommand(f.data(), f.size(), c, p, n));  // the helper works

  f = rawFrame({0x7E});  // no such command
  TEST_ASSERT_FALSE(sf::decodeCommand(f.data(), f.size(), c, p, n));
  f = rawFrame({0x00});
  TEST_ASSERT_FALSE(sf::decodeCommand(f.data(), f.size(), c, p, n));
  f = rawFrame({0x01, 12, 13});  // ShowFlap with two flaps
  TEST_ASSERT_FALSE(sf::decodeCommand(f.data(), f.size(), c, p, n));
  f = rawFrame({0x02, 0, 3, 1, 2});  // ShowFlaps: count 3, two flaps
  TEST_ASSERT_FALSE(sf::decodeCommand(f.data(), f.size(), c, p, n));
}

static void test_show_flaps() {
  std::vector<uint8_t> f = encode(BusCommand::ShowFlaps, {2, 3, 10, 11, 12});
  TEST_ASSERT_EQUAL_size_t(8, f.size());
  BusCommand c;
  const uint8_t* p;
  size_t n;
  TEST_ASSERT_TRUE(sf::decodeCommand(f.data(), f.size(), c, p, n));

  uint8_t flap = 0;
  TEST_ASSERT_FALSE(sf::flapForPosition(p, n, 1, flap));
  TEST_ASSERT_TRUE(sf::flapForPosition(p, n, 2, flap));
  TEST_ASSERT_EQUAL_UINT8(10, flap);
  TEST_ASSERT_TRUE(sf::flapForPosition(p, n, 4, flap));
  TEST_ASSERT_EQUAL_UINT8(12, flap);
  TEST_ASSERT_FALSE(sf::flapForPosition(p, n, 5, flap));
  TEST_ASSERT_FALSE(sf::flapForPosition(p, n, 0xFF, flap));  // module without a position
}

static void test_show_flaps_fits_17_modules_per_message() {
  TEST_ASSERT_EQUAL_size_t(17, sf::kMaxFlapsPerFrame);
  std::vector<uint8_t> payload = {0, 17};
  payload.resize(2 + 17, 5);
  TEST_ASSERT_EQUAL_size_t(sf::kMaxFrameSize, encode(BusCommand::ShowFlaps, payload).size());
  payload[1] = 18;
  payload.push_back(5);
  TEST_ASSERT_EQUAL_size_t(0, encode(BusCommand::ShowFlaps, payload).size());
}

static void test_show_flaps_frames_for_a_line() {
  std::vector<uint8_t> line(30);
  for (size_t i = 0; i < line.size(); i++) line[i] = static_cast<uint8_t>(i % sf::kFlapCount);
  std::vector<std::vector<uint8_t>> frames = sf::showFlapsFrames(line);
  TEST_ASSERT_EQUAL_size_t(2, frames.size());  // 17 + 13

  BusCommand c;
  const uint8_t* p;
  size_t n;
  uint8_t flap = 0;
  TEST_ASSERT_TRUE(sf::decodeCommand(frames[0].data(), frames[0].size(), c, p, n));
  TEST_ASSERT_EQUAL(BusCommand::ShowFlaps, c);
  TEST_ASSERT_TRUE(sf::flapForPosition(p, n, 16, flap));
  TEST_ASSERT_EQUAL_UINT8(16, flap);
  TEST_ASSERT_FALSE(sf::flapForPosition(p, n, 17, flap));
  TEST_ASSERT_TRUE(sf::decodeCommand(frames[1].data(), frames[1].size(), c, p, n));
  TEST_ASSERT_TRUE(sf::flapForPosition(p, n, 29, flap));
  TEST_ASSERT_EQUAL_UINT8(29, flap);
  TEST_ASSERT_FALSE(sf::flapForPosition(p, n, 16, flap));
  for (const std::vector<uint8_t>& f : frames) TEST_ASSERT_TRUE(f.size() <= sf::kMaxFrameSize);

  TEST_ASSERT_EQUAL_size_t(1, sf::showFlapsFrames(std::vector<uint8_t>(10, 1)).size());
  TEST_ASSERT_EQUAL_size_t(0, sf::showFlapsFrames({}).size());
}

static void test_unplace_and_addresses() {
  std::vector<uint8_t> f = encode(BusCommand::Unplace, {0x0A});
  TEST_ASSERT_EQUAL_size_t(4, f.size());
  BusCommand c;
  const uint8_t* p;
  size_t n;
  TEST_ASSERT_TRUE(sf::decodeCommand(f.data(), f.size(), c, p, n));
  TEST_ASSERT_EQUAL(BusCommand::Unplace, c);
  TEST_ASSERT_EQUAL_size_t(0, encode(BusCommand::Unplace, {}).size());

  TEST_ASSERT_EQUAL_UINT8(0x08, sf::addressForPosition(0));
  TEST_ASSERT_EQUAL_UINT8(0x3F, sf::addressForPosition(55));  // last one below the temporary range
  TEST_ASSERT_EQUAL_UINT8(sf::kI2cAddressMax, sf::addressForPosition(sf::kMaxPosition));
}

static void test_jog_and_zero_here() {
  std::vector<uint8_t> f = encode(BusCommand::Jog, {0x17, 0x00});
  TEST_ASSERT_EQUAL_size_t(5, f.size());
  BusCommand c;
  const uint8_t* p;
  size_t n;
  TEST_ASSERT_TRUE(sf::decodeCommand(f.data(), f.size(), c, p, n));
  TEST_ASSERT_EQUAL(BusCommand::Jog, c);
  TEST_ASSERT_EQUAL_UINT16(23, sf::getU16(p));
  TEST_ASSERT_EQUAL_size_t(0, encode(BusCommand::Jog, {1}).size());

  f = encode(BusCommand::ZeroHere, {});
  TEST_ASSERT_EQUAL_size_t(3, f.size());
  TEST_ASSERT_TRUE(sf::decodeCommand(f.data(), f.size(), c, p, n));
  TEST_ASSERT_EQUAL(BusCommand::ZeroHere, c);
  TEST_ASSERT_EQUAL_size_t(0, encode(BusCommand::ZeroHere, {1}).size());
  TEST_ASSERT_EQUAL_STRING("zero here", sf::commandName(BusCommand::ZeroHere));
}

static void test_update_offer() {
  sf::UpdateOffer o;
  o.buildId = 0x0AD7F8D0;
  o.networkId = 0x4D2C53;
  o.channel = 6;
  memcpy(o.password, "k3x9q0za", 9);
  uint8_t payload[sf::kUpdateOfferSize];
  sf::encodeUpdateOffer(o, payload);
  std::vector<uint8_t> f = encode(BusCommand::UpdateFirmware,
                                  std::vector<uint8_t>(payload, payload + sizeof(payload)));
  TEST_ASSERT_EQUAL_size_t(1 + sf::kUpdateOfferSize + 2, f.size());
  TEST_ASSERT_TRUE(f.size() <= sf::kMaxFrameSize);
  BusCommand c;
  const uint8_t* p;
  size_t n;
  TEST_ASSERT_TRUE(sf::decodeCommand(f.data(), f.size(), c, p, n));
  TEST_ASSERT_EQUAL(BusCommand::UpdateFirmware, c);
  sf::UpdateOffer back;
  TEST_ASSERT_TRUE(sf::decodeUpdateOffer(p, n, back));
  TEST_ASSERT_EQUAL_UINT32(0x0AD7F8D0, back.buildId);
  TEST_ASSERT_EQUAL_UINT32(0x4D2C53, back.networkId);
  TEST_ASSERT_EQUAL_UINT8(6, back.channel);
  TEST_ASSERT_EQUAL_STRING("k3x9q0za", back.password);
  TEST_ASSERT_EQUAL_STRING("SplitFlap-update-4D2C53", sf::updateNetworkName(back.networkId).c_str());
  TEST_ASSERT_EQUAL_STRING("update firmware", sf::commandName(BusCommand::UpdateFirmware));

  payload[10] = 'K';  // only a-z and 0-9
  TEST_ASSERT_FALSE(sf::decodeUpdateOffer(payload, sizeof(payload), back));
  TEST_ASSERT_FALSE(sf::decodeUpdateOffer(payload, sizeof(payload) - 1, back));
  TEST_ASSERT_EQUAL_size_t(0, encode(BusCommand::UpdateFirmware, {1, 2, 3}).size());
}

static ModuleStatus sampleStatus() {
  ModuleStatus s;
  s.chipId = 0x00ABCDEF;
  s.position = 4;
  s.state = sf::MotorState::Moving;
  s.flags = sf::kFlagHomed | sf::kFlagHallActive;
  s.flap = sf::kUnknownFlap;
  s.targetFlap = 27;
  s.stalls = 1;
  s.badFrames = 2;
  s.uptimeMinutes = 4321;
  s.buildId = 0xDEADBEEF;
  s.zeroOffset = 321;
  s.stepsPerRev = 2038;
  s.rpm = 15;
  s.driveMode = 1;
  return s;
}

static void test_both_replies_round_trip() {
  uint8_t status[sf::kReplySize];
  uint8_t info[sf::kReplySize];
  TEST_ASSERT_EQUAL_size_t(sf::kReplySize, sf::encodeStatus(sampleStatus(), status, sizeof(status)));
  TEST_ASSERT_EQUAL_size_t(sf::kReplySize, sf::encodeInfo(sampleStatus(), info, sizeof(info)));
  TEST_ASSERT_EQUAL_UINT8(0x21, status[0]);  // protocol 2, status
  TEST_ASSERT_EQUAL_UINT8(0x22, info[0]);    // protocol 2, info

  ModuleStatus s;
  sf::ReplyKind kind;
  TEST_ASSERT_TRUE(sf::decodeReply(status, sizeof(status), kind, s));
  TEST_ASSERT_TRUE(kind == sf::ReplyKind::Status);
  TEST_ASSERT_EQUAL_UINT32(0x00ABCDEF, s.chipId);
  TEST_ASSERT_EQUAL_UINT8(4, s.position);
  TEST_ASSERT_EQUAL_UINT8(27, s.targetFlap);
  TEST_ASSERT_EQUAL_UINT16(4321, s.uptimeMinutes);
  TEST_ASSERT_EQUAL_UINT32(0, s.buildId);  // not in a status reply

  TEST_ASSERT_TRUE(sf::decodeReply(info, sizeof(info), kind, s));
  TEST_ASSERT_TRUE(kind == sf::ReplyKind::Info);
  TEST_ASSERT_TRUE(s == sampleStatus());  // both together give everything

  TEST_ASSERT_EQUAL_size_t(0, sf::encodeStatus(sampleStatus(), status, sf::kReplySize - 1));
  TEST_ASSERT_EQUAL_size_t(0, sf::encodeInfo(sampleStatus(), info, sf::kReplySize - 1));
}

static void test_reply_rejects_damage_and_mixed_replies() {
  uint8_t a[sf::kReplySize];
  uint8_t b[sf::kReplySize];
  sf::encodeStatus(sampleStatus(), a, sizeof(a));
  ModuleStatus other = sampleStatus();
  other.chipId = 0x00123456;
  sf::encodeStatus(other, b, sizeof(b));

  ModuleStatus s;
  sf::ReplyKind kind;
  for (size_t i = 0; i < sf::kReplySize; i++) {
    uint8_t bad[sf::kReplySize];
    for (size_t j = 0; j < sf::kReplySize; j++) bad[j] = a[j];
    bad[i] ^= 0x04;
    TEST_ASSERT_FALSE(sf::decodeReply(bad, sizeof(bad), kind, s));
  }

  // Two modules answering at once: on the bus, a 0 from either wins
  uint8_t mixed[sf::kReplySize];
  for (size_t j = 0; j < sf::kReplySize; j++) mixed[j] = a[j] & b[j];
  TEST_ASSERT_FALSE(sf::decodeReply(mixed, sizeof(mixed), kind, s));

  TEST_ASSERT_FALSE(sf::decodeReply(a, sf::kReplySize - 1, kind, s));
  uint8_t ff[sf::kReplySize];
  for (uint8_t& x : ff) x = 0xFF;  // nothing sent
  TEST_ASSERT_FALSE(sf::decodeReply(ff, sizeof(ff), kind, s));

  // Another protocol version, with a correct CRC
  uint8_t v1[sf::kReplySize];
  sf::encodeStatus(sampleStatus(), v1, sizeof(v1));
  v1[0] = 0x11;
  sf::putU16(v1 + sf::kReplySize - 2, sf::crc16(v1, sf::kReplySize - 2));
  TEST_ASSERT_FALSE(sf::decodeReply(v1, sizeof(v1), kind, s));
}

static void test_messages_fit_the_slave_timeout() {
  // 10 ms per transfer, 0.36 ms per byte at 25 kHz, plus the address byte
  TEST_ASSERT_TRUE((sf::kMaxFrameSize + 1) * 0.36 <= 8.5);
  TEST_ASSERT_TRUE((sf::kReplySize + 1) * 0.36 <= 6.0);
  uint8_t frame[sf::kMaxFrameSize];
  const uint8_t assign[6] = {1, 2, 3, 4, 5, 6};
  TEST_ASSERT_TRUE(sf::encodeCommand(BusCommand::Assign, assign, 6, frame, sizeof(frame)) > 0);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_command_round_trip);
  RUN_TEST(test_encode_refuses_wrong_payloads);
  RUN_TEST(test_decode_rejects_damage);
  RUN_TEST(test_decode_rejects_unknown_commands_and_wrong_lengths);
  RUN_TEST(test_show_flaps);
  RUN_TEST(test_show_flaps_fits_17_modules_per_message);
  RUN_TEST(test_show_flaps_frames_for_a_line);
  RUN_TEST(test_unplace_and_addresses);
  RUN_TEST(test_jog_and_zero_here);
  RUN_TEST(test_update_offer);
  RUN_TEST(test_both_replies_round_trip);
  RUN_TEST(test_reply_rejects_damage_and_mixed_replies);
  RUN_TEST(test_messages_fit_the_slave_timeout);
  return UNITY_END();
}
