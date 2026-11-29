#include "ModuleCommands.h"

#include <Arduino.h>
#include <string.h>

#include "BuildInfo.h"
#include "ConfigStore.h"
#include "FlapSet.h"
#include "Module.h"
#include "Motor.h"

namespace {

const char* flapText(uint8_t flap) {
  if (flap == sf::kUnknownFlap) return "?";
  const char* label = sf::flapLabel(flap, sf::FlapSetVariant::Umlauts);
  return label ? label : "?";
}

bool isWord(const char* a, const char* b) { return strcmp(a, b) == 0; }

}  // namespace

void printModuleStatus(sf::Out& out, bool withBuild) {
  const sf::ModuleConfig& cfg = config::current();
  const motor::Status m = motor::status();

  if (withBuild) out.printf("SplitFlap firmware rewrite, build %08X (%s, %s)\n", build::id, build::git, build::time);
  out.printf("Chip ID %06X, role %s, ", ESP.getChipId(), cfg.role == sf::Role::Master ? "master" : "module");
  if (cfg.position == sf::kNoPosition) {
    out.print("no position, ");
  } else {
    out.printf("position %u, ", cfg.position);
  }
  out.printf("I2C address 0x%02X\n", cfg.address);

  out.printf("Motor: %s, ", sf::motorStateName(m.state));
  if (m.flap != sf::kUnknownFlap) {
    out.printf("shows flap %u \"%s\"", m.flap, flapText(m.flap));
  } else {
    out.print("flap unknown");
  }
  if (m.targetFlap != sf::kUnknownFlap && m.targetFlap != m.flap) {
    out.printf(", target %u \"%s\"", m.targetFlap, flapText(m.targetFlap));
  }
  out.println();

  if (m.homed) {
    out.printf("Position %ld steps after the magnet, ", static_cast<long>(m.position));
  } else {
    out.print("Position unknown, ");
  }
  out.printf("%u steps per turn (%s)\n", m.stepsPerRev, m.stepsMeasured ? "measured" : "nominal");
  out.printf("Zero offset %u steps, speed %u rpm, drive %s\n", cfg.zeroOffset, cfg.rpm,
             cfg.driveMode == sf::DriveMode::Full ? "full (two coils)" : "wave (one coil)");
  out.printf("Hall sensor: %s\n", motor::hallNow() ? "magnet" : "no magnet");
  out.printf("Uptime %lu s, stalls %u, rejected I2C messages %u\n",
             static_cast<unsigned long>(millis() / 1000), m.stalls, module::status().badFrames);
}

