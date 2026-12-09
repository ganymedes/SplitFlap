#include "UpdateModules.h"

#include <Arduino.h>
#include <ESP8266WiFi.h>

#include <vector>

#include "BuildInfo.h"
#include "BusMaster.h"
#include "Network.h"

namespace updates {

namespace {

sf::FirmwareUpdate gUpdate;
sf::UpdateOffer gOffer;
bool gNetworkOpen = false;
std::vector<sf::UpdateResult> gReported;  // the results already in the log
constexpr uint32_t kPauseAfterDownloadMs = 5000;

void openNetwork() {
  const std::string name = sf::updateNetworkName(gOffer.networkId);
  WiFi.persistent(false);  // don't save it: the master's own WiFi settings stay
  gNetworkOpen = WiFi.softAP(name.c_str(), gOffer.password, gOffer.channel);
  WiFi.persistent(true);
}

void closeNetwork() {
  if (!gNetworkOpen) return;
  WiFi.persistent(false);
  WiFi.softAPdisconnect(true);
  WiFi.persistent(true);
  gNetworkOpen = false;
}

void report(sf::Out& log) {
  const std::vector<sf::UpdateEntry>& e = gUpdate.entries();
  for (size_t i = 0; i < e.size() && i < gReported.size(); i++) {
    if (e[i].result == gReported[i]) continue;
    gReported[i] = e[i].result;
    const unsigned chip = static_cast<unsigned>(e[i].chipId);
    switch (e[i].result) {
      case sf::UpdateResult::Updated: log.printf("Update: module %06X updated\n", chip); break;
      case sf::UpdateResult::OldFirmware:
        log.printf("Update: module %06X didn't take the offer: its firmware is too old, flash it once over USB\n",
                   chip);
        break;
      case sf::UpdateResult::NoWifi: log.printf("Update: module %06X couldn't join the update WiFi\n", chip); break;
      case sf::UpdateResult::Failed: log.printf("Update: module %06X failed\n", chip); break;
      case sf::UpdateResult::NoAnswer: log.printf("Update: module %06X doesn't answer\n", chip); break;
      default: break;
    }
  }
}

}  // namespace

std::string start(sf::Out& log) {
  if (gUpdate.running()) return "an update is running already";
  if (!network::connected()) return "the master isn't on the WiFi";
  if (ESP.getSketchSize() == 0 || ESP.getSketchMD5().length() == 0) return "can't read the master's firmware";

  const size_t n = gUpdate.start(busmaster::table(), build::id);
  if (n == 0) return "every module that answers runs this firmware already";

  gOffer = sf::UpdateOffer();
  gOffer.buildId = build::id;
  gOffer.networkId = ESP.getChipId() & 0xFFFFFF;
  gOffer.channel = static_cast<uint8_t>(WiFi.channel());
  static const char kChars[] = "abcdefghijklmnopqrstuvwxyz0123456789";
  for (size_t i = 0; i < sf::kUpdatePasswordLength; i++) gOffer.password[i] = kChars[ESP.random() % 36];
  openNetwork();
  if (!gNetworkOpen) {
    gUpdate.stop();
    return "couldn't open the update WiFi";
  }
  gReported.assign(n, sf::UpdateResult::Waiting);
  log.printf("Update: %u module%s to build %08X, one after the other (WiFi %s)\n", static_cast<unsigned>(n),
             n == 1 ? "" : "s", static_cast<unsigned>(build::id), sf::updateNetworkName(gOffer.networkId).c_str());
  return "";
}

void stop(sf::Out& log) {
  if (!gUpdate.running()) return;
  gUpdate.stop();
  report(log);
  closeNetwork();
  log.println("Update: stopped");
}

void update(sf::Out& log) {
  if (!gUpdate.running()) {
    if (gNetworkOpen) {  // just done
      closeNetwork();
      log.printf("Update: done, %u of %u modules updated\n",
                 static_cast<unsigned>(gUpdate.count(sf::UpdateResult::Updated)),
                 static_cast<unsigned>(gUpdate.entries().size()));
    }
    return;
  }
  const uint32_t chip = gUpdate.update(busmaster::table(), millis());
  report(log);
  if (!chip) return;
  const sf::BusModule* m = busmaster::table().findChip(chip);
  if (!m) return;  // the planner gives up on it later
  uint8_t payload[sf::kUpdateOfferSize];
  sf::encodeUpdateOffer(gOffer, payload);
  busmaster::send(m->address, sf::BusCommand::UpdateFirmware, payload, sizeof(payload));
  busmaster::readSoon(m->address);
  log.printf("Update: offered the firmware to module %06X\n", static_cast<unsigned>(chip));
}

void downloading() { busmaster::pause(kPauseAfterDownloadMs); }

const sf::FirmwareUpdate& state() { return gUpdate; }

std::string networkName() { return gNetworkOpen ? sf::updateNetworkName(gOffer.networkId) : std::string(); }

}  // namespace updates
