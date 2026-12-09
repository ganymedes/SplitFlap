#include <unity.h>

#include "FirmwareUpdate.h"

using sf::FirmwareUpdate;
using sf::ModuleStatus;
using sf::ModuleTable;
using sf::UpdateResult;

static const sf::ReplyKind S = sf::ReplyKind::Status;
static const sf::ReplyKind I = sf::ReplyKind::Info;
static const uint32_t kNew = 0xAA00AA00;
static const uint32_t kOld = 0x11001100;

void setUp() {}
void tearDown() {}

static ModuleStatus status(uint32_t chip, uint8_t flags = 0, uint8_t badFrames = 0) {
  ModuleStatus s;
  s.chipId = chip;
  s.flags = flags;
  s.badFrames = badFrames;
  return s;
}

static ModuleStatus info(uint32_t chip, uint32_t build) {
  ModuleStatus s;
  s.chipId = chip;
  s.buildId = build;
  return s;
}

// A module that answered with both replies.
static void add(ModuleTable& t, uint8_t address, uint32_t chip, uint32_t build, uint32_t ms = 0) {
  t.answered(address, S, status(chip), ms);
  t.answered(address, I, info(chip, build), ms);
}

static void gone(ModuleTable& t, uint8_t address) {
  for (uint8_t i = 0; i < sf::kMissingAfterFailures; i++) t.noAnswer(address);
}

static void test_starts_with_the_modules_on_another_build() {
  ModuleTable t;
  add(t, 0x09, 0xA1, kOld);
  add(t, 0x0A, 0xB2, kNew);  // already this build
  add(t, 0x0B, 0xC3, kOld);
  add(t, 0x0C, 0xD4, kOld);
  gone(t, 0x0C);  // doesn't answer
  t.answered(0x0D, S, status(0xE5), 0);  // no info yet: build unknown

  FirmwareUpdate u;
  TEST_ASSERT_EQUAL_size_t(2, u.start(t, kNew));
  TEST_ASSERT_TRUE(u.running());
  TEST_ASSERT_EQUAL_UINT32(0xA1, u.entries()[0].chipId);
  TEST_ASSERT_EQUAL_UINT32(0xC3, u.entries()[1].chipId);
  TEST_ASSERT_EQUAL(UpdateResult::Waiting, u.entries()[1].result);
}

static void test_nothing_to_do() {
  ModuleTable t;
  add(t, 0x09, 0xA1, kNew);
  FirmwareUpdate u;
  TEST_ASSERT_EQUAL_size_t(0, u.start(t, kNew));
  TEST_ASSERT_FALSE(u.running());
  TEST_ASSERT_EQUAL_UINT32(0, u.update(t, 100));
}

static void test_one_module_after_the_other() {
  ModuleTable t;
  add(t, 0x09, 0xA1, kOld);
  add(t, 0x0A, 0xB2, kOld);
  FirmwareUpdate u;
  u.start(t, kNew);

  TEST_ASSERT_EQUAL_UINT32(0xA1, u.update(t, 1000));  // offer to A1
  TEST_ASSERT_EQUAL(UpdateResult::Running, u.entries()[0].result);
  TEST_ASSERT_EQUAL_UINT32(0, u.update(t, 1100));      // nothing new: wait
  t.answered(0x09, S, status(0xA1, sf::kFlagUpdating), 1200);
  TEST_ASSERT_EQUAL_UINT32(0, u.update(t, 1200));
  gone(t, 0x09);  // downloading
  TEST_ASSERT_EQUAL_UINT32(0, u.update(t, 9000));  // well past kUpdateStartMs: it's busy, no second offer
  // Back after its restart: the info reply comes first
  t.answered(0x09, I, info(0xA1, kNew), 30000);
  TEST_ASSERT_EQUAL_UINT32(0xB2, u.update(t, 30000));  // A1 done, offer to B2
  TEST_ASSERT_EQUAL(UpdateResult::Updated, u.entries()[0].result);
  TEST_ASSERT_EQUAL(UpdateResult::Running, u.entries()[1].result);

  t.answered(0x0A, S, status(0xB2, sf::kFlagUpdating), 30200);
  t.answered(0x0A, I, info(0xB2, kNew), 50000);
  TEST_ASSERT_EQUAL_UINT32(0, u.update(t, 50000));
  TEST_ASSERT_FALSE(u.running());
  TEST_ASSERT_EQUAL_size_t(2, u.count(UpdateResult::Updated));
}

static void test_old_firmware_rejects_the_offer() {
  ModuleTable t;
  add(t, 0x09, 0xA1, kOld);
  FirmwareUpdate u;
  u.start(t, kNew);
  TEST_ASSERT_EQUAL_UINT32(0xA1, u.update(t, 0));
  // It answers on, without the flag (and with a rejected message)
  t.answered(0x09, S, status(0xA1, 0, 1), 1000);
  TEST_ASSERT_EQUAL_UINT32(0, u.update(t, 4000));
  TEST_ASSERT_EQUAL_UINT32(0xA1, u.update(t, sf::kUpdateStartMs));  // once more
  t.answered(0x09, S, status(0xA1, 0, 2), 6000);
  TEST_ASSERT_EQUAL_UINT32(0, u.update(t, sf::kUpdateStartMs + 4000));
  TEST_ASSERT_EQUAL_UINT32(0, u.update(t, 2 * sf::kUpdateStartMs));
  TEST_ASSERT_EQUAL(UpdateResult::OldFirmware, u.entries()[0].result);
  TEST_ASSERT_FALSE(u.running());
}

