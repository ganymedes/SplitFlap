#include <unity.h>

#include <string.h>

#include <vector>

#include "Crc.h"
#include "ModuleConfig.h"

using sf::ConfigStatus;
using sf::ModuleConfig;
using sf::Role;

void setUp() {}
void tearDown() {}

// A stored config with any version and payload, and a correct CRC.
static std::vector<uint8_t> rawConfig(uint8_t version, const std::vector<uint8_t>& payload) {
  std::vector<uint8_t> b = {'S', 'F', 'C', 'G', version, static_cast<uint8_t>(payload.size())};
  b.insert(b.end(), payload.begin(), payload.end());
  uint32_t crc = sf::crc32(b.data(), b.size());
  for (int i = 0; i < 4; i++) b.push_back(static_cast<uint8_t>(crc >> (8 * i)));
  b.resize(sf::kConfigStorageSize, 0xFF);
  return b;
}

static ModuleConfig sample() {
  ModuleConfig c;
  c.role = Role::Master;
  c.position = 3;
  c.address = 0x13;
  c.zeroOffset = 1234;
  c.rpm = 20;
  c.driveMode = sf::DriveMode::Wave;  // the default is Full
  return c;
}

static void test_crc32() {
  TEST_ASSERT_EQUAL_HEX32(0xCBF43926, sf::crc32("123456789", 9));
  TEST_ASSERT_EQUAL_HEX32(0, sf::crc32("", 0));
  TEST_ASSERT_EQUAL_HEX32(0xCBF43926, sf::crc32("6789", 4, sf::crc32("12345", 5)));
  TEST_ASSERT_EQUAL_HEX16(0x29B1, sf::crc16("123456789", 9));
  TEST_ASSERT_EQUAL_HEX16(0xFFFF, sf::crc16("", 0));
  TEST_ASSERT_EQUAL_HEX16(0x29B1, sf::crc16("6789", 4, sf::crc16("12345", 5)));
}

static void test_defaults() {
  ModuleConfig c;
  TEST_ASSERT_EQUAL(Role::Module, c.role);
  TEST_ASSERT_EQUAL_UINT8(sf::kNoPosition, c.position);
  TEST_ASSERT_EQUAL_UINT8(sf::kNoAddress, c.address);
  TEST_ASSERT_EQUAL_UINT16(0, c.zeroOffset);
  TEST_ASSERT_EQUAL_UINT8(15, c.rpm);
  TEST_ASSERT_EQUAL(sf::DriveMode::Full, c.driveMode);
}

static void test_round_trip() {
  uint8_t buf[sf::kConfigStorageSize];
  memset(buf, 0xFF, sizeof(buf));
  TEST_ASSERT_EQUAL_size_t(17, sf::encodeConfig(sample(), buf, sizeof(buf)));
  ModuleConfig c;
  TEST_ASSERT_EQUAL(ConfigStatus::Ok, sf::decodeConfig(buf, sizeof(buf), c));
  TEST_ASSERT_TRUE(c == sample());
}

static void test_encode_needs_room() {
  uint8_t buf[16];
  TEST_ASSERT_EQUAL_size_t(0, sf::encodeConfig(sample(), buf, sizeof(buf)));
}

static void test_blank_flash() {
  uint8_t buf[sf::kConfigStorageSize];
  memset(buf, 0xFF, sizeof(buf));
  ModuleConfig c = sample();
  TEST_ASSERT_EQUAL(ConfigStatus::Blank, sf::decodeConfig(buf, sizeof(buf), c));
  TEST_ASSERT_TRUE(c == ModuleConfig());
}

static void test_foreign_data() {
  uint8_t buf[sf::kConfigStorageSize] = {0};
  ModuleConfig c = sample();
  TEST_ASSERT_EQUAL(ConfigStatus::BadMagic, sf::decodeConfig(buf, sizeof(buf), c));
  TEST_ASSERT_TRUE(c == ModuleConfig());

  // The old firmware starts its config with the number 0xFA7FEE75 + its size
  uint32_t oldMagic = 0xFA7FEE75u + 76;
  memcpy(buf, &oldMagic, sizeof(oldMagic));
  TEST_ASSERT_EQUAL(ConfigStatus::BadMagic, sf::decodeConfig(buf, sizeof(buf), c));
}

static void test_damage_is_detected() {
  uint8_t buf[sf::kConfigStorageSize];
  ModuleConfig c;
  for (size_t i = 4; i < 17; i++) {  // every byte after the magic, the CRC included
    sf::encodeConfig(sample(), buf, sizeof(buf));
    buf[i] ^= 0x01;
    ConfigStatus s = sf::decodeConfig(buf, sizeof(buf), c);
    TEST_ASSERT_TRUE(s == ConfigStatus::BadCrc || (i == 4 && s == ConfigStatus::BadVersion));
    TEST_ASSERT_TRUE(c == ModuleConfig());
  }
}

