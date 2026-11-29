#pragma once

// The display's settings, kept by the master in a JSON file, and the
// requests of the REST API.

#include <stdint.h>

#include <string>
#include <utility>
#include <vector>

#include "DisplayEngine.h"
#include "FlapSet.h"
#include "Layout.h"
#include "ModuleConfig.h"

namespace sf {

constexpr const char* kDefaultTimezone = "CET-1CEST,M3.5.0,M10.5.0/3";  // Switzerland, Germany, ...
constexpr const char* kDefaultNtpServer = "ch.pool.ntp.org";
constexpr uint8_t kDefaultWidth = 10;
constexpr uint8_t kMaxWidth = 112;
constexpr uint16_t kDefaultPageSeconds = 6;
constexpr size_t kMaxNameLength = 32;
constexpr size_t kMaxTimezoneLength = 63;
constexpr size_t kMaxNtpServerLength = 63;
constexpr size_t kMaxContentText = 512;  // bytes of UTF-8
constexpr uint32_t kMaxTemporarySeconds = 86400;

struct DisplaySettings {
  std::string name;  // e.g. "kitchen"; empty: the hostname uses the chip ID
  std::string timezone = kDefaultTimezone;  // POSIX TZ string
  std::string ntpServer = kDefaultNtpServer;
  uint8_t width = kDefaultWidth;  // number of modules in the row
  FlapSetVariant flapSet = FlapSetVariant::Umlauts;
  uint16_t pageSeconds = kDefaultPageSeconds;  // how long each page of a long text stays
  Content content;  // what the display showed last, shown again after a reboot
};

bool operator==(const DisplaySettings& a, const DisplaySettings& b);

const char* alignName(Align align);
bool parseAlign(const std::string& s, Align& align);
const char* flapSetName(FlapSetVariant variant);  // "umlauts" or "symbols"
const char* contentKindName(ContentKind kind);    // "text" or "clock"

// JSON for the settings file and GET /api/settings.
std::string settingsToJson(const DisplaySettings& settings);

// Applies the fields found in a JSON object to settings; other fields stay.
// Unknown fields are ignored. Returns "" on success, else the problem; on a
// problem nothing is changed.
std::string applySettingsJson(const std::string& json, DisplaySettings& settings);

// The network name: "splitflap-<name>" made of a-z, 0-9 and '-', or
// "splitflap-<chip ID in hex>" if the name has no usable characters.
std::string hostnameFor(const std::string& name, uint32_t chipId);

// What POST /api/display asks for.
struct DisplayRequest {
  Content content;
  uint32_t seconds = 0;  // 0: permanent
};

using QueryParams = std::vector<std::pair<std::string, std::string>>;

// Reads a request from a JSON body ({"text": "...", "align": "center",
// "seconds": 0}), from a plain-text body (the text itself), or from query
// parameters (text, align, seconds), which win over the body. `kind` says
// whether this is a text or a clock request (the clock's "text" is "format").
// Returns "" on success, else the problem.
std::string parseDisplayRequest(ContentKind kind, const std::string& contentType, const std::string& body,
                                const QueryParams& query, DisplayRequest& request);

// What PATCH /api/modules/{id} asks for; only the fields given are set.
struct ModulePatch {
  bool hasZeroOffset = false;
  uint16_t zeroOffset = 0;
  bool hasRpm = false;
  uint8_t rpm = 0;
  bool hasDrive = false;
  DriveMode drive = DriveMode::Wave;
};

// Reads {"zeroOffset": 0-4095, "rpm": 1-30, "drive": "wave" or "full"}.
// Returns "" on success, else the problem.
std::string parseModulePatch(const std::string& json, ModulePatch& patch);

}  // namespace sf
