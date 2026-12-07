#include <unity.h>

#include <string>

#include "Settings.h"

using sf::Align;
using sf::ContentKind;
using sf::DisplayRequest;
using sf::DisplaySettings;
using sf::QueryParams;

void setUp() {}
void tearDown() {}

static void test_defaults() {
  DisplaySettings s;
  TEST_ASSERT_EQUAL_STRING("", s.name.c_str());
  TEST_ASSERT_EQUAL_STRING("CET-1CEST,M3.5.0,M10.5.0/3", s.timezone.c_str());
  TEST_ASSERT_EQUAL_STRING("ch.pool.ntp.org", s.ntpServer.c_str());
  TEST_ASSERT_EQUAL_UINT8(10, s.width);
  TEST_ASSERT_EQUAL(sf::FlapSetVariant::Umlauts, s.flapSet);
  TEST_ASSERT_EQUAL_UINT16(6, s.pageSeconds);
}

static void test_json_round_trip() {
  DisplaySettings s;
  s.name = "Küche";
  s.timezone = "UTC0";
  s.width = 12;
  s.flapSet = sf::FlapSetVariant::Symbols;
  s.pageSeconds = 9;
  s.content.kind = ContentKind::Clock;
  s.content.text = "%H:%M \"x\"";
  s.content.align = Align::Right;
  DisplaySettings t;
  TEST_ASSERT_EQUAL_STRING("", sf::applySettingsJson(sf::settingsToJson(s), t).c_str());
  TEST_ASSERT_TRUE(s == t);
}

static void test_patch_changes_only_given_fields() {
  DisplaySettings s;
  TEST_ASSERT_EQUAL_STRING("", sf::applySettingsJson("{\"width\": 8, \"unknown\": 1}", s).c_str());
  TEST_ASSERT_EQUAL_UINT8(8, s.width);
  TEST_ASSERT_EQUAL_STRING("ch.pool.ntp.org", s.ntpServer.c_str());
}

static void test_bad_values_change_nothing() {
  DisplaySettings s;
  const DisplaySettings before = s;
  TEST_ASSERT_EQUAL_STRING("width must be 1-112", sf::applySettingsJson("{\"name\":\"x\",\"width\":0}", s).c_str());
  TEST_ASSERT_TRUE(s == before);  // name not applied either
  TEST_ASSERT_EQUAL_STRING("width must be a whole number", sf::applySettingsJson("{\"width\":\"8\"}", s).c_str());
  TEST_ASSERT_EQUAL_STRING("pageSeconds must be 1-3600", sf::applySettingsJson("{\"pageSeconds\":0}", s).c_str());
  TEST_ASSERT_EQUAL_STRING("flapSet must be umlauts or symbols", sf::applySettingsJson("{\"flapSet\":\"x\"}", s).c_str());
  TEST_ASSERT_EQUAL_STRING("ntpServer must not be empty", sf::applySettingsJson("{\"ntpServer\":\"\"}", s).c_str());
  TEST_ASSERT_EQUAL_STRING("name must be a string", sf::applySettingsJson("{\"name\":5}", s).c_str());
  TEST_ASSERT_EQUAL_STRING("expected a JSON object", sf::applySettingsJson("[1]", s).c_str());
  TEST_ASSERT_EQUAL(0, sf::applySettingsJson("{width", s).find("invalid JSON"));
  std::string longName = "{\"name\":\"" + std::string(33, 'a') + "\"}";
  TEST_ASSERT_EQUAL(0, sf::applySettingsJson(longName, s).find("name is too long"));
  TEST_ASSERT_TRUE(s == before);
}

static void test_hostname() {
  TEST_ASSERT_EQUAL_STRING("splitflap-4d2c53", sf::hostnameFor("", 0x4D2C53).c_str());
  TEST_ASSERT_EQUAL_STRING("splitflap-kitchen", sf::hostnameFor("Kitchen", 1).c_str());
  TEST_ASSERT_EQUAL_STRING("splitflap-kueche-2", sf::hostnameFor("  Küche  2 ", 1).c_str());
  TEST_ASSERT_EQUAL_STRING("splitflap-cafe", sf::hostnameFor("Café!", 1).c_str());
  TEST_ASSERT_EQUAL_STRING("splitflap-00002a", sf::hostnameFor("!!!", 42).c_str());
  std::string h = sf::hostnameFor(std::string(80, 'a'), 1);
  TEST_ASSERT_EQUAL_size_t(63, h.size());
}