static void test_other_format_version() {
  std::vector<uint8_t> b = rawConfig(2, {1, 3, 0x13, 0xD2, 0x04, 20, 1});
  ModuleConfig c;
  TEST_ASSERT_EQUAL(ConfigStatus::BadVersion, sf::decodeConfig(b.data(), b.size(), c));
  TEST_ASSERT_TRUE(c == ModuleConfig());
}

static void test_longer_payload_from_a_newer_firmware() {
  std::vector<uint8_t> b = rawConfig(1, {1, 3, 0x13, 0xD2, 0x04, 20, 0, 0xAA, 0xBB});
  ModuleConfig c;
  TEST_ASSERT_EQUAL(ConfigStatus::Ok, sf::decodeConfig(b.data(), b.size(), c));
  TEST_ASSERT_TRUE(c == sample());
}

static void test_shorter_payload_from_an_older_firmware() {
  // The first firmware of the rewrite stored 6 bytes, without the drive mode
  std::vector<uint8_t> b6 = rawConfig(1, {1, 3, 0x13, 0xD2, 0x04, 20});
  ModuleConfig c6;
  TEST_ASSERT_EQUAL(ConfigStatus::Ok, sf::decodeConfig(b6.data(), b6.size(), c6));
  TEST_ASSERT_EQUAL_UINT8(20, c6.rpm);
  TEST_ASSERT_EQUAL(sf::DriveMode::Full, c6.driveMode);

  std::vector<uint8_t> b = rawConfig(1, {1, 3, 0x13});
  ModuleConfig c;
  TEST_ASSERT_EQUAL(ConfigStatus::Ok, sf::decodeConfig(b.data(), b.size(), c));
  TEST_ASSERT_EQUAL(Role::Master, c.role);
  TEST_ASSERT_EQUAL_UINT8(3, c.position);
  TEST_ASSERT_EQUAL_UINT8(0x13, c.address);
  TEST_ASSERT_EQUAL_UINT16(0, c.zeroOffset);  // defaults for the rest
  TEST_ASSERT_EQUAL_UINT8(15, c.rpm);
  TEST_ASSERT_EQUAL(sf::DriveMode::Full, c.driveMode);
}

static void test_payload_length_past_the_buffer() {
  std::vector<uint8_t> b = rawConfig(1, {1, 3, 0x13, 0xD2, 0x04, 20, 1});
  b[5] = 200;
  ModuleConfig c;
  TEST_ASSERT_EQUAL(ConfigStatus::BadCrc, sf::decodeConfig(b.data(), b.size(), c));
  TEST_ASSERT_EQUAL(ConfigStatus::BadMagic, sf::decodeConfig(b.data(), 3, c));  // tiny buffer
}

static void test_out_of_range_values_become_defaults() {
  std::vector<uint8_t> b = rawConfig(1, {7, 200, 0x05, 0xFF, 0xFF, 0, 9});
  ModuleConfig c;
  TEST_ASSERT_EQUAL(ConfigStatus::Ok, sf::decodeConfig(b.data(), b.size(), c));
  TEST_ASSERT_TRUE(c == ModuleConfig());
}

static void test_sanitize() {
  ModuleConfig c = sample();
  TEST_ASSERT_FALSE(sf::sanitizeConfig(c));
  TEST_ASSERT_TRUE(c == sample());

  c.rpm = 31;
  TEST_ASSERT_TRUE(sf::sanitizeConfig(c));
  TEST_ASSERT_EQUAL_UINT8(15, c.rpm);

  c.address = 0x78;
  TEST_ASSERT_TRUE(sf::sanitizeConfig(c));
  TEST_ASSERT_EQUAL_UINT8(sf::kNoAddress, c.address);

  c.driveMode = static_cast<sf::DriveMode>(2);
  TEST_ASSERT_TRUE(sf::sanitizeConfig(c));
  TEST_ASSERT_EQUAL(sf::DriveMode::Full, c.driveMode);

  c.address = sf::kI2cAddressMax;
  c.position = sf::kMaxPosition;
  c.zeroOffset = sf::kMaxZeroOffset;
  TEST_ASSERT_FALSE(sf::sanitizeConfig(c));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_crc32);
  RUN_TEST(test_defaults);
  RUN_TEST(test_round_trip);
  RUN_TEST(test_encode_needs_room);
  RUN_TEST(test_blank_flash);
  RUN_TEST(test_foreign_data);
  RUN_TEST(test_damage_is_detected);
  RUN_TEST(test_other_format_version);
  RUN_TEST(test_longer_payload_from_a_newer_firmware);
  RUN_TEST(test_shorter_payload_from_an_older_firmware);
  RUN_TEST(test_payload_length_past_the_buffer);
  RUN_TEST(test_out_of_range_values_become_defaults);
  RUN_TEST(test_sanitize);
  return UNITY_END();
}
