#pragma once

// Pins of the module PCB (Wemos D1 Mini) and hardware constants.

#include <Arduino.h>

namespace board {

// ULN2003 inputs. Wave drive turns the motor the right way with the coil
// order IN1, IN4, IN3, IN2 (as the old firmware and tools/motor_test).
constexpr uint8_t kMotorIn1 = D5;  // GPIO14
constexpr uint8_t kMotorIn2 = D6;  // GPIO12
constexpr uint8_t kMotorIn3 = D7;  // GPIO13
constexpr uint8_t kMotorIn4 = D8;  // GPIO15, must be low at boot (the ULN2003 input is)

// Hall sensor (KY-003): low while the magnet is at it. The PCB wires it to D3,
// which is cut and bridged to D0 (README, Building Notes); D0 has a 10 kΩ pull-up.
constexpr uint8_t kHall = D0;  // GPIO16

constexpr uint8_t kSda = D2;  // GPIO4
constexpr uint8_t kScl = D1;  // GPIO5

constexpr uint8_t kLed = D4;  // GPIO2, onboard LED, lights when low

// 28BYJ-48: 32 steps x 63.68 gear ratio = about 2038 full steps per turn.
// The firmware measures the real value between two passes of the magnet.
constexpr uint16_t kNominalStepsPerRev = 2038;

// Hz. The old firmware uses 25 kHz, but there a byte takes about 0.55 ms
// (measured), so a module's 10 ms limit for a message (Protocol.h) leaves
// room for 16 bytes at most with the address. At 40 kHz a byte takes 0.33 ms.
constexpr uint32_t kI2cClock = 40000;

}  // namespace board
