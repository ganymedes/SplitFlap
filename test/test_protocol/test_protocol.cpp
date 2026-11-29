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

static void test_show_flaps_fits_27_modules_per_message() {
  std::vector<uint8_t> payload = {0, 27};
  payload.resize(2 + 27, 5);
  TEST_ASSERT_EQUAL_size_t(sf::kMaxFrameSize, encode(BusCommand::ShowFlaps, payload).size());
  payload[1] = 28;
  payload.push_back(5);
  TEST_ASSERT_EQUAL_size_t(0, encode(BusCommand::ShowFlaps, payload).size());
}

static void test_show_flaps_frames_for_a_line() {
  std::vector<uint8_t> line(30);
  for (size_t i = 0; i < line.size(); i++) line[i] = static_cast<uint8_t>(i % sf::kFlapCount);
  std::vector<std::vector<uint8_t>> frames = sf::showFlapsFrames(line);
  TEST_ASSERT_EQUAL_size_t(2, frames.size());  // 27 + 3

  BusCommand c;
  const uint8_t* p;
  size_t n;
  uint8_t flap = 0;
  TEST_ASSERT_TRUE(sf::decodeCommand(frames[0].data(), frames[0].size(), c, p, n));
  TEST_ASSERT_EQUAL(BusCommand::ShowFlaps, c);
  TEST_ASSERT_TRUE(sf::flapForPosition(p, n, 26, flap));
  TEST_ASSERT_EQUAL_UINT8(26, flap);
  TEST_ASSERT_FALSE(sf::flapForPosition(p, n, 27, flap));
  TEST_ASSERT_TRUE(sf::decodeCommand(frames[1].data(), frames[1].size(), c, p, n));
  TEST_ASSERT_TRUE(sf::flapForPosition(p, n, 29, flap));
  TEST_ASSERT_EQUAL_UINT8(29, flap);
  TEST_ASSERT_FALSE(sf::flapForPosition(p, n, 26, flap));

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

static ModuleStatus sampleStatus() {
  ModuleStatus s;
  s.buildId = 0xDEADBEEF;
  s.chipId = 0x00ABCDEF;
  s.position = 4;
  s.address = 0x0C;
  s.state = sf::MotorState::Moving;
  s.flap = sf::kUnknownFlap;
  s.targetFlap = 27;
  s.zeroOffset = 321;
  s.stepsPerRev = 2038;
  s.rpm = 15;
  s.driveMode = 1;
  s.flags = sf::kFlagHomed | sf::kFlagHallActive;
  s.uptime = 123456;
  s.badFrames = 2;
  s.stalls = 1;
  return s;
}

static void test_status_round_trip() {
  uint8_t buf[sf::kMaxFrameSize];
  TEST_ASSERT_EQUAL_size_t(sf::kStatusSize, sf::encodeStatus(sampleStatus(), buf, sizeof(buf)));
  ModuleStatus s;
  TEST_ASSERT_TRUE(sf::decodeStatus(buf, sf::kStatusSize, s));
  TEST_ASSERT_TRUE(s == sampleStatus());
  TEST_ASSERT_EQUAL_size_t(0, sf::encodeStatus(sampleStatus(), buf, sf::kStatusSize - 1));
}

static void test_status_rejects_damage_and_mixed_replies() {
  uint8_t a[sf::kStatusSize];
  uint8_t b[sf::kStatusSize];
  sf::encodeStatus(sampleStatus(), a, sizeof(a));
  ModuleStatus other = sampleStatus();
  other.chipId = 0x00123456;
  other.address = 0x0C;
  sf::encodeStatus(other, b, sizeof(b));

  ModuleStatus s;
  for (size_t i = 0; i < sf::kStatusSize; i++) {
    uint8_t bad[sf::kStatusSize];
    for (size_t j = 0; j < sf::kStatusSize; j++) bad[j] = a[j];
    bad[i] ^= 0x04;
    TEST_ASSERT_FALSE(sf::decodeStatus(bad, sizeof(bad), s));
  }

  // Two modules answering at once: on the bus, a 0 from either wins
  uint8_t mixed[sf::kStatusSize];
  for (size_t j = 0; j < sf::kStatusSize; j++) mixed[j] = a[j] & b[j];
  TEST_ASSERT_FALSE(sf::decodeStatus(mixed, sizeof(mixed), s));

  TEST_ASSERT_FALSE(sf::decodeStatus(a, sf::kStatusSize - 1, s));
  uint8_t ff[sf::kStatusSize];
  for (uint8_t& x : ff) x = 0xFF;
  TEST_ASSERT_FALSE(sf::decodeStatus(ff, sizeof(ff), s));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_command_round_trip);
  RUN_TEST(test_encode_refuses_wrong_payloads);
  RUN_TEST(test_decode_rejects_damage);
  RUN_TEST(test_decode_rejects_unknown_commands_and_wrong_lengths);
  RUN_TEST(test_show_flaps);
  RUN_TEST(test_show_flaps_fits_27_modules_per_message);
  RUN_TEST(test_show_flaps_frames_for_a_line);
  RUN_TEST(test_unplace_and_addresses);
  RUN_TEST(test_status_round_trip);
  RUN_TEST(test_status_rejects_damage_and_mixed_replies);
  return UNITY_END();
}
