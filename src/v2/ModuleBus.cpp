#include "ModuleBus.h"

#include <Arduino.h>
#include <Wire.h>
#include <string.h>
#include <twi.h>

#include "Board.h"
#include "ConfigStore.h"
#include "FlapSet.h"
#include "Module.h"
#include "Protocol.h"
#include "SelfUpdate.h"

namespace bus {

namespace {

// The Wire callbacks run between passes of loop(), not as interrupts. They
// only copy data; update() does the work.
constexpr uint8_t kQueueSize = 4;

struct Frame {
  uint8_t len;
  uint8_t data[sf::kMaxFrameSize];
};

Frame gQueue[kQueueSize];
volatile uint8_t gHead = 0;
volatile uint8_t gTail = 0;
volatile uint8_t gDropped = 0;  // didn't fit the queue
uint8_t gBadFrames = 0;
// Both replies, ready for onRequest(); refreshed every kRefreshMs.
uint8_t gStatus[sf::kReplySize];
uint8_t gInfo[sf::kReplySize];
bool gSendInfo = false;  // the info changed: send it on the next read
uint8_t gReads = 0;
uint32_t gLastRefresh = 0;
constexpr uint32_t kRefreshMs = 20;
constexpr uint8_t kInfoEvery = 4;  // every 4th read gets the info reply

void onReceive(size_t n) {
  const uint8_t next = (gHead + 1) % kQueueSize;
  if (n > sf::kMaxFrameSize || next == gTail) {
    while (Wire.available()) Wire.read();
    if (gDropped < 255) gDropped++;
    return;
  }
  Frame& f = gQueue[gHead];
  f.len = 0;
  while (Wire.available() && f.len < sf::kMaxFrameSize) f.data[f.len++] = static_cast<uint8_t>(Wire.read());
  gHead = next;
}

void onRequest() {
  const bool info = gSendInfo || ++gReads % kInfoEvery == 0;
  gSendInfo = false;
  Wire.write(info ? gInfo : gStatus, sf::kReplySize);
}

void refreshStatus() {
  const sf::ModuleStatus st = module::status();
  sf::encodeStatus(st, gStatus, sizeof(gStatus));
  uint8_t info[sf::kReplySize];
  sf::encodeInfo(st, info, sizeof(info));
  if (memcmp(info, gInfo, sizeof(info)) != 0) {
    memcpy(gInfo, info, sizeof(info));
    gSendInfo = true;
  }
  gLastRefresh = millis();
}

void countBad() {
  if (gBadFrames < 255) gBadFrames++;
}

void run(sf::BusCommand cmd, const uint8_t* p, size_t n, sf::Out& log) {
  const sf::ModuleConfig& cfg = config::current();
  const uint32_t chipId = ESP.getChipId();

  switch (cmd) {
    case sf::BusCommand::ShowFlap:
      if (p[0] >= sf::kFlapCount) {
        countBad();
      } else {
        module::showFlap(p[0]);
      }
      break;

    case sf::BusCommand::ShowFlaps: {
      uint8_t flap;
      if (cfg.position != sf::kNoPosition && sf::flapForPosition(p, n, cfg.position, flap)) {
        if (flap >= sf::kFlapCount) {
          countBad();
        } else {
          module::showFlap(flap);
        }
      }
      break;
    }

    case sf::BusCommand::Calibrate:
      log.println("I2C: calibrate");
      module::calibrate();
      break;

    case sf::BusCommand::SetZeroOffset:
      if (!module::setZeroOffset(sf::getU16(p))) countBad();
      log.printf("I2C: zero offset %u\n", cfg.zeroOffset);
      break;

    case sf::BusCommand::SetSpeed:
      if (!module::setSpeed(p[0])) countBad();
      log.printf("I2C: speed %u rpm\n", cfg.rpm);
      break;

    case sf::BusCommand::SetDriveMode:
      if (!module::setDriveMode(static_cast<sf::DriveMode>(p[0]))) countBad();
      break;

    case sf::BusCommand::Assign:
      if (sf::getU32(p) == chipId) {
        bool ok = module::setPosition(p[4]);
        if (ok && p[5] == sf::kNoAddress) {
          module::pickNewAddress();
        } else if (ok) {
          ok = module::setAddress(p[5]);
        }
        if (!ok) {
          countBad();
        } else if (cfg.position == sf::kNoPosition) {
          log.printf("I2C: no position now, address 0x%02X\n", cfg.address);
        } else {
          log.printf("I2C: now position %u, address 0x%02X\n", cfg.position, cfg.address);
        }
      }
      break;

    case sf::BusCommand::PickNewAddress:
      if (cfg.position == sf::kNoPosition && cfg.address == p[0]) {
        module::pickNewAddress();
        log.printf("I2C: another module has this address, moved to 0x%02X\n", cfg.address);
      }
      break;

    case sf::BusCommand::Reboot:
      log.println("I2C: reboot");
      module::rebootSoon();
      break;

    case sf::BusCommand::FactoryReset:
      if (sf::getU32(p) == chipId) {
        log.println("I2C: factory reset");
        module::factoryReset();
      }
      break;

    case sf::BusCommand::Jog:
      if (!module::jog(sf::getU16(p))) log.println("I2C: jog refused (only while standing still after homing)");
      break;

    case sf::BusCommand::ZeroHere: {
      const int32_t offset = module::zeroHere();
      if (offset < 0) {
        log.println("I2C: zero here refused (only while standing still after homing)");
      } else {
        log.printf("I2C: zero offset %ld (here)\n", static_cast<long>(offset));
      }
      break;
    }

    case sf::BusCommand::UpdateFirmware: {
      sf::UpdateOffer offer;
      if (sf::decodeUpdateOffer(p, n, offer)) {
        selfupdate::start(offer, log);
      } else {
        countBad();
      }
      break;
    }

    case sf::BusCommand::Unplace:
      if (cfg.address == p[0]) {
        module::setPosition(sf::kNoPosition);
        module::pickNewAddress();
        log.printf("I2C: another placed module has this address; forgot the position, moved to 0x%02X\n",
                   cfg.address);
      }
      break;
  }
}

}  // namespace

void begin(uint8_t address) {
  refreshStatus();
  Wire.begin(board::kSda, board::kScl, address);
  // The internal pull-ups are too weak for the bus; the master board has 4.7 kΩ.
  pinMode(board::kSda, INPUT);
  pinMode(board::kScl, INPUT);
  Wire.setClock(board::kI2cClock);
  Wire.onReceive(onReceive);
  Wire.onRequest(onRequest);
}

void setAddress(uint8_t address) { twi_setAddress(address); }

void update(sf::Out& log) {
  while (gTail != gHead) {
    Frame& f = gQueue[gTail];
    sf::BusCommand cmd;
    const uint8_t* payload;
    size_t len;
    if (sf::decodeCommand(f.data, f.len, cmd, payload, len)) {
      run(cmd, payload, len, log);
    } else {
      countBad();
    }
    gTail = (gTail + 1) % kQueueSize;
  }

  if (gDropped) {
    noInterrupts();
    const uint8_t dropped = gDropped;
    gDropped = 0;
    interrupts();
    for (uint8_t i = 0; i < dropped; i++) countBad();
  }

  if (millis() - gLastRefresh >= kRefreshMs) refreshStatus();
}

uint8_t badFrames() { return gBadFrames; }

}  // namespace bus