static DisplayRequest request(ContentKind kind, const char* type, const char* body, QueryParams q = {},
                              std::string* error = nullptr) {
  DisplayRequest r;
  std::string err = sf::parseDisplayRequest(kind, type, body, q, r);
  if (error) {
    *error = err;
  } else {
    TEST_ASSERT_EQUAL_STRING("", err.c_str());
  }
  return r;
}

static void test_display_request_json() {
  DisplayRequest r = request(ContentKind::Text, "application/json; charset=utf-8",
                             "{\"text\":\"Hello\",\"align\":\"left\",\"seconds\":30}");
  TEST_ASSERT_EQUAL_STRING("Hello", r.content.text.c_str());
  TEST_ASSERT_EQUAL(Align::Left, r.content.align);
  TEST_ASSERT_EQUAL_UINT32(30, r.seconds);
  TEST_ASSERT_EQUAL(ContentKind::Text, r.content.kind);
}

static void test_display_request_defaults_to_center_and_permanent() {
  DisplayRequest r = request(ContentKind::Text, "application/json", "{\"text\":\"Hi\"}");
  TEST_ASSERT_EQUAL(Align::Center, r.content.align);
  TEST_ASSERT_EQUAL_UINT32(0, r.seconds);
}

static void test_display_request_plain_text_and_query() {
  DisplayRequest r = request(ContentKind::Text, "text/plain", "Hello world", {{"align", "right"}});
  TEST_ASSERT_EQUAL_STRING("Hello world", r.content.text.c_str());
  TEST_ASSERT_EQUAL(Align::Right, r.content.align);

  r = request(ContentKind::Text, "", "", {{"text", "Hi"}, {"seconds", "10"}});
  TEST_ASSERT_EQUAL_STRING("Hi", r.content.text.c_str());
  TEST_ASSERT_EQUAL_UINT32(10, r.seconds);

  // Query parameters win over the body
  r = request(ContentKind::Text, "application/json", "{\"text\":\"A\",\"align\":\"left\"}", {{"align", "center"}});
  TEST_ASSERT_EQUAL(Align::Center, r.content.align);
}

static void test_display_request_errors() {
  std::string err;
  request(ContentKind::Text, "application/json", "{}", {}, &err);
  TEST_ASSERT_EQUAL_STRING("missing text", err.c_str());
  request(ContentKind::Text, "", "", {}, &err);
  TEST_ASSERT_EQUAL_STRING("missing text", err.c_str());
  request(ContentKind::Text, "application/json", "{\"text\":\"A\",\"align\":\"middle\"}", {}, &err);
  TEST_ASSERT_EQUAL_STRING("align must be none, left, center or right", err.c_str());
  request(ContentKind::Text, "application/json", "{\"text\":\"A\",\"seconds\":-1}", {}, &err);
  TEST_ASSERT_EQUAL_STRING("seconds must be 0-86400", err.c_str());
  request(ContentKind::Text, "", "", {{"text", "A"}, {"seconds", "x"}}, &err);
  TEST_ASSERT_EQUAL_STRING("seconds must be 0-86400", err.c_str());
  request(ContentKind::Text, "image/png", "xx", {}, &err);
  TEST_ASSERT_EQUAL_STRING("send JSON, plain text or query parameters", err.c_str());
  request(ContentKind::Text, "text/plain", std::string(513, 'a').c_str(), {}, &err);
  TEST_ASSERT_EQUAL_STRING("text too long", err.c_str());
}

static void test_clock_request() {
  DisplayRequest r = request(ContentKind::Clock, "", "");
  TEST_ASSERT_EQUAL(ContentKind::Clock, r.content.kind);
  TEST_ASSERT_EQUAL_STRING("%H:%M", r.content.text.c_str());  // default format

  r = request(ContentKind::Clock, "application/json", "{\"format\":\"%d.%m.\",\"kind\":\"text\"}");
  TEST_ASSERT_EQUAL_STRING("%d.%m.", r.content.text.c_str());
  TEST_ASSERT_EQUAL(ContentKind::Clock, r.content.kind);  // the endpoint decides

  r = request(ContentKind::Clock, "", "", {{"format", "%H:%M:%S"}});
  TEST_ASSERT_EQUAL_STRING("%H:%M:%S", r.content.text.c_str());
}

