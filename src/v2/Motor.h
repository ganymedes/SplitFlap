#pragma once

// The flap motor: a 28BYJ-48 stepper on a ULN2003, stepped by a timer
// interrupt, and the hall sensor that marks one point of each turn.
//
// Positions are counted in steps since the magnet passed the sensor (the
// "edge"). Flap 0 (blank) sits `zeroOffset` steps after the edge, and the
// other flaps follow at stepsPerRev / 45 steps each. The motor only turns
// forward.
//
// Safety: if the magnet doesn't come within 1 1/8 turns, or the motor passes
// the magnet without reaching its target, it stops. It then finds the magnet
// once more and tries again; if that fails too, it stays "stalled" until
// calibrate() is called.

#include <stdint.h>

#include "Console.h"
#include "ModuleConfig.h"
#include "Protocol.h"

namespace motor {

struct Status {
  sf::MotorState state;
  uint8_t flap;           // shown now, sf::kUnknownFlap while moving or unknown
  uint8_t targetFlap;     // last flap asked for, sf::kUnknownFlap if none yet
  bool homed;             // the position is known
  int32_t position;       // steps since the magnet, -1 if not homed
  bool hallActive;        // the magnet is at the sensor, as the motor last saw it
  uint16_t stepsPerRev;   // in use
  bool stepsMeasured;     // stepsPerRev was measured (else the nominal value)
  uint8_t stalls;         // since boot, stops at 255
};

// Sets up the pins and the timer. Doesn't move.
void begin(const sf::ModuleConfig& config);

// Call from loop(). Handles the end of moves, retries and measurements and
// reports them on `log`.
void update(sf::Out& log);

// Turns to a flap (0-44). Returns false if the flap is out of range or the
// motor is stalled (the flap is remembered and shown after calibrate()).
bool showFlap(uint8_t flap);

// Finds the magnet again (about one turn), then shows the last flap asked for
// (flap 0 if none). Also clears a stall.
void calibrate();

// Turns `steps` steps forward. Only when standing still with a known position.
bool jog(uint16_t steps);

// While standing still with a known position: makes the current position flap
// 0 and returns the new zero offset; -1 if not possible.
int32_t zeroHere();

void setZeroOffset(uint16_t steps);  // moves to the flap again with the new offset
void setRpm(uint8_t rpm);
void setDriveMode(sf::DriveMode mode);

Status status();

// The hall sensor right now (true = magnet at the sensor).
bool hallNow();

}  // namespace motor
