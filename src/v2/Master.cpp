#include "Master.h"

#include <Arduino.h>

#include <algorithm>

#include "BusMaster.h"
#include "ConfigStore.h"
#include "FlapSet.h"
#include "Module.h"
#include "Network.h"
#include "OrderWizard.h"
#include "SettingsStore.h"
#include "UpdateModules.h"
#include "WebApi.h"

namespace master {

namespace {

sf::DisplaySettings gSettings;
sf::DisplayEngine gEngine;
bool gWebRunning = false;
bool gPortalShown = false;
std::string gShownIp;  // the IP address last shown on the flaps
std::vector<uint8_t> gLastLine;  // sent to the modules last (without test flaps)
uint32_t gScanAt = 0;            // the first scan, once the modules have started
sf::FlapTest gTest;

// The modules start about as fast as the master; give them time for their I2C.
constexpr uint32_t kFirstScanMs = 2000;

void applyDisplaySettings() {
  gEngine.setWidth(gSettings.width);
  gEngine.setFlapSet(gSettings.flapSet);
  gEngine.setPageMs(gSettings.pageSeconds * 1000u);
}

// For busmaster::update(): a module's test flap, else its flap of the line.
uint8_t wantedFlap(const sf::ModuleStatus& st) {
  const uint8_t test = gTest.flapFor(st.chipId, st.position);
  if (test != sf::kUnknownFlap) return test;
  if (st.position == sf::kNoPosition || st.position >= gLastLine.size()) return sf::kUnknownFlap;
  return gLastLine[st.position];
}

bool inLine(uint8_t position, const std::vector<uint8_t>& line) {
  return position != sf::kNoPosition && position < line.size();
}

// Sends gLastLine with the test flaps: the master's own flap, one broadcast
// for the others, and their test flaps to modules outside the row.
void sendFlaps() {
  std::vector<uint8_t> line = gLastLine;
  const uint8_t own = ownPosition();
  const uint32_t ownChip = ESP.getChipId();
  for (size_t p = 0; p < line.size(); p++) {
    uint32_t chip = 0;  // none: only a row test applies
    if (p == own) {
      chip = ownChip;
    } else if (const sf::BusModule* m = busmaster::table().findPosition(static_cast<uint8_t>(p))) {
      chip = m->status.chipId;
    }
    const uint8_t f = gTest.flapFor(chip, static_cast<uint8_t>(p));
    if (f != sf::kUnknownFlap) line[p] = f;
  }

  if (own < line.size()) {
    module::showFlap(line[own]);
  } else {
    const uint8_t f = gTest.flapFor(ownChip, sf::kNoPosition);
    if (f != sf::kUnknownFlap) module::showFlap(f);
  }
  busmaster::broadcast(line);

  const std::vector<uint32_t> ended = gTest.takeEnded();
  for (const sf::BusModule& m : busmaster::table().modules()) {
    if (m.missing() || inLine(m.status.position, line)) continue;
    uint8_t f = gTest.flapFor(m.status.chipId, sf::kNoPosition);
    // The display has no flap for it: the blank flap after its test
    if (f == sf::kUnknownFlap && std::find(ended.begin(), ended.end(), m.status.chipId) != ended.end()) {
      f = sf::kBlankFlap;
    }
    if (f != sf::kUnknownFlap) busmaster::send(m.address, sf::BusCommand::ShowFlap, &f, 1);
  }
}

// Sends a line to the modules. While the order wizard is open, the modules
// show its letters.
void output(const std::vector<uint8_t>& line) {
  if (wizard::active()) return;
  gLastLine = line;
  sendFlaps();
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

  busmaster::begin();
  gScanAt = (millis() + kFirstScanMs) | 1;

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

  if (wizard::active()) gTest.stop();
  if (gTest.update(millis()) && !wizard::active()) sendFlaps();

  if (gScanAt && static_cast<int32_t>(millis() - gScanAt) >= 0) {
    gScanAt = 0;
    const busmaster::ScanReport r = busmaster::scan(log);
    log.printf("Bus: %u modules found\n", static_cast<unsigned>(r.found));
  }
  busmaster::update(wizard::active() ? nullptr : wantedFlap, log);
  wizard::update(log);
  updates::update(log);
}

void resendLine() { output(network::portalActive() ? setupLine() : gEngine.line()); }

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

void testModule(uint32_t chipId, uint8_t flap, uint32_t blankMs, uint32_t ms) {
  gTest.startModule(chipId, flap, blankMs, ms, millis());
}

void testRow(const sf::RowTestRequest& r) {
  const uint32_t now = millis();
  const uint8_t width = gEngine.width();
  switch (r.pattern) {
    case sf::RowTest::AllFlaps: gTest.startAllFlaps(width, r.seconds * 1000, now); break;
    case sf::RowTest::SameFlap: gTest.startSameFlap(width, r.flap, r.seconds * 1000, now); break;
    case sf::RowTest::Positions: gTest.startPositions(width, r.seconds * 1000, now); break;
    case sf::RowTest::None: gTest.stop(); break;
  }
}

void stopTest() { gTest.stop(); }

const sf::FlapTest& flapTest() { return gTest; }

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
