#include "WebApi.h"

#include <ArduinoJson.h>
#include <ESP8266HTTPUpdateServer.h>
#include <ESP8266WebServer.h>
#include <uri/UriBraces.h>

#include "BuildInfo.h"
#include "ConfigStore.h"
#include "FlapSet.h"
#include "Master.h"
#include "Module.h"
#include "Network.h"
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

void addModules(JsonArray a) {
  // For now only the master itself; the other modules come with phase 3.
  const sf::ModuleStatus s = module::status();
  const sf::ModuleConfig& cfg = config::current();
  JsonObject m = a.add<JsonObject>();
  char hex[12];
  m["position"] = master::ownPosition();
  m["role"] = "master";
  snprintf(hex, sizeof(hex), "%06X", static_cast<unsigned>(s.chipId));
  m["chipId"] = hex;
  m["state"] = sf::motorStateName(s.state);
  if (s.flap == sf::kUnknownFlap) {
    m["flap"] = nullptr;
  } else {
    m["flap"] = s.flap;
    m["flapLabel"] = sf::flapLabel(s.flap, master::settings().flapSet);
  }
  m["homed"] = (s.flags & sf::kFlagHomed) != 0;
  m["stepsPerRev"] = s.stepsPerRev;
  m["zeroOffset"] = cfg.zeroOffset;
  m["rpm"] = cfg.rpm;
  m["drive"] = cfg.driveMode == sf::DriveMode::Full ? "full" : "wave";
  m["stalls"] = s.stalls;
  snprintf(hex, sizeof(hex), "%08X", static_cast<unsigned>(s.buildId));
  m["build"] = hex;
  m["uptime"] = s.uptime;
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

void handleCalibrateAt() {
  uint32_t pos;
  if (!sf::parseUint(gServer.pathArg(0).c_str(), 0, sf::kMaxPosition, pos)) {
    sendError(400, "position must be 0-111");
    return;
  }
  if (pos != master::ownPosition()) {
    sendError(404, "no module at this position (the master drives other modules from phase 3 on)");
    return;
  }
  module::calibrate();
  gServer.send(204);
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
  gServer.on("/api/modules", HTTP_GET, [] {
    JsonDocument doc;
    addModules(doc.to<JsonArray>());
    sendJson(200, doc);
  });
  gServer.on("/api/calibrate", HTTP_POST, [] {
    module::calibrate();  // all modules from phase 3 on
    gServer.send(204);
  });
  gServer.on(UriBraces("/api/modules/{}/calibrate"), HTTP_POST, handleCalibrateAt);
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
