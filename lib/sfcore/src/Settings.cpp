#include "Settings.h"

#include <ArduinoJson.h>
#include <stdio.h>

#include "Console.h"

namespace sf {

namespace {

std::string lower(std::string s) {
  for (char& c : s) {
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
  }
  return s;
}

bool startsWith(const std::string& s, const char* prefix) { return s.rfind(prefix, 0) == 0; }

bool parseFlapSet(const std::string& s, FlapSetVariant& v) {
  if (s == "umlauts") {
    v = FlapSetVariant::Umlauts;
  } else if (s == "symbols") {
    v = FlapSetVariant::Symbols;
  } else {
    return false;
  }
  return true;
}

bool parseKind(const std::string& s, ContentKind& k) {
  if (s == "text") {
    k = ContentKind::Text;
  } else if (s == "clock") {
    k = ContentKind::Clock;
  } else {
    return false;
  }
  return true;
}

// Reads an optional string field. Returns "" if fine (absent or set).
std::string readString(JsonObjectConst o, const char* key, size_t maxLen, bool allowEmpty, std::string& out) {
  JsonVariantConst v = o[key];
  if (v.isNull()) return "";
  if (!v.is<const char*>()) return std::string(key) + " must be a string";
  std::string s = v.as<const char*>();
  if (s.size() > maxLen) return std::string(key) + " is too long (at most " + std::to_string(maxLen) + " bytes)";
  if (!allowEmpty && s.empty()) return std::string(key) + " must not be empty";
  out = s;
  return "";
}

// Reads an optional whole number in [min, max].
std::string readNumber(JsonObjectConst o, const char* key, long min, long max, long& out) {
  JsonVariantConst v = o[key];
  if (v.isNull()) return "";
  if (!v.is<long>()) return std::string(key) + " must be a whole number";
  long n = v.as<long>();
  if (n < min || n > max) {
    return std::string(key) + " must be " + std::to_string(min) + "-" + std::to_string(max);
  }
  out = n;
  return "";
}

// Reads a JSON object.
std::string readObject(const std::string& json, JsonDocument& doc) {
  DeserializationError error = deserializeJson(doc, json);
  if (error) return std::string("invalid JSON: ") + error.c_str();
  if (!doc.is<JsonObjectConst>()) return "expected a JSON object";
  return "";
}

// Reads "flap" (0-44) or "text" (one character that has a flap).
std::string readFlap(JsonObjectConst o, FlapSetVariant variant, uint8_t& flap) {
  long n = -1;
  std::string err = readNumber(o, "flap", 0, kFlapCount - 1, n);
  if (!err.empty()) return err;
  if (n >= 0) {
    flap = static_cast<uint8_t>(n);
    return "";
  }
  std::string text;
  if (!readString(o, "text", 8, false, text).empty()) return "text must be one character";
  if (text.empty()) return "give flap (0-44) or text (one character)";
  const std::vector<uint8_t> flaps = textToFlaps(text.c_str(), text.size(), variant);
  if (flaps.size() != 1 || flaps[0] == kLineBreak || (flaps[0] == kBlankFlap && text != " ")) {
    return "no flap for \"" + text + "\"";
  }
  flap = flaps[0];
  return "";
}

std::string readContent(JsonObjectConst o, const char* textKey, Content& content) {
  std::string err = readString(o, textKey, kMaxContentText, true, content.text);
  if (!err.empty()) return err;
  std::string s;
  err = readString(o, "align", 10, false, s);
  if (!err.empty()) return err;
  if (!s.empty() && !parseAlign(s, content.align)) return "align must be none, left, center or right";
  s.clear();
  err = readString(o, "kind", 10, false, s);
  if (!err.empty()) return err;
  if (!s.empty() && !parseKind(s, content.kind)) return "kind must be text or clock";
  return "";
}

}  // namespace

bool operator==(const DisplaySettings& a, const DisplaySettings& b) {
  return a.name == b.name && a.timezone == b.timezone && a.ntpServer == b.ntpServer && a.width == b.width &&
         a.flapSet == b.flapSet && a.pageSeconds == b.pageSeconds && a.content == b.content;
}

const char* alignName(Align align) {
  switch (align) {
    case Align::None: return "none";
    case Align::Left: return "left";
    case Align::Center: return "center";
    case Align::Right: return "right";
  }
  return "center";
}

bool parseAlign(const std::string& s, Align& align) {
  const std::string l = lower(s);
  if (l == "none") {
    align = Align::None;
  } else if (l == "left") {
    align = Align::Left;
  } else if (l == "center" || l == "centre") {
    align = Align::Center;
  } else if (l == "right") {
    align = Align::Right;
  } else {
    return false;
  }
  return true;
}

const char* flapSetName(FlapSetVariant variant) {
  return variant == FlapSetVariant::Symbols ? "symbols" : "umlauts";
}

const char* contentKindName(ContentKind kind) { return kind == ContentKind::Clock ? "clock" : "text"; }

std::string settingsToJson(const DisplaySettings& s) {
  JsonDocument doc;
  doc["name"] = s.name;
  doc["timezone"] = s.timezone;
  doc["ntpServer"] = s.ntpServer;
  doc["width"] = s.width;
  doc["flapSet"] = flapSetName(s.flapSet);
  doc["pageSeconds"] = s.pageSeconds;
  JsonObject c = doc["content"].to<JsonObject>();
  c["kind"] = contentKindName(s.content.kind);
  c["text"] = s.content.text;
  c["align"] = alignName(s.content.align);
  std::string out;
  serializeJson(doc, out);
  return out;
}

std::string applySettingsJson(const std::string& json, DisplaySettings& settings) {
  JsonDocument doc;
  DeserializationError error = deserializeJson(doc, json);
  if (error) return std::string("invalid JSON: ") + error.c_str();
  if (!doc.is<JsonObjectConst>()) return "expected a JSON object";
  JsonObjectConst o = doc.as<JsonObjectConst>();

  DisplaySettings next = settings;
  std::string err;
  long n;
  std::string s;

  if (!(err = readString(o, "name", kMaxNameLength, true, next.name)).empty()) return err;
  if (!(err = readString(o, "timezone", kMaxTimezoneLength, true, next.timezone)).empty()) return err;
  if (!(err = readString(o, "ntpServer", kMaxNtpServerLength, false, next.ntpServer)).empty()) return err;

  n = next.width;
  if (!(err = readNumber(o, "width", 1, kMaxWidth, n)).empty()) return err;
  next.width = static_cast<uint8_t>(n);

  n = next.pageSeconds;
  if (!(err = readNumber(o, "pageSeconds", 1, 3600, n)).empty()) return err;
  next.pageSeconds = static_cast<uint16_t>(n);

  if (!(err = readString(o, "flapSet", 10, false, s)).empty()) return err;
  if (!s.empty() && !parseFlapSet(s, next.flapSet)) return "flapSet must be umlauts or symbols";

  JsonVariantConst content = o["content"];
  if (!content.isNull()) {
    if (!content.is<JsonObjectConst>()) return "content must be an object";
    if (!(err = readContent(content.as<JsonObjectConst>(), "text", next.content)).empty()) return err;
  }

  settings = next;
  return "";
}

std::string hostnameFor(const std::string& name, uint32_t chipId) {
  // Transliterate like the flaps do (ä -> ae, é -> e), keep letters and digits.
  std::vector<uint8_t> flaps = textToFlaps(name.data(), name.size(), FlapSetVariant::Symbols);
  std::string h;
  bool dash = false;
  for (uint8_t f : flaps) {
    char c = 0;
    if (f >= 1 && f <= 26) c = static_cast<char>('a' + f - 1);
    if (f >= 30 && f <= 39) c = static_cast<char>('0' + f - 30);
    if (!c) {
      dash = !h.empty();
      continue;
    }
    if (dash) h += '-';
    dash = false;
    h += c;
  }
  if (h.size() > 53) h.resize(53);  // hostnames have at most 63 characters
  while (!h.empty() && h.back() == '-') h.pop_back();
  if (h.empty()) {
    char buf[9];
    snprintf(buf, sizeof(buf), "%06x", static_cast<unsigned>(chipId));
    h = buf;
  }
  return "splitflap-" + h;
}

std::string parseDisplayRequest(ContentKind kind, const std::string& contentType, const std::string& body,
                                const QueryParams& query, DisplayRequest& request) {
  request = DisplayRequest();
  request.content.kind = kind;
  const char* textKey = kind == ContentKind::Clock ? "format" : "text";
  bool haveText = false;

  const std::string type = lower(contentType);
  if (!body.empty()) {
    if (startsWith(type, "application/json") || (type.empty() && body[0] == '{')) {
      JsonDocument doc;
      DeserializationError error = deserializeJson(doc, body);
      if (error) return std::string("invalid JSON: ") + error.c_str();
      if (!doc.is<JsonObjectConst>()) return "expected a JSON object";
      JsonObjectConst o = doc.as<JsonObjectConst>();
      std::string err;
      if (!(err = readContent(o, textKey, request.content)).empty()) return err;
      if (kind == ContentKind::Clock && o[textKey].isNull() &&
          !(err = readString(o, "text", kMaxContentText, true, request.content.text)).empty()) {
        return err;
      }
      request.content.kind = kind;  // the endpoint decides, not a "kind" field
      haveText = !o[textKey].isNull() || (kind == ContentKind::Clock && !o["text"].isNull());
      long n = 0;
      if (!(err = readNumber(o, "seconds", 0, kMaxTemporarySeconds, n)).empty()) return err;
      request.seconds = static_cast<uint32_t>(n);
    } else if (startsWith(type, "text/plain") || type.empty()) {
      if (body.size() > kMaxContentText) return "text too long";
      request.content.text = body;
      haveText = true;
    } else if (!startsWith(type, "application/x-www-form-urlencoded")) {
      return "send JSON, plain text or query parameters";
    }
  }

  for (const auto& kv : query) {
    if (kv.first == textKey || (kind == ContentKind::Clock && kv.first == "text")) {
      if (kv.second.size() > kMaxContentText) return "text too long";
      request.content.text = kv.second;
      haveText = true;
    } else if (kv.first == "align") {
      if (!parseAlign(kv.second, request.content.align)) return "align must be none, left, center or right";
    } else if (kv.first == "seconds") {
      uint32_t s;
      if (!parseUint(kv.second.c_str(), 0, kMaxTemporarySeconds, s)) {
        return "seconds must be 0-" + std::to_string(kMaxTemporarySeconds);
      }
      request.seconds = s;
    }
  }

  if (!haveText) {
    if (kind == ContentKind::Clock) {
      request.content.text = "%H:%M";
    } else {
      return "missing text";
    }
  }
  return "";
}

std::string parseModulePatch(const std::string& json, ModulePatch& patch) {
  JsonDocument doc;
  DeserializationError error = deserializeJson(doc, json);
  if (error) return std::string("invalid JSON: ") + error.c_str();
  if (!doc.is<JsonObjectConst>()) return "expected a JSON object";
  JsonObjectConst o = doc.as<JsonObjectConst>();

  ModulePatch next;
  std::string err;
  long n = -1;
  if (!(err = readNumber(o, "zeroOffset", 0, kMaxZeroOffset, n)).empty()) return err;
  if (n >= 0) {
    next.hasZeroOffset = true;
    next.zeroOffset = static_cast<uint16_t>(n);
  }
  n = -1;
  if (!(err = readNumber(o, "rpm", 1, kMaxRpm, n)).empty()) return err;
  if (n >= 0) {
    next.hasRpm = true;
    next.rpm = static_cast<uint8_t>(n);
  }
  std::string drive;
  if (!(err = readString(o, "drive", 4, false, drive)).empty()) return "drive must be wave or full";
  if (!drive.empty()) {
    if (drive != "wave" && drive != "full") return "drive must be wave or full";
    next.hasDrive = true;
    next.drive = drive == "full" ? DriveMode::Full : DriveMode::Wave;
  }
  if (!next.hasZeroOffset && !next.hasRpm && !next.hasDrive) return "give zeroOffset, rpm or drive";
  patch = next;
  return "";
}

std::string parseModuleTest(const std::string& json, FlapSetVariant variant, ModuleTestRequest& request) {
  JsonDocument doc;
  std::string err = readObject(json, doc);
  if (!err.empty()) return err;
  JsonObjectConst o = doc.as<JsonObjectConst>();

  ModuleTestRequest next;
  if (!(err = readFlap(o, variant, next.flap)).empty()) return err;
  long n = 0;
  if (!(err = readNumber(o, "blankSeconds", 0, 60, n)).empty()) return err;
  next.blankSeconds = static_cast<uint32_t>(n);
  n = kMaxTestSeconds;
  if (!(err = readNumber(o, "seconds", 1, kMaxTestSeconds, n)).empty()) return err;
  next.seconds = static_cast<uint32_t>(n);
  request = next;
  return "";
}

std::string parseRowTest(const std::string& json, FlapSetVariant variant, RowTestRequest& request) {
  JsonDocument doc;
  std::string err = readObject(json, doc);
  if (!err.empty()) return err;
  JsonObjectConst o = doc.as<JsonObjectConst>();

  RowTestRequest next;
  std::string pattern;
  readString(o, "pattern", 10, false, pattern);
  if (pattern == rowTestName(RowTest::AllFlaps)) {
    next.pattern = RowTest::AllFlaps;
  } else if (pattern == rowTestName(RowTest::SameFlap)) {
    next.pattern = RowTest::SameFlap;
  } else if (pattern == rowTestName(RowTest::Positions)) {
    next.pattern = RowTest::Positions;
  } else {
    return "pattern must be flaps, same or positions";
  }
  if (next.pattern == RowTest::SameFlap && !(err = readFlap(o, variant, next.flap)).empty()) return err;

  const bool perFlap = next.pattern == RowTest::AllFlaps;
  long n = perFlap ? kDefaultFlapStepSeconds : kMaxTestSeconds;
  if (!(err = readNumber(o, "seconds", 1, perFlap ? 60 : kMaxTestSeconds, n)).empty()) return err;
  next.seconds = static_cast<uint32_t>(n);
  request = next;
  return "";
}

std::string parseJog(const std::string& json, uint16_t& steps) {
  JsonDocument doc;
  std::string err = readObject(json, doc);
  if (!err.empty()) return err;
  long n = -1;
  if (!(err = readNumber(doc.as<JsonObjectConst>(), "steps", 1, kMaxJogSteps, n)).empty()) return err;
  if (n < 0) return "give steps (1-2000)";
  steps = static_cast<uint16_t>(n);
  return "";
}

}  // namespace sf
