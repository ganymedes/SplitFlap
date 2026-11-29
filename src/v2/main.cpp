// SplitFlap firmware rewrite. Work in progress, see README ("Firmware rewrite").
//
// Every board runs this firmware. Its role (module or master) is saved in
// EEPROM. So far the firmware does the module's part: the motor, the serial
// console and the I2C slave. The master's features come in later phases.

#include <Arduino.h>

#include "Board.h"
#include "BuildInfo.h"
#include "ConfigStore.h"
#include "Console.h"
#include "Module.h"
#include "ModuleCommands.h"
#include "PrintOut.h"
#include "ResetCounter.h"

namespace {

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
  printModuleStatus(gSerial);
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
  reset_counter::update();
}
