#include "WebApi.h"

#include <ArduinoJson.h>
#include <ESP8266HTTPUpdateServer.h>
#include <ESP8266WebServer.h>
#include <uri/UriBraces.h>

#include "BuildInfo.h"
#include "BusMaster.h"
#include "FlapSet.h"
#include "Master.h"
#include "Module.h"
#include "ModuleOps.h"
#include "Network.h"
#include "OrderWizard.h"
#include "Settings.h"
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

void sendJson(int code, const JsonDocument& doc) {
  String out;
  serializeJson(doc, out);
  gServer.send(code, "application/json", out);
}

void sendError(int code, const std::string& message) {
  JsonDocument doc;
  doc["error"] = message;
  sendJson(code, doc);
}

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
    m["stalls"] = s.stalls;
    m["badFrames"] = s.badFrames;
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

void handleModuleAction(bool (*action)(const ops::Target&)) {
  ops::Target t;
  if (findTarget(t)) sendDone(action(t));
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
  bool ok = true;
  if (patch.hasRpm) ok = ops::setSpeed(t, patch.rpm) && ok;
  if (patch.hasDrive) ok = ops::setDriveMode(t, patch.drive) && ok;
  if (patch.hasZeroOffset) ok = ops::setZeroOffset(t, patch.zeroOffset) && ok;
  sendDone(ok);
}

void handleScan() {
  sf::StringOut log;
  const busmaster::ScanReport r = busmaster::scan(log);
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
  sf::StringOut log;
  std::string error = wizard::start(log);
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
  sf::StringOut log;
  std::string error = wizard::finish(typed, log);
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
  gServer.on("/api/modules/scan", HTTP_POST, handleScan);
  gServer.on(UriBraces("/api/modules/{}"), HTTP_PATCH, handlePatchModule);
  gServer.on(UriBraces("/api/modules/{}/calibrate"), HTTP_POST, [] { handleModuleAction(ops::calibrate); });
  gServer.on(UriBraces("/api/modules/{}/reboot"), HTTP_POST, [] { handleModuleAction(ops::reboot); });
  gServer.on("/api/calibrate", HTTP_POST, [] {
    ops::calibrateAll();
    gServer.send(204);
  });
  gServer.on("/api/order", HTTP_GET, [] { sendOrder(200); });
  gServer.on("/api/order/start", HTTP_POST, handleOrderStart);
  gServer.on("/api/order", HTTP_POST, handleOrderFinish);
  gServer.on("/api/order/cancel", HTTP_POST, [] {
    wizard::cancel();
    gServer.send(204);
  });
  gServer.on("/api/console", HTTP_POST, handleConsole);
  gServer.on("/api/reboot", HTTP_POST, [] {
    gServer.send(204);
    module::rebootSoon();
  });
  gServer.on("/api/wifi/reset", HTTP_POST, [] {
    gServer.send(204);
    network::forgetWifi();
    module::rebootSoon();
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

void update() { gServer.handleClient(); }

}  // namespace web
