#include "SelfUpdate.h"

#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <ESP8266httpUpdate.h>

#include "BuildInfo.h"
#include "ConfigStore.h"
#include "ModuleBus.h"
#include "Motor.h"

namespace selfupdate {

namespace {

enum class Step : uint8_t { Idle, WaitForMotor, Connecting };

// While it downloads and writes its flash, loop() can't prepare I2C replies,
// and a read would make the module hold the clock line, which stops the
// whole bus. So it moves to an address nobody reads (the scan stops at 0x77).
constexpr uint8_t kOffBusAddress = 0x7F;
constexpr uint32_t kMotorWaitMs = 30000;
constexpr uint32_t kConnectMs = 20000;

Step gStep = Step::Idle;
uint32_t gSince = 0;
uint8_t gFlags = 0;
sf::UpdateOffer gOffer;

void wifiOff() {
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
}

void fail(uint8_t flag) {
  wifiOff();
  gStep = Step::Idle;
  gFlags = flag;
}

void download(sf::Out& log) {
  const String url = "http://" + WiFi.gatewayIP().toString() + "/firmware.bin";
  log.printf("Update: downloading %s\n", url.c_str());
  WiFiClient client;
  ESPhttpUpdate.rebootOnUpdate(false);
  bus::setAddress(kOffBusAddress);
  const HTTPUpdateResult r = ESPhttpUpdate.update(client, url);
  if (r == HTTP_UPDATE_OK) {
    log.println("Update: done, restarting");
    wifiOff();
    Serial.flush();
    ESP.restart();
    return;
  }
  bus::setAddress(config::current().address);
  log.printf("Update: failed (%s)\n", ESPhttpUpdate.getLastErrorString().c_str());
  fail(sf::kFlagUpdateFailed);
}

}  // namespace

void start(const sf::UpdateOffer& offer, sf::Out& log) {
  if (gStep != Step::Idle) return;  // the master sent it again
  if (offer.buildId == build::id) {
    log.println("Update: offered the build this module runs already");
    return;
  }
  gOffer = offer;
  gStep = Step::WaitForMotor;
  gSince = millis();
  gFlags = sf::kFlagUpdating;
  log.printf("Update: the master offers build %08X\n", static_cast<unsigned>(offer.buildId));
}

void update(sf::Out& log) {
  switch (gStep) {
    case Step::Idle:
      return;

    case Step::WaitForMotor: {
      const sf::MotorState state = motor::status().state;
      if (state == sf::MotorState::Moving || state == sf::MotorState::Homing) {
        if (millis() - gSince > kMotorWaitMs) {
          log.println("Update: the motor didn't stop, update cancelled");
          fail(sf::kFlagUpdateFailed);
        }
        return;
      }
      const std::string name = sf::updateNetworkName(gOffer.networkId);
      log.printf("Update: joining the WiFi %s\n", name.c_str());
      WiFi.persistent(false);  // don't save this WiFi
      WiFi.mode(WIFI_STA);
      WiFi.begin(name.c_str(), gOffer.password, gOffer.channel);
      gStep = Step::Connecting;
      gSince = millis();
      return;
    }

    case Step::Connecting:
      if (WiFi.status() == WL_CONNECTED) {
        download(log);
      } else if (millis() - gSince > kConnectMs) {
        log.println("Update: couldn't join the master's WiFi");
        fail(sf::kFlagUpdateNoWifi);
      }
      return;
  }
}

bool active() { return gStep != Step::Idle; }

uint8_t flags() { return gFlags; }

}  // namespace selfupdate