static void test_the_second_offer_arrives() {
  ModuleTable t;
  add(t, 0x09, 0xA1, kOld);
  FirmwareUpdate u;
  u.start(t, kNew);
  u.update(t, 0);
  TEST_ASSERT_EQUAL_UINT32(0xA1, u.update(t, sf::kUpdateStartMs));  // the first one got lost
  t.answered(0x09, S, status(0xA1, sf::kFlagUpdating), sf::kUpdateStartMs + 300);
  TEST_ASSERT_EQUAL_UINT32(0, u.update(t, 3 * sf::kUpdateStartMs));
  TEST_ASSERT_EQUAL(UpdateResult::Running, u.entries()[0].result);
}

static void test_failures_reported_by_the_module() {
  ModuleTable t;
  add(t, 0x09, 0xA1, kOld);
  add(t, 0x0A, 0xB2, kOld);
  // Flags left from an earlier attempt don't count before this one started
  t.answered(0x09, S, status(0xA1, sf::kFlagUpdateNoWifi), 0);
  FirmwareUpdate u;
  u.start(t, kNew);
  TEST_ASSERT_EQUAL_UINT32(0xA1, u.update(t, 100));
  t.answered(0x09, S, status(0xA1, sf::kFlagUpdateNoWifi), 200);  // read before it took the offer
  TEST_ASSERT_EQUAL_UINT32(0, u.update(t, 200));
  t.answered(0x09, S, status(0xA1, sf::kFlagUpdating), 400);
  TEST_ASSERT_EQUAL_UINT32(0, u.update(t, 400));
  // Couldn't join the WiFi: offered once more
  t.answered(0x09, S, status(0xA1, sf::kFlagUpdateNoWifi), 20000);
  TEST_ASSERT_EQUAL_UINT32(0xA1, u.update(t, 20000));
  TEST_ASSERT_EQUAL(UpdateResult::Running, u.entries()[0].result);
  TEST_ASSERT_EQUAL_UINT32(0, u.update(t, 20100));  // the old answer doesn't count for the new offer
  t.answered(0x09, S, status(0xA1, sf::kFlagUpdating), 20400);
  TEST_ASSERT_EQUAL_UINT32(0, u.update(t, 20400));
  t.answered(0x09, S, status(0xA1, sf::kFlagUpdateNoWifi), 40000);
  TEST_ASSERT_EQUAL_UINT32(0xB2, u.update(t, 40000));
  TEST_ASSERT_EQUAL(UpdateResult::NoWifi, u.entries()[0].result);

  gone(t, 0x0A);  // downloading
  TEST_ASSERT_EQUAL_UINT32(0, u.update(t, 50000));
  t.answered(0x0A, S, status(0xB2, sf::kFlagUpdateFailed), 60000);
  TEST_ASSERT_EQUAL_UINT32(0, u.update(t, 60000));
  TEST_ASSERT_EQUAL(UpdateResult::Failed, u.entries()[1].result);
}

static void test_no_answer_and_timeout() {
  ModuleTable t;
  add(t, 0x09, 0xA1, kOld);
  add(t, 0x0A, 0xB2, kOld);
  FirmwareUpdate u;
  u.start(t, kNew);
  TEST_ASSERT_EQUAL_UINT32(0xA1, u.update(t, 0));
  t.answered(0x09, S, status(0xA1, sf::kFlagUpdating), 300);
  gone(t, 0x09);
  gone(t, 0x0A);  // B2 is gone before its turn
  TEST_ASSERT_EQUAL_UINT32(0, u.update(t, sf::kUpdateTimeoutMs - 1));
  TEST_ASSERT_EQUAL_UINT32(0, u.update(t, sf::kUpdateTimeoutMs));
  TEST_ASSERT_EQUAL(UpdateResult::Failed, u.entries()[0].result);  // never came back
  TEST_ASSERT_EQUAL(UpdateResult::NoAnswer, u.entries()[1].result);
  TEST_ASSERT_FALSE(u.running());
}

static void test_stop() {
  ModuleTable t;
  add(t, 0x09, 0xA1, kOld);
  add(t, 0x0A, 0xB2, kOld);
  FirmwareUpdate u;
  u.start(t, kNew);
  u.update(t, 0);
  u.stop();
  TEST_ASSERT_FALSE(u.running());
  TEST_ASSERT_EQUAL_size_t(2, u.count(UpdateResult::Stopped));
  TEST_ASSERT_EQUAL_UINT32(0, u.update(t, 100));
  TEST_ASSERT_EQUAL_STRING("stopped", sf::updateResultName(UpdateResult::Stopped));
  TEST_ASSERT_EQUAL_STRING("old firmware", sf::updateResultName(UpdateResult::OldFirmware));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_starts_with_the_modules_on_another_build);
  RUN_TEST(test_nothing_to_do);
  RUN_TEST(test_one_module_after_the_other);
  RUN_TEST(test_old_firmware_rejects_the_offer);
  RUN_TEST(test_the_second_offer_arrives);
  RUN_TEST(test_failures_reported_by_the_module);
  RUN_TEST(test_no_answer_and_timeout);
  RUN_TEST(test_stop);
  return UNITY_END();
}