void addModuleCommands(sf::Console& console) {
  console.add({"status", "", "Show the module's state and settings", 0, 0, false,
               [](const sf::Args&, sf::Out& out) {
                 printModuleStatus(out);
                 return true;
               }});

  console.add({"flap", "<0-44>", "Turn to a flap by number (0 = blank)", 1, 1, false,
               [](const sf::Args& a, sf::Out& out) {
                 uint32_t flap;
                 if (!a.getUint(0, 0, sf::kFlapCount - 1, flap)) {
                   out.println("The flap number must be 0-44");
                   return false;
                 }
                 if (!module::showFlap(static_cast<uint8_t>(flap))) {
                   out.println("The motor is stalled: calibrate first");
                   return false;
                 }
                 return true;
               }});

  console.add({"show", "<character>", "Turn to the flap of a character (umlaut flap set)", 1, 1, false,
               [](const sf::Args& a, sf::Out& out) {
                 std::vector<uint8_t> flaps =
                     sf::textToFlaps(a[0], strlen(a[0]), sf::FlapSetVariant::Umlauts, 1);
                 uint8_t flap = flaps.empty() || flaps[0] == sf::kLineBreak ? sf::kBlankFlap : flaps[0];
                 if (!module::showFlap(flap)) {
                   out.println("The motor is stalled: calibrate first");
                   return false;
                 }
                 out.printf("Flap %u \"%s\"\n", flap, flapText(flap));
                 return true;
               }});

  console.add({"calibrate", "", "Find the magnet again, then show the last flap again", 0, 0, false,
               [](const sf::Args&, sf::Out&) {
                 module::calibrate();
                 return true;
               }});

  console.add({"jog", "<steps 1-2000>", "Turn a few steps forward (to set the zero offset)", 1, 1, false,
               [](const sf::Args& a, sf::Out& out) {
                 uint32_t steps;
                 if (!a.getUint(0, 1, 2000, steps)) {
                   out.println("Steps must be 1-2000");
                   return false;
                 }
                 if (!motor::jog(static_cast<uint16_t>(steps))) {
                   out.println("Only while standing still after the magnet was found (calibrate first)");
                   return false;
                 }
                 return true;
               }});

  console.add({"zero", "[<steps 0-4095> | here]",
               "Show or set the zero offset; \"here\": the flap shown now is the blank one", 0, 1, false,
               [](const sf::Args& a, sf::Out& out) {
                 if (a.count() == 0) {
                   out.printf("Zero offset %u steps\n", config::current().zeroOffset);
                   return true;
                 }
                 if (isWord(a[0], "here")) {
                   int32_t offset = motor::zeroHere();
                   if (offset < 0) {
                     out.println("Only while standing still after the magnet was found (calibrate first)");
                     return false;
                   }
                   config::current().zeroOffset = static_cast<uint16_t>(offset);
                   config::save();
                   out.printf("Zero offset %ld steps, saved\n", static_cast<long>(offset));
                   return true;
                 }
                 uint32_t steps;
                 if (!a.getUint(0, 0, sf::kMaxZeroOffset, steps)) {
                   out.println("Use a number 0-4095, or \"here\"");
                   return false;
                 }
                 module::setZeroOffset(static_cast<uint16_t>(steps));
                 out.printf("Zero offset %lu steps, saved\n", static_cast<unsigned long>(steps));
                 return true;
               }});

  console.add({"speed", "<rpm 1-30>", "Set the motor speed (saved)", 1, 1, false,
               [](const sf::Args& a, sf::Out& out) {
                 uint32_t rpm;
                 if (!a.getUint(0, 1, sf::kMaxRpm, rpm)) {
                   out.println("The speed must be 1-30 rpm");
                   return false;
                 }
                 module::setSpeed(static_cast<uint8_t>(rpm));
                 return true;
               }});

  console.add({"drive", "<wave|full>", "One coil at a time (wave) or two (full: more torque) (saved)", 1, 1,
               false, [](const sf::Args& a, sf::Out& out) {
                 if (isWord(a[0], "wave")) return module::setDriveMode(sf::DriveMode::Wave);
                 if (isWord(a[0], "full")) return module::setDriveMode(sf::DriveMode::Full);
                 out.println("Use wave or full");
                 return false;
               }});

  console.add({"address", "<8-119>", "Set the I2C address (saved)", 1, 1, false,
               [](const sf::Args& a, sf::Out& out) {
                 uint32_t addr;
                 if (!a.getUint(0, sf::kI2cAddressMin, sf::kI2cAddressMax, addr)) {
                   out.println("The address must be 8-119 (0x08-0x77)");
                   return false;
                 }
                 module::setAddress(static_cast<uint8_t>(addr));
                 out.printf("I2C address 0x%02X, saved\n", static_cast<unsigned>(addr));
                 return true;
               }});

  console.add({"position", "<0-111|none>", "Set the place in the row, 0 = leftmost (saved)", 1, 1, false,
               [](const sf::Args& a, sf::Out& out) {
                 if (isWord(a[0], "none")) return module::setPosition(sf::kNoPosition);
                 uint32_t pos;
                 if (!a.getUint(0, 0, sf::kMaxPosition, pos)) {
                   out.println("Use a number 0-111, or none");
                   return false;
                 }
                 return module::setPosition(static_cast<uint8_t>(pos));
               }});

  console.add({"role", "<module|master>", "Make this board a module or the master (saved, reboots)", 1, 1,
               false, [](const sf::Args& a, sf::Out& out) {
                 if (isWord(a[0], "module")) return module::setRole(sf::Role::Module);
                 if (isWord(a[0], "master")) return module::setRole(sf::Role::Master);
                 out.println("Use module or master");
                 return false;
               }});

  console.add({"reboot", "", "Restart the board", 0, 0, false, [](const sf::Args&, sf::Out&) {
                 module::rebootSoon();
                 return true;
               }});

  console.add({"factory-reset", "yes", "Erase all settings (address, position, zero offset, ...) and restart",
               1, 1, false, [](const sf::Args& a, sf::Out& out) {
                 if (!isWord(a[0], "yes")) {
                   out.println("Type: factory-reset yes");
                   return false;
                 }
                 out.println("Erasing the settings and restarting");
                 module::factoryReset();
                 return true;
               }});
}