static void test_module_patch() {
  sf::ModulePatch p;
  TEST_ASSERT_EQUAL_STRING("", sf::parseModulePatch("{\"zeroOffset\": 120}", p).c_str());
  TEST_ASSERT_TRUE(p.hasZeroOffset);
  TEST_ASSERT_EQUAL_UINT16(120, p.zeroOffset);
  TEST_ASSERT_FALSE(p.hasRpm);
  TEST_ASSERT_FALSE(p.hasDrive);

  TEST_ASSERT_EQUAL_STRING("", sf::parseModulePatch("{\"rpm\": 20, \"drive\": \"full\", \"zeroOffset\": 0}", p).c_str());
  TEST_ASSERT_TRUE(p.hasZeroOffset);
  TEST_ASSERT_EQUAL_UINT16(0, p.zeroOffset);
  TEST_ASSERT_TRUE(p.hasRpm);
  TEST_ASSERT_EQUAL_UINT8(20, p.rpm);
  TEST_ASSERT_TRUE(p.hasDrive);
  TEST_ASSERT_TRUE(p.drive == sf::DriveMode::Full);
}

static void test_module_patch_errors() {
  sf::ModulePatch p;
  p.zeroOffset = 7;
  TEST_ASSERT_EQUAL_STRING("zeroOffset must be 0-4095", sf::parseModulePatch("{\"zeroOffset\": 5000}", p).c_str());
  TEST_ASSERT_EQUAL_STRING("rpm must be 1-30", sf::parseModulePatch("{\"rpm\": 0}", p).c_str());
  TEST_ASSERT_EQUAL_STRING("drive must be wave or full", sf::parseModulePatch("{\"drive\": \"fast\"}", p).c_str());
  TEST_ASSERT_EQUAL_STRING("drive must be wave or full", sf::parseModulePatch("{\"drive\": 1}", p).c_str());
  TEST_ASSERT_EQUAL_STRING("give zeroOffset, rpm or drive", sf::parseModulePatch("{}", p).c_str());
  TEST_ASSERT_EQUAL_STRING("expected a JSON object", sf::parseModulePatch("[1]", p).c_str());
  TEST_ASSERT_EQUAL_UINT16(7, p.zeroOffset);  // unchanged
}

static void test_module_test_request() {
  const sf::FlapSetVariant U = sf::FlapSetVariant::Umlauts;
  sf::ModuleTestRequest r;
  TEST_ASSERT_EQUAL_STRING("", sf::parseModuleTest("{\"flap\": 12}", U, r).c_str());
  TEST_ASSERT_EQUAL_UINT8(12, r.flap);
  TEST_ASSERT_EQUAL_UINT32(0, r.blankSeconds);
  TEST_ASSERT_EQUAL_UINT32(600, r.seconds);

  TEST_ASSERT_EQUAL_STRING("", sf::parseModuleTest("{\"text\": \"a\", \"blankSeconds\": 6, \"seconds\": 30}", U, r).c_str());
  TEST_ASSERT_EQUAL_UINT8(1, r.flap);
  TEST_ASSERT_EQUAL_UINT32(6, r.blankSeconds);
  TEST_ASSERT_EQUAL_UINT32(30, r.seconds);

  TEST_ASSERT_EQUAL_STRING("", sf::parseModuleTest("{\"text\": \"\xC3\x84\"}", U, r).c_str());  // Ä
  TEST_ASSERT_EQUAL_UINT8(27, r.flap);
  TEST_ASSERT_EQUAL_STRING("", sf::parseModuleTest("{\"text\": \" \"}", U, r).c_str());
  TEST_ASSERT_EQUAL_UINT8(0, r.flap);

  r.flap = 9;
  TEST_ASSERT_EQUAL_STRING("no flap for \"\xC3\x84\"",
                           sf::parseModuleTest("{\"text\": \"\xC3\x84\"}", sf::FlapSetVariant::Symbols, r).c_str());
  TEST_ASSERT_EQUAL_STRING("no flap for \"*\"", sf::parseModuleTest("{\"text\": \"*\"}", U, r).c_str());
  TEST_ASSERT_EQUAL_STRING("no flap for \"AB\"", sf::parseModuleTest("{\"text\": \"AB\"}", U, r).c_str());
  TEST_ASSERT_EQUAL_STRING("flap must be 0-44", sf::parseModuleTest("{\"flap\": 45}", U, r).c_str());
  TEST_ASSERT_EQUAL_STRING("give flap (0-44) or text (one character)", sf::parseModuleTest("{}", U, r).c_str());
  TEST_ASSERT_EQUAL_STRING("seconds must be 1-600", sf::parseModuleTest("{\"flap\": 1, \"seconds\": 0}", U, r).c_str());
  TEST_ASSERT_EQUAL_STRING("blankSeconds must be 0-60",
                           sf::parseModuleTest("{\"flap\": 1, \"blankSeconds\": 61}", U, r).c_str());
  TEST_ASSERT_EQUAL_UINT8(9, r.flap);  // unchanged
}

