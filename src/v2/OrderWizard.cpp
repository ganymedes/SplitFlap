#include "OrderWizard.h"

#include <Arduino.h>

#include <algorithm>

#include "BusMaster.h"
#include "FlapSet.h"
#include "Master.h"
#include "Module.h"
#include "RowOrder.h"

namespace wizard {

namespace {

constexpr uint32_t kTimeoutMs = 10u * 60u * 1000u;

bool gActive = false;
uint32_t gStartedAt = 0;
std::vector<Entry> gEntries;

uint8_t letterFlap(char letter) {
  std::vector<uint8_t> f = sf::textToFlaps(&letter, 1, sf::FlapSetVariant::Umlauts, 1);
  return f.empty() ? sf::kBlankFlap : f[0];
}

void close() {
  gActive = false;
  master::resendLine();
}

}  // namespace

std::string start(sf::Out& log) {
  gActive = false;
  busmaster::scan(log);

  std::vector<const sf::BusModule*> mods;
  for (const sf::BusModule& m : busmaster::table().modules()) {
    if (!m.missing()) mods.push_back(&m);
  }
  if (mods.size() + 1 > sf::kMaxOrderModules) {
    return "too many modules: the wizard handles " + std::to_string(sf::kMaxOrderModules) + " at a time";
  }
  // By their old position, so a row already in order reads A, B, C, ...
  std::sort(mods.begin(), mods.end(), [](const sf::BusModule* a, const sf::BusModule* b) {
    if (a->status.position != b->status.position) return a->status.position < b->status.position;
    return a->status.chipId < b->status.chipId;
  });

  std::vector<Entry> list;
  Entry me;
  me.isMaster = true;
  me.chipId = ESP.getChipId();
  list.push_back(me);
  for (const sf::BusModule* m : mods) {
    Entry e;
    e.chipId = m->status.chipId;
    e.address = m->address;
    list.push_back(e);
  }

  for (size_t i = 0; i < list.size(); i++) {
    Entry& e = list[i];
    e.letter = sf::orderLetter(i);
    uint8_t flap = letterFlap(e.letter);
    if (e.isMaster) {
      e.shown = module::showFlap(flap);
    } else {
      const sf::BusModule* m = busmaster::table().findChip(e.chipId);
      e.shown = busmaster::send(e.address, sf::BusCommand::ShowFlap, &flap, 1) && m &&
                m->status.state != sf::MotorState::Stalled;
    }
  }

  gEntries = list;
  gActive = true;
  gStartedAt = millis();
  log.printf("Order: %u modules show a letter\n", static_cast<unsigned>(list.size()));
  return "";
}

std::string finish(const std::string& typed, sf::Out& log) {
  if (!gActive) return "start the order wizard first";
  std::vector<uint8_t> positions;
  uint8_t width = 0;
  std::string error = sf::parseOrder(typed, gEntries.size(), positions, width);
  if (!error.empty()) return error;
  if (positions[0] == sf::kNoPosition) {
    return std::string("type the master's letter ") + gEntries[0].letter +
           " too (if its flap doesn't show it, calibrate it first)";
  }

  std::string failed;
  for (size_t i = 0; i < gEntries.size(); i++) {
    const Entry& e = gEntries[i];
    const uint8_t pos = positions[i];
    if (e.isMaster) {
      module::setPosition(pos);
      continue;
    }
    uint8_t p[6];
    sf::putU32(p, e.chipId);
    p[4] = pos;
    p[5] = pos == sf::kNoPosition ? sf::kNoAddress : sf::addressForPosition(pos);
    if (!busmaster::send(e.address, sf::BusCommand::Assign, p, sizeof(p))) {
      if (!failed.empty()) failed += ", ";
      failed += e.letter;
    }
  }

  gActive = false;
  if (width != master::settings().width) {
    master::patchSettings("{\"width\":" + std::to_string(width) + "}");
  }
  delay(200);  // the modules move to their new addresses in their loop()
  busmaster::scan(log);
  close();
  log.printf("Order: saved, %u places\n", width);
  if (!failed.empty()) return "saved, but these modules didn't answer: " + failed + "; run the wizard again";
  return "";
}

void cancel() {
  if (gActive) close();
}

bool active() { return gActive; }

const std::vector<Entry>& entries() { return gEntries; }

void update(sf::Out& log) {
  if (gActive && millis() - gStartedAt >= kTimeoutMs) {
    log.println("Order: no letters typed for 10 minutes, the wizard closed");
    close();
  }
}

}  // namespace wizard
