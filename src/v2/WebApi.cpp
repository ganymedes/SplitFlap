#include "WebApi.h"

#include <ArduinoJson.h>
#include <ESP8266HTTPUpdateServer.h>
#include <ESP8266WebServer.h>
#include <uri/UriBraces.h>

#include <algorithm>
#include <memory>
#include <new>

#include "BuildInfo.h"
#include "BusMaster.h"
#include "Events.h"
#include "FlapSet.h"
#include "Master.h"
#include "Module.h"
#include "ModuleOps.h"
#include "Network.h"
#include "OrderWizard.h"
#include "Settings.h"
#include "UpdateModules.h"
#include "WebAssets.h"

namespace web {

namespace {

ESP8266WebServer gServer(80);
ESP8266HTTPUpdateServer gUpdater;
sf::Console* gConsole = nullptr;
bool gRoutesAdded = false;

std::string body() { return std::string(gServer.arg("plain").c_str()); }

std::string contentType() { return std::string(gServer.header("Content-Type").c_str()); }

sf::QueryParams queryParams() {
  sf::QueryParams q;
  for (int i = 0; i < gServer.args(); i++) {
    if (gServer.argName(i) == "plain") continue;
    q.emplace_back(gServer.argName(i).c_str(), gServer.arg(i).c_str());
  }
  return q;
}

// Passes ArduinoJson's output to the client in pieces (it writes a byte at a
// time), so a reply never has to fit the heap as a whole.
class ClientWriter {
 public:
  explicit ClientWriter(WiFiClient& client) : client_(client) {}
  ~ClientWriter() { flush(); }
  size_t write(uint8_t c) {
    buf_[len_++] = c;
    if (len_ == sizeof(buf_)) flush();
    return 1;
  }
  size_t write(const uint8_t* s, size_t n) {
    for (size_t i = 0; i < n; i++) write(s[i]);
    return n;
  }