static void test_row_test_request() {
  const sf::FlapSetVariant U = sf::FlapSetVariant::Umlauts;
  sf::RowTestRequest r;
  TEST_ASSERT_EQUAL_STRING("", sf::parseRowTest("{\"pattern\": \"flaps\"}", U, r).c_str());
  TEST_ASSERT_EQUAL(sf::RowTest::AllFlaps, r.pattern);
  TEST_ASSERT_EQUAL_UINT32(2, r.seconds);  // per flap
  TEST_ASSERT_EQUAL_STRING("seconds must be 1-60", sf::parseRowTest("{\"pattern\": \"flaps\", \"seconds\": 61}", U, r).c_str());

  TEST_ASSERT_EQUAL_STRING("", sf::parseRowTest("{\"pattern\": \"same\", \"text\": \"8\"}", U, r).c_str());
  TEST_ASSERT_EQUAL(sf::RowTest::SameFlap, r.pattern);
  TEST_ASSERT_EQUAL_UINT8(38, r.flap);
  TEST_ASSERT_EQUAL_UINT32(600, r.seconds);
  TEST_ASSERT_EQUAL_STRING("give flap (0-44) or text (one character)",
                           sf::parseRowTest("{\"pattern\": \"same\"}", U, r).c_str());

  TEST_ASSERT_EQUAL_STRING("", sf::parseRowTest("{\"pattern\": \"positions\", \"seconds\": 60}", U, r).c_str());
  TEST_ASSERT_EQUAL(sf::RowTest::Positions, r.pattern);
  TEST_ASSERT_EQUAL_UINT32(60, r.seconds);
  TEST_ASSERT_EQUAL_STRING("pattern must be flaps, same or positions", sf::parseRowTest("{}", U, r).c_str());
  TEST_ASSERT_EQUAL_STRING("expected a JSON object", sf::parseRowTest("3", U, r).c_str());
}

static void test_jog_request() {
  uint16_t steps = 0;
  TEST_ASSERT_EQUAL_STRING("", sf::parseJog("{\"steps\": 23}", steps).c_str());
  TEST_ASSERT_EQUAL_UINT16(23, steps);
  TEST_ASSERT_EQUAL_STRING("steps must be 1-2000", sf::parseJog("{\"steps\": 0}", steps).c_str());
  TEST_ASSERT_EQUAL_STRING("give steps (1-2000)", sf::parseJog("{}", steps).c_str());
  TEST_ASSERT_EQUAL_UINT16(23, steps);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_defaults);
  RUN_TEST(test_json_round_trip);
  RUN_TEST(test_patch_changes_only_given_fields);
  RUN_TEST(test_bad_values_change_nothing);
  RUN_TEST(test_hostname);
  RUN_TEST(test_display_request_json);
  RUN_TEST(test_display_request_defaults_to_center_and_permanent);
  RUN_TEST(test_display_request_plain_text_and_query);
  RUN_TEST(test_display_request_errors);
  RUN_TEST(test_clock_request);
  RUN_TEST(test_module_patch);
  RUN_TEST(test_module_patch_errors);
  RUN_TEST(test_module_test_request);
  RUN_TEST(test_row_test_request);
  RUN_TEST(test_jog_request);
  return UNITY_END();
}
