#pragma once

// What a module does, for the serial console and for the master's I2C
// commands. Changes to settings are saved to EEPROM.

#include <stdint.h>

#include "Console.h"
#include "ModuleConfig.h"
#include "Protocol.h"

namespace module {

// Starts the motor (homing to flap 0) and, for a module, the I2C slave.
// Picks a random I2C address first if the module has none.
void begin(sf::Out& log);

// Call from loop().
void update(sf::Out& log);

bool isMaster();

bool showFlap(uint8_t flap);
void calibrate();
bool jog(uint16_t steps);  // 1-2000 steps forward, only while standing still after homing
// The flap shown now becomes the blank one: saves the new zero offset and
// returns it; -1 if not standing still after homing.
int32_t zeroHere();
bool setZeroOffset(uint16_t steps);
bool setSpeed(uint8_t rpm);
bool setDriveMode(sf::DriveMode mode);
bool setAddress(uint8_t address);    // 0x08-0x77
bool setPosition(uint8_t position);  // 0-111, or sf::kNoPosition
bool setRole(sf::Role role);         // reboots
void pickNewAddress();               // random address in the temporary range
void rebootSoon();
void factoryReset();  // erases the settings and reboots

sf::ModuleStatus status();

}  // namespace module