 private:
  void flush() {
    // A client that stops reading makes each write wait for its timeout, so
    // the rest of the reply is dropped after the first piece that fails.
    if (len_ && ok_) ok_ = client_.write(buf_, len_) == len_;
    len_ = 0;
  }
  WiFiClient& client_;
  bool ok_ = true;
  uint8_t buf_[256];
  size_t len_ = 0;
};

void sendJson(int code, const JsonDocument& doc) {
  gServer.setContentLength(measureJson(doc));
  gServer.send(code, "application/json", "");
  ClientWriter out(gServer.client());
  serializeJson(doc, out);
}

void sendError(int code, const std::string& message) {
  JsonDocument doc;
  doc["error"] = message;
  sendJson(code, doc);
}

// Serial and the web page's log
sf::Out& log() { return events::log(); }

unsigned chip(const ops::Target& t) { return static_cast<unsigned>(t.chipId); }

void addContent(JsonObject o, const sf::Content& c) {
  o["kind"] = sf::contentKindName(c.kind);
  o["text"] = c.text;
  o["align"] = sf::alignName(c.align);
}

void addDisplay(JsonObject o) {
  const sf::DisplayEngine& e = master::engine();
  o["width"] = e.width();
  o["flapSet"] = sf::flapSetName(e.flapSet());
  o["line"] = master::lineText(e.line());
  JsonArray pages = o["pages"].to<JsonArray>();
  for (const sf::Line& p : e.pages()) pages.add(master::lineText(p));
  o["page"] = e.pageIndex();
  addContent(o["permanent"].to<JsonObject>(), e.permanent());
  if (e.temporaryActive()) {
    JsonObject t = o["temporary"].to<JsonObject>();
    addContent(t, e.temporary());
    t["secondsLeft"] = (e.temporaryLeftMs(millis()) + 999) / 1000;
  } else {
    o["temporary"] = nullptr;
  }
}

std::string hex(uint32_t v, int digits) {
  char buf[12];
  snprintf(buf, sizeof(buf), "%0*X", digits, static_cast<unsigned>(v));
  return buf;
}

// The master and the modules on the bus (see ops::list). Places of the row
// without a module aren't listed; the web page shows them from the width.
void addModules(JsonArray a) {
  for (const ops::Info& i : ops::list()) {
    const sf::ModuleStatus& s = i.status;
    JsonObject m = a.add<JsonObject>();
    if (s.position == sf::kNoPosition) {
      m["position"] = nullptr;
    } else {
      m["position"] = s.position;
    }
    m["role"] = i.isMaster ? "master" : "module";
    m["chipId"] = hex(s.chipId, 6);
    if (i.isMaster) {
      m["address"] = nullptr;
    } else {
      m["address"] = "0x" + hex(i.address, 2);
    }
    m["missing"] = i.missing;
    m["state"] = sf::motorStateName(s.state);
    if (s.flap == sf::kUnknownFlap) {
      m["flap"] = nullptr;
    } else {
      m["flap"] = s.flap;
      m["flapLabel"] = sf::flapLabel(s.flap, master::settings().flapSet);
    }
    m["homed"] = (s.flags & sf::kFlagHomed) != 0;
    m["magnet"] = (s.flags & sf::kFlagHallActive) != 0;
    m["updating"] = (s.flags & sf::kFlagUpdating) != 0;
    const uint8_t test = master::flapTest().flapFor(s.chipId, s.position);
    if (test == sf::kUnknownFlap) {
      m["testFlap"] = nullptr;
    } else {
      m["testFlap"] = test;
    }
    m["stalls"] = s.stalls;
    m["badFrames"] = s.badFrames;
    m["missedPolls"] = i.missedPolls;
    m["restarts"] = i.restarts;
    m["lastSeenSeconds"] = (millis() - i.lastSeenMs) / 1000;
    m["uptimeMinutes"] = s.uptimeMinutes;
    if (i.hasInfo) {
      m["stepsPerRev"] = s.stepsPerRev;
      m["zeroOffset"] = s.zeroOffset;
      m["rpm"] = s.rpm;
      m["drive"] = s.driveMode == static_cast<uint8_t>(sf::DriveMode::Full) ? "full" : "wave";
      m["build"] = hex(s.buildId, 8);
      m["sameFirmware"] = s.buildId == build::id;
    } else {  // not read yet
      for (const char* k : {"stepsPerRev", "zeroOffset", "rpm", "drive", "build", "sameFirmware"}) m[k] = nullptr;
    }
  }
}

// The running test (see master::flapTest()).
void addTest(JsonObject o) {
  const sf::FlapTest& t = master::flapTest();
  const sf::FlapSetVariant set = master::settings().flapSet;
  if (t.row() == sf::RowTest::None) {
    o["row"] = nullptr;
  } else {
    o["row"] = sf::rowTestName(t.row());
    if (t.row() != sf::RowTest::Positions) {
      o["flap"] = t.rowFlap();
      o["flapLabel"] = sf::flapLabel(t.rowFlap(), set);
    }
  }
  JsonArray mods = o["modules"].to<JsonArray>();
  for (const sf::ModuleTest& m : t.modules()) {
    JsonObject j = mods.add<JsonObject>();
    j["chipId"] = hex(m.chipId, 6);
    j["flap"] = m.flap;
    j["flapLabel"] = sf::flapLabel(m.flap, set);
    j["blankNow"] = m.blankNow;
  }
  o["secondsLeft"] = (t.msLeft(millis()) + 999) / 1000;
}

void addOrder(JsonObject o) {
  o["active"] = wizard::active();
  JsonArray letters = o["letters"].to<JsonArray>();
  if (!wizard::active()) return;
  for (const wizard::Entry& e : wizard::entries()) {
    JsonObject l = letters.add<JsonObject>();
    l["letter"] = std::string(1, e.letter);  // a copy: ArduinoJson keeps char arrays by pointer
    l["role"] = e.isMaster ? "master" : "module";
    l["chipId"] = hex(e.chipId, 6);
    l["shown"] = e.shown;
  }
}

// The last firmware update of the modules (null before the first).
void addUpdate(JsonVariant v) {
  const sf::FirmwareUpdate& u = updates::state();
  if (u.entries().empty()) {
    v.set(nullptr);
    return;
  }
  JsonObject o = v.to<JsonObject>();
  o["running"] = u.running();
  o["build"] = hex(u.buildId(), 8);
  const std::string net = updates::networkName();
  if (net.empty()) {
    o["network"] = nullptr;
  } else {
    o["network"] = net;
  }
  JsonArray a = o["modules"].to<JsonArray>();
  for (const sf::UpdateEntry& e : u.entries()) {
    JsonObject m = a.add<JsonObject>();
    m["chipId"] = hex(e.chipId, 6);
    m["result"] = sf::updateResultName(e.result);
  }
}

void handleStatus() {
  JsonDocument doc;
  const sf::DisplaySettings& st = master::settings();
  doc["name"] = st.name;
  doc["hostname"] = network::hostname();
  JsonObject fw = doc["firmware"].to<JsonObject>();
  char hex[12];
  snprintf(hex, sizeof(hex), "%08X", static_cast<unsigned>(build::id));
  fw["build"] = hex;
  fw["git"] = build::git;
  fw["time"] = build::time;
  doc["uptime"] = millis() / 1000;
  doc["freeHeap"] = ESP.getFreeHeap();

  JsonObject wifi = doc["wifi"].to<JsonObject>();
  wifi["ssid"] = network::ssid();
  wifi["ip"] = network::ip();
  wifi["rssi"] = network::rssi();

  JsonObject time = doc["time"].to<JsonObject>();
  struct tm t;
  if (network::localTime(t)) {
    char buf[24];
    strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &t);
    time["local"] = buf;
  } else {
    time["local"] = nullptr;
  }
  time["timezone"] = st.timezone;

