#include "Master.h"

#include <Arduino.h>

#include "ConfigStore.h"
#include "FlapSet.h"
#include "Module.h"
#include "Network.h"
#include "SettingsStore.h"
#include "WebApi.h"

namespace master {

namespace {

sf::DisplaySettings gSettings;
sf::DisplayEngine gEngine;
bool gWebRunning = false;
bool gPortalShown = false;
std::string gShownIp;  // the IP address last shown on the flaps

void applyDisplaySettings() {
  gEngine.setWidth(gSettings.width);
  gEngine.setFlapSet(gSettings.flapSet);
  gEngine.setPageMs(gSettings.pageSeconds * 1000u);
}

// Sends a line to the modules. For now only the master's own flap.
void output(const std::vector<uint8_t>& line) {
  const uint8_t pos = ownPosition();
  if (pos < line.size()) module::showFlap(line[pos]);
}

std::vector<uint8_t> setupLine() {
  sf::Content c;
  c.text = "WIFI SETUP";
  return sf::DisplayEngine::render(c, gSettings.width, gSettings.flapSet, nullptr)[0];
}

// Shows the IP address for a while (every page twice), so the web page can be
// found without USB, then goes back to what was shown.
void showIpAddress(const std::string& ip, sf::Out& log) {
  sf::Content c;
  c.text = sf::ipAddressText(ip, gSettings.width);
  const size_t pages = sf::DisplayEngine::render(c, gSettings.width, gSettings.flapSet, nullptr).size();
  const uint32_t seconds = static_cast<uint32_t>(pages) * gSettings.pageSeconds * 2u;
  gEngine.showFor(c, seconds, millis());
  log.printf("Display: showing the IP address for %u s\n", static_cast<unsigned>(seconds));
}

// Recomputes what to show and sends it if it changed.
void refreshDisplay() {
  struct tm t;
  const bool haveTime = network::localTime(t);
  const bool changed = gEngine.update(millis(), haveTime ? &t : nullptr);
  const bool portal = network::portalActive();
  if (portal != gPortalShown) {
    output(portal ? setupLine() : gEngine.line());
    gPortalShown = portal;
  } else if (changed && !portal) {
    output(gEngine.line());
  }
}

}  // namespace

void begin(sf::Out& log, sf::Console& console) {
  gSettings = settings_store::load(log);
  applyDisplaySettings();
  gEngine.show(gSettings.content, millis());

  network::configureTime(gSettings.timezone, gSettings.ntpServer);
  const std::string host = sf::hostnameFor(gSettings.name, ESP.getChipId());
  network::begin(host, log);
  web::setConsole(&console);
}

void update(sf::Out& log) {
  network::update(log);

  // Port 80 belongs to the setup portal while it's open
  const bool portal = network::portalActive();
  if (!portal && network::connected() && !gWebRunning) {
    web::begin();
    gWebRunning = true;
    log.printf("Web: http://%s.local/ or http://%s/\n", network::hostname().c_str(), network::ip().c_str());
  } else if (portal && gWebRunning) {
    web::stop();
    gWebRunning = false;
  }
  if (gWebRunning) web::update();

  // After the start, and whenever the WiFi comes back with another address
  if (!portal && network::connected()) {
    const std::string ip = network::ip();
    if (ip != gShownIp) {
      gShownIp = ip;
      showIpAddress(ip, log);
    }
  }

  refreshDisplay();
}

void display(const sf::DisplayRequest& request) {
  if (request.seconds) {
    gEngine.showFor(request.content, request.seconds, millis());
  } else {
    gEngine.show(request.content, millis());
    gSettings.content = request.content;
    settings_store::save(gSettings);
  }
  refreshDisplay();
}

void clear() {
  sf::DisplayRequest r;
  display(r);
}

const sf::DisplayEngine& engine() { return gEngine; }

const sf::DisplaySettings& settings() { return gSettings; }

std::string patchSettings(const std::string& json) {
  sf::DisplaySettings next = gSettings;
  std::string error = sf::applySettingsJson(json, next);
  if (!error.empty()) return error;

  const bool timeChanged = next.timezone != gSettings.timezone || next.ntpServer != gSettings.ntpServer;
  const bool nameChanged = next.name != gSettings.name;
  const bool contentChanged = !(next.content == gSettings.content);
  gSettings = next;
  settings_store::save(gSettings);

  applyDisplaySettings();
  if (contentChanged) gEngine.show(gSettings.content, millis());
  if (timeChanged) network::configureTime(gSettings.timezone, gSettings.ntpServer);
  if (nameChanged) network::setHostname(sf::hostnameFor(gSettings.name, ESP.getChipId()));
  refreshDisplay();
  return "";
}

uint8_t ownPosition() {
  const uint8_t pos = config::current().position;
  return pos == sf::kNoPosition ? 0 : pos;
}

std::string lineText(const std::vector<uint8_t>& line) {
  std::string s;
  for (uint8_t f : line) {
    const char* label = sf::flapLabel(f, gSettings.flapSet);
    s += label ? label : " ";
  }
  return s;
}

}  // namespace master
