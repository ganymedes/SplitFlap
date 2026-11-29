// SplitFlap firmware rewrite. Work in progress, see README ("Firmware rewrite").
//
// Every board runs this firmware. Its role (module or master) is saved in
// EEPROM. Every board drives its own motor and has a serial console. A module
// listens on the I2C bus; the master runs WiFi, the web page and the API (it
// drives the other modules from phase 3 on).

#include <Arduino.h>

#include "Board.h"
#include "BuildInfo.h"
#include "ConfigStore.h"
#include "Console.h"
#include "Led.h"
#include "Master.h"
#include "MasterCommands.h"
#include "Module.h"
#include "ModuleCommands.h"
#include "Motor.h"
#include "Network.h"
#include "PrintOut.h"
#include "ResetCounter.h"

namespace {

constexpr uint8_t kPressesForWifiReset = 3;
constexpr uint8_t kPressesForMaster = 6;

PrintOut gSerial(Serial);
sf::Console gConsole;
sf::LineReader gLineReader;

}  // namespace

void setup() {
  // Motor pins low first: D8 must be low for the next boot, and the coils off.
  for (uint8_t pin : {board::kMotorIn1, board::kMotorIn2, board::kMotorIn3, board::kMotorIn4}) {
    pinMode(pin, OUTPUT);
    digitalWrite(pin, LOW);
  }
  led::begin();

  const uint8_t presses = reset_counter::countBoot();

  Serial.begin(115200);
  Serial.println();
  Serial.println();
  gSerial.printf("SplitFlap firmware rewrite, build %08X (%s, %s)\n", build::id, build::git, build::time);

  const sf::ConfigStatus configStatus = config::load();
  sf::ModuleConfig& cfg = config::current();
  if (configStatus != sf::ConfigStatus::Ok) {
    gSerial.printf("Settings: %s, using the defaults\n", sf::configStatusName(configStatus));
  }

  if (presses > 1) gSerial.printf("Reset button pressed %u times in a row\n", presses);
  if (presses >= kPressesForMaster && cfg.role != sf::Role::Master) {
    cfg.role = sf::Role::Master;
    config::save();
    gSerial.println("This board is now the master");
  }

  module::begin(gSerial);
  addModuleCommands(gConsole);
  gConsole.setMaster(module::isMaster());

  gSerial.println();
  printModuleStatus(gSerial, false);  // the build line is already printed

  if (module::isMaster()) {
    if (presses >= kPressesForWifiReset) {
      gSerial.println("Forgetting the WiFi (reset button pressed 3 or more times)");
      network::forgetWifi();
    }
    addMasterCommands(gConsole);
    master::begin(gSerial, gConsole);
  }
  gSerial.println("Type help for the commands.");
}

void loop() {
  while (Serial.available()) {
    if (gLineReader.feed(static_cast<char>(Serial.read()))) {
      if (gLineReader.overflowed()) {
        gSerial.printf("Line too long (at most %u characters)\n", static_cast<unsigned>(sf::kMaxLineLength));
      } else {
        gConsole.execute(gLineReader.line(), gSerial);
      }
    }
  }

  module::update(gSerial);
  if (module::isMaster()) master::update(gSerial);
  reset_counter::update();

  const bool stalled = motor::status().state == sf::MotorState::Stalled;
  led::update(sf::ledPatternFor(stalled, module::isMaster() && !network::connected()));
}