  addDisplay(doc["display"].to<JsonObject>());
  addModules(doc["modules"].to<JsonArray>());
  doc["orderWizard"] = wizard::active();
  if (master::flapTest().active()) {
    addTest(doc["test"].to<JsonObject>());
  } else {
    doc["test"] = nullptr;
  }
  addUpdate(doc["update"]);
  doc["logCount"] = events::entries().total();
  sendJson(200, doc);
}

void sendDisplay() {
  JsonDocument doc;
  addDisplay(doc.to<JsonObject>());
  sendJson(200, doc);
}

void handleDisplay(sf::ContentKind kind) {
  sf::DisplayRequest request;
  std::string error = sf::parseDisplayRequest(kind, contentType(), body(), queryParams(), request);
  if (!error.empty()) {
    sendError(400, error);
    return;
  }
  master::display(request);
  sendDisplay();
}

void handlePreview() {
  const sf::ContentKind kind = gServer.arg("kind") == "clock" ? sf::ContentKind::Clock : sf::ContentKind::Text;
  sf::DisplayRequest request;
  std::string error = sf::parseDisplayRequest(kind, contentType(), body(), queryParams(), request);
  if (!error.empty()) {
    sendError(400, error);
    return;
  }
  const sf::DisplayEngine& e = master::engine();
  struct tm t;
  const bool haveTime = network::localTime(t);
  JsonDocument doc;
  JsonArray pages = doc["pages"].to<JsonArray>();
  for (const sf::Line& p : sf::DisplayEngine::render(request.content, e.width(), e.flapSet(), haveTime ? &t : nullptr)) {
    pages.add(master::lineText(p));
  }
  sendJson(200, doc);
}

void sendSettings() {
  gServer.send(200, "application/json", sf::settingsToJson(master::settings()).c_str());
}

void handlePatchSettings() {
  std::string error = master::patchSettings(body());
  if (!error.empty()) {
    sendError(400, error);
    return;
  }
  log().println("Web: settings saved");
  sendSettings();
}

void sendModules() {
  JsonDocument doc;
  addModules(doc.to<JsonArray>());
  sendJson(200, doc);
}

// For /api/modules/{id}/...: the module, or sends 404 and returns false.
bool findTarget(ops::Target& t) {
  std::string error = ops::find(gServer.pathArg(0).c_str(), t);
  if (error.empty()) return true;
  sendError(404, error);
  return false;
}

void sendDone(bool ok) {
  if (ok) {
    gServer.send(204);
  } else {
    sendError(502, "the module didn't take it");
  }
}

void handleModuleAction(bool (*action)(const ops::Target&), const char* what) {
  ops::Target t;
  if (!findTarget(t)) return;
  log().printf("Web: %s %06X\n", what, chip(t));
  sendDone(action(t));
}

// The flap a module was asked for last (kUnknownFlap if not known).
uint8_t targetFlap(const ops::Target& t) {
  if (t.isMaster) return module::status().targetFlap;
  const sf::BusModule* m = busmaster::table().findChip(t.chipId);
  return m ? m->status.targetFlap : sf::kUnknownFlap;
}

constexpr uint8_t kQuestionFlap = 43;
constexpr uint8_t kExclamationFlap = 44;
constexpr uint32_t kIdentifyMs = 10000;

void handleIdentify() {
  ops::Target t;
  if (!findTarget(t)) return;
  // A flap that differs from the one it shows, so it turns
  const uint8_t flap = targetFlap(t) == kQuestionFlap ? kExclamationFlap : kQuestionFlap;
  master::testModule(t.chipId, flap, 0, kIdentifyMs);
  gServer.send(204);
}

void handleModuleTest() {
  sf::ModuleTestRequest r;
  std::string error = sf::parseModuleTest(body(), master::settings().flapSet, r);
  if (!error.empty()) {
    sendError(400, error);
    return;
  }
  ops::Target t;
  if (!findTarget(t)) return;
  log().printf("Web: test %06X, flap %u for %u s\n", chip(t), r.flap, static_cast<unsigned>(r.seconds));
  master::testModule(t.chipId, r.flap, r.blankSeconds * 1000, r.seconds * 1000);
  gServer.send(204);
}

void handleJog() {
  uint16_t steps;
  std::string error = sf::parseJog(body(), steps);
  if (!error.empty()) {
    sendError(400, error);
    return;
  }
  ops::Target t;
  if (!findTarget(t)) return;
  log().printf("Web: jog %06X %u steps\n", chip(t), steps);
  if (ops::jog(t, steps)) {
    gServer.send(204);
  } else {
    sendError(502, "only while the module stands still after finding its magnet (calibrate it first)");
  }
}

void handleZeroHere() {
  ops::Target t;
  if (!findTarget(t)) return;
  log().printf("Web: zero here %06X\n", chip(t));
  if (ops::zeroHere(t)) {
    gServer.send(204);
  } else {
    sendError(502, "only while the module stands still after finding its magnet (calibrate it first)");
  }
}

void handleRowTest() {
  sf::RowTestRequest r;
  std::string error = sf::parseRowTest(body(), master::settings().flapSet, r);
  if (!error.empty()) {
    sendError(400, error);
    return;
  }
  log().printf("Web: row test %s\n", sf::rowTestName(r.pattern));
  master::testRow(r);
  gServer.send(204);
}

void sendFlaps() {
  JsonDocument doc;
  const sf::FlapSetVariant set = master::settings().flapSet;
  doc["flapSet"] = sf::flapSetName(set);
  JsonArray a = doc["flaps"].to<JsonArray>();
  for (uint8_t f = 0; f < sf::kFlapCount; f++) a.add(sf::flapLabel(f, set));
  sendJson(200, doc);
}

void sendLog() {
  JsonDocument doc;
  const sf::EventLog& e = events::entries();
  doc["count"] = e.total();
  JsonArray a = doc["events"].to<JsonArray>();
  for (size_t i = 0; i < e.size(); i++) {
    const sf::Event& ev = e.at(i);
    JsonObject o = a.add<JsonObject>();
    const std::string time = events::timeText(ev);
    if (time.empty()) {
      o["time"] = nullptr;
    } else {
      o["time"] = time;
    }
    o["uptime"] = ev.ms / 1000;
    o["text"] = static_cast<const char*>(ev.text);  // kept by pointer: the log doesn't change meanwhile
  }
  sendJson(200, doc);
}

void handlePatchModule() {
  sf::ModulePatch patch;
  std::string error = sf::parseModulePatch(body(), patch);
  if (!error.empty()) {
    sendError(400, error);
    return;
  }
  ops::Target t;
  if (!findTarget(t)) return;
  log().printf("Web: module %06X", chip(t));
  if (patch.hasZeroOffset) log().printf(", zero offset %u", patch.zeroOffset);
  if (patch.hasRpm) log().printf(", %u rpm", patch.rpm);
  if (patch.hasDrive) log().printf(", drive %s", patch.drive == sf::DriveMode::Full ? "full" : "wave");
  log().println();
  bool ok = true;
  if (patch.hasRpm) ok = ops::setSpeed(t, patch.rpm) && ok;
  if (patch.hasDrive) ok = ops::setDriveMode(t, patch.drive) && ok;
  if (patch.hasZeroOffset) ok = ops::setZeroOffset(t, patch.zeroOffset) && ok;
  sendDone(ok);
}

// The same speed or drive for the master and every module that answers.
void handlePatchAllModules() {
  sf::ModulePatch patch;
  std::string error = sf::parseModulePatch(body(), patch);
  if (error.empty() && patch.hasZeroOffset) error = "each module has its own zero offset: change it per module";
  if (!error.empty()) {
    sendError(400, error);
    return;
  }
  log().print("Web: all modules");
  if (patch.hasRpm) log().printf(", %u rpm", patch.rpm);
  if (patch.hasDrive) log().printf(", drive %s", patch.drive == sf::DriveMode::Full ? "full" : "wave");
  log().println();
  JsonDocument doc;
  JsonArray changed = doc["changed"].to<JsonArray>();
  JsonArray failed = doc["failed"].to<JsonArray>();
  for (const ops::Target& t : ops::all()) {
    bool ok = true;
    if (patch.hasRpm) ok = ops::setSpeed(t, patch.rpm) && ok;
    if (patch.hasDrive) ok = ops::setDriveMode(t, patch.drive) && ok;
    (ok ? changed : failed).add(hex(t.chipId, 6));
  }
  sendJson(200, doc);
}

void handleUpdateModules() {
  const std::string error = updates::start(log());
  if (!error.empty()) {
    sendError(409, error);
    return;
  }
  JsonDocument doc;
  addUpdate(doc.to<JsonVariant>());
  sendJson(200, doc);
}

// The master's own firmware, as it is in its flash (the modules download it
// during an update). x-MD5 lets the download check it.
// GET /firmware.bin: the master's own firmware, for the modules' update.
// streamFirmware() sends it a piece at a time from update(), so loop() keeps
// running: the display goes on, and web requests get a short answer at once
// (the hook in addRoutes()) instead of piling up in memory. One download at
// a time.
struct Download {
  WiFiClient client;
  uint32_t size = 0;
  uint32_t sent = 0;
  uint32_t lastMs = 0;  // when a piece last went out
};
std::unique_ptr<Download> gDownload;
constexpr uint32_t kDownloadStallMs = 10000;

void sendFirmware() {
  if (gDownload) {
    sendError(503, "sending the firmware to another module");
    return;
  }
  const uint32_t size = ESP.getSketchSize();
  const String md5 = ESP.getSketchMD5();
  std::unique_ptr<Download> d(new (std::nothrow) Download);
  if (!size || !md5.length() || !d) {
    sendError(500, "can't read the firmware");
    return;
  }
  log().printf("Web: sending the firmware to %s\n", gServer.client().remoteIP().toString().c_str());
  gServer.sendHeader("x-MD5", md5);
  gServer.setContentLength(size);
  gServer.send(200, "application/octet-stream", "");
  d->client = gServer.client();
  d->size = size;
  d->lastMs = millis();
  gDownload = std::move(d);
}

void streamFirmware() {
  if (!gDownload) return;
  updates::downloading();
  Download& d = *gDownload;
  const uint32_t now = millis();
  if (d.sent >= d.size) {
    d.client.flush(2000);  // until the module has it all
    gDownload.reset();
    return;
  }
  if (!d.client.connected() || now - d.lastMs > kDownloadStallMs) {
    log().printf("Web: the firmware download stopped after %u of %u bytes\n", static_cast<unsigned>(d.sent),
                 static_cast<unsigned>(d.size));
    gDownload.reset();
    return;
  }
  uint32_t buf[128];  // flashRead reads whole words
  const uint32_t left = d.size - d.sent;
  uint32_t n = std::min<uint32_t>(std::min<uint32_t>(d.client.availableForWrite(), sizeof(buf)), left);
  if (n < left) n &= ~3u;  // the next piece starts on a word
  if (n == 0) return;      // wait for the module to take what's on the way
  if (!ESP.flashRead(d.sent, buf, (n + 3) & ~3u) || d.client.write(reinterpret_cast<const uint8_t*>(buf), n) != n) {
    log().println("Web: the firmware download failed");
    gDownload.reset();
    return;
  }
  d.sent += n;
  d.lastMs = now;
}

void handleScan() {
  const busmaster::ScanReport r = busmaster::scan(log());
  log().printf("Web: scan, %u modules found\n", static_cast<unsigned>(r.found));
  JsonDocument doc;
  doc["found"] = r.found;
  doc["moved"] = r.moved;
  JsonArray un = doc["unresolved"].to<JsonArray>();
  for (uint8_t a : r.unresolved) un.add("0x" + hex(a, 2));
  addModules(doc["modules"].to<JsonArray>());
  sendJson(200, doc);
}

void sendOrder(int code) {
  JsonDocument doc;
  addOrder(doc.to<JsonObject>());
  sendJson(code, doc);
}

void handleOrderStart() {
  log().println("Web: order wizard");
  std::string error = wizard::start(log());
  if (!error.empty()) {
    sendError(400, error);
    return;
  }
  sendOrder(200);
}

// The letters: {"order": "BAC"}, ?order=BAC, or a plain-text body.
void handleOrderFinish() {
  std::string typed;
  if (gServer.hasArg("order")) {
    typed = gServer.arg("order").c_str();
  } else if (contentType().rfind("application/json", 0) == 0) {
    JsonDocument doc;
    if (deserializeJson(doc, body()) || !doc["order"].is<const char*>()) {
      sendError(400, "expected {\"order\": \"<letters from left to right>\"}");
      return;
    }
    typed = doc["order"].as<const char*>();
  } else {
    typed = body();
  }
  log().printf("Web: order %s\n", typed.c_str());
  std::string error = wizard::finish(typed, log());
  if (!error.empty()) {
    sendError(400, error);
    return;
  }
  sendModules();
}

void handleConsole() {
  if (!gConsole) {
    sendError(503, "no console");
    return;
  }
  std::string line = body();
  if (line.empty()) line = std::string(gServer.arg("command").c_str());
  log().printf("Web console: %s\n", line.c_str());
  sf::StringOut out;
  gConsole->execute(line.c_str(), out);
  gServer.send(200, "text/plain; charset=utf-8", out.text.c_str());
}

void sendAsset(const WebAsset& a) {
  gServer.sendHeader("Content-Encoding", "gzip");
  gServer.sendHeader("Cache-Control", "no-cache");
  gServer.send_P(200, a.mime, reinterpret_cast<PGM_P>(a.data), a.size);
}

void handleNotFound() {
  if (gServer.method() == HTTP_OPTIONS) {  // CORS preflight
    gServer.sendHeader("Access-Control-Allow-Methods", "GET, POST, PATCH, OPTIONS");
    gServer.sendHeader("Access-Control-Allow-Headers", "Content-Type");
    gServer.send(204);
    return;
  }
  if (gServer.uri().startsWith("/api/")) {
    sendError(404, "no such API endpoint, see the README");
    return;
  }
  gServer.send(404, "text/plain", "Not found");
}

void addRoutes() {
  gServer.collectHeaders("Content-Type");
  gServer.enableCORS(true);

  for (size_t i = 0; i < kWebAssetCount; i++) {
    const WebAsset* a = &kWebAssets[i];
    gServer.on(a->path, HTTP_GET, [a]() { sendAsset(*a); });
  }

  gServer.on("/api/status", HTTP_GET, handleStatus);
  gServer.on("/api/display", HTTP_GET, sendDisplay);
  gServer.on("/api/display", HTTP_POST, [] { handleDisplay(sf::ContentKind::Text); });
  gServer.on("/api/clock", HTTP_POST, [] { handleDisplay(sf::ContentKind::Clock); });
  gServer.on("/api/clear", HTTP_POST, [] {
    master::clear();
    sendDisplay();
  });
  gServer.on("/api/preview", HTTP_POST, handlePreview);
  gServer.on("/api/settings", HTTP_GET, sendSettings);
  gServer.on("/api/settings", HTTP_PATCH, handlePatchSettings);
  gServer.on("/api/settings", HTTP_POST, handlePatchSettings);
  gServer.on("/api/modules", HTTP_GET, sendModules);
  gServer.on("/api/modules", HTTP_PATCH, handlePatchAllModules);
  gServer.on("/api/modules/scan", HTTP_POST, handleScan);
  gServer.on("/api/modules/update", HTTP_POST, handleUpdateModules);
  gServer.on("/api/modules/update/stop", HTTP_POST, [] {
    updates::stop(log());
    gServer.send(204);
  });
  gServer.on("/firmware.bin", HTTP_GET, sendFirmware);
  gServer.on(UriBraces("/api/modules/{}"), HTTP_PATCH, handlePatchModule);
  gServer.on(UriBraces("/api/modules/{}/calibrate"), HTTP_POST,
             [] { handleModuleAction(ops::calibrate, "calibrate"); });
  gServer.on(UriBraces("/api/modules/{}/reboot"), HTTP_POST, [] { handleModuleAction(ops::reboot, "restart"); });
  gServer.on(UriBraces("/api/modules/{}/identify"), HTTP_POST, handleIdentify);
  gServer.on(UriBraces("/api/modules/{}/test"), HTTP_POST, handleModuleTest);
  gServer.on(UriBraces("/api/modules/{}/jog"), HTTP_POST, handleJog);
  gServer.on(UriBraces("/api/modules/{}/zero-here"), HTTP_POST, handleZeroHere);
  gServer.on("/api/calibrate", HTTP_POST, [] {
    log().println("Web: calibrate all");
    ops::calibrateAll();
    gServer.send(204);
  });
  gServer.on("/api/test", HTTP_POST, handleRowTest);
  gServer.on("/api/test/stop", HTTP_POST, [] {
    if (master::flapTest().active()) log().println("Web: tests ended");
    master::stopTest();
    gServer.send(204);
  });
  gServer.on("/api/flaps", HTTP_GET, sendFlaps);
  gServer.on("/api/log", HTTP_GET, sendLog);
  gServer.on("/api/log/clear", HTTP_POST, [] {
    events::clear();
    gServer.send(204);
  });
  gServer.on("/api/order", HTTP_GET, [] { sendOrder(200); });
  gServer.on("/api/order/start", HTTP_POST, handleOrderStart);
  gServer.on("/api/order", HTTP_POST, handleOrderFinish);
  gServer.on("/api/order/cancel", HTTP_POST, [] {
    log().println("Web: order wizard cancelled");
    wizard::cancel();
    gServer.send(204);
  });
  gServer.on("/api/console", HTTP_POST, handleConsole);
  gServer.on("/api/reboot", HTTP_POST, [] {
    log().println("Web: restart");
    gServer.send(204);
    module::rebootSoon();
  });
  gServer.on("/api/wifi/reset", HTTP_POST, [] {
    log().println("Web: forget the WiFi");
    gServer.send(204);
    network::forgetWifi();
    module::rebootSoon();
  });

  // While a module downloads the firmware, the master has no memory to spare
  // for other replies (a status reply next to the download ran the heap
  // out): it answers everything else with a short 503, and the page keeps
  // its last state meanwhile.
  gServer.addHook([](const String&, const String& url, WiFiClient* client, ESP8266WebServer::ContentTypeFunction) {
    if (!gDownload || url == "/firmware.bin" || url == "/api/modules/update/stop") {
      return ESP8266WebServer::CLIENT_REQUEST_CAN_CONTINUE;
    }
    static const char kBody[] = "{\"error\":\"busy: a module is downloading the firmware\"}";
    client->printf("HTTP/1.1 503 Service Unavailable\r\nContent-Type: application/json\r\nContent-Length: %u\r\n"
                   "Connection: close\r\n\r\n%s",
                   static_cast<unsigned>(sizeof(kBody) - 1), kBody);
    return ESP8266WebServer::CLIENT_REQUEST_IS_HANDLED;
  });

  gUpdater.setup(&gServer, "/update");  // firmware upload page
  gServer.onNotFound(handleNotFound);
}

}  // namespace

void setConsole(sf::Console* console) { gConsole = console; }

void begin() {
  if (!gRoutesAdded) {
    addRoutes();
    gRoutesAdded = true;
  }
  gServer.begin();
}

void stop() { gServer.stop(); }

void update() {
  gServer.handleClient();
  streamFirmware();
}

}  // namespace web
