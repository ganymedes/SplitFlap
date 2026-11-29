#include "Motor.h"

#include <Arduino.h>

#include "Board.h"
#include "FlapSet.h"

namespace motor {

namespace {

// ---- Interrupt side ----

constexpr uint32_t kA = 1u << board::kMotorIn1;
constexpr uint32_t kB = 1u << board::kMotorIn4;
constexpr uint32_t kC = 1u << board::kMotorIn3;
constexpr uint32_t kD = 1u << board::kMotorIn2;
constexpr uint32_t kAllCoils = kA | kB | kC | kD;
static_assert(board::kMotorIn1 < 16 && board::kMotorIn2 < 16 && board::kMotorIn3 < 16 &&
                  board::kMotorIn4 < 16,
              "GPOS/GPOC only reach GPIO0-15");

// Coils per step, in turning order
constexpr uint32_t kWave[4] = {kA, kB, kC, kD};
constexpr uint32_t kFull[4] = {kA | kB, kB | kC, kC | kD, kD | kA};

constexpr uint8_t kHallDebounceSteps = 4;  // the sensor must agree this many steps in a row
constexpr uint8_t kHoldTicks = 10;         // keep the coils on this many ticks after arriving

struct IsrState {
  volatile uint32_t on[4];   // coils to switch on per step
  volatile uint32_t off[4];  // coils to switch off per step
  volatile uint8_t phase;
  volatile bool timerOn;
  volatile bool moving;
  volatile bool homed;         // sinceEdge is a real position
  volatile int32_t sinceEdge;  // steps since the last edge (or since homing started)
  volatile int32_t target;     // stop when sinceEdge reaches this (only once homed)
  volatile int32_t stallLimit;
  volatile uint8_t edgesLeft;  // edges this move may pass
  volatile uint8_t hold;
  volatile bool hallActive;  // debounced
  volatile uint8_t hallCount;
  // Events for update()
  volatile bool arrived;
  volatile bool stalled;  // no edge within stallLimit steps
  volatile bool lost;     // passed an edge more than allowed: target missed
  volatile int32_t measured;  // steps of the last complete turn, 0 if none
};

IsrState s;

void IRAM_ATTR stopIsr() {
  s.moving = false;
  s.hold = 0;
  GPOC = kAllCoils;
}

void IRAM_ATTR onTimer(void*, void*) {
  // As the core's timer1 handler: acknowledge the interrupt
  if ((T1C & ((1 << TCAR) | (1 << TCIT))) == 0) TEIE &= ~TEIE1;
  T1I = 0;

  if (!s.moving) {
    if (s.hold) {
      s.hold--;
      return;
    }
    GPOC = kAllCoils;  // coils off, so the motor stays cool
    T1C = 0;           // timer off
    s.timerOn = false;
    return;
  }

  if (s.homed && s.sinceEdge == s.target) {
    s.moving = false;
    s.hold = kHoldTicks;
    s.arrived = true;
    return;
  }

  const uint8_t ph = (s.phase + 1) & 3;
  s.phase = ph;
  GPOC = s.off[ph];
  GPOS = s.on[ph];
  s.sinceEdge++;

  const bool raw = !(GP16I & 1);  // active low
  if (raw != s.hallActive) {
    if (++s.hallCount >= kHallDebounceSteps) {
      s.hallActive = raw;
      s.hallCount = 0;
      if (raw) {  // the magnet arrived: this is the edge
        if (s.homed) s.measured = s.sinceEdge;
        s.sinceEdge = 0;
        s.homed = true;
        if (s.edgesLeft == 0) {
          stopIsr();
          s.lost = true;
          return;
        }
        s.edgesLeft--;
      }
    }
  } else {
    s.hallCount = 0;
  }

  if (s.sinceEdge > s.stallLimit) {
    stopIsr();
    s.homed = false;
    s.stalled = true;
  }
}

// ---- Main side ----

enum class MoveKind : uint8_t { Flap, Jog };

uint16_t gStepsPerRev = board::kNominalStepsPerRev;
bool gStepsMeasured = false;
uint16_t gZeroOffset = 0;
uint8_t gRpm = sf::kDefaultRpm;
uint8_t gTargetFlap = sf::kUnknownFlap;  // last asked for
uint8_t gMoveFlap = sf::kUnknownFlap;    // flap of the move in progress
uint8_t gShownFlap = sf::kUnknownFlap;
MoveKind gMoveKind = MoveKind::Flap;
bool gStalled = false;
bool gRetried = false;
uint8_t gStalls = 0;

uint32_t timerTicks() {
  // Timer at 80 MHz / 16 = 5 MHz
  return 300000000u / (static_cast<uint32_t>(gRpm) * gStepsPerRev);
}

int32_t stepsForFlap(uint8_t flap) {
  const int32_t spr = gStepsPerRev;
  int32_t steps = (gZeroOffset + (static_cast<int32_t>(flap) * spr + sf::kFlapCount / 2) / sf::kFlapCount) % spr;
  // The edge resets the count; keep clear of the last steps of a turn, which
  // a slightly short turn would skip.
  if (steps > spr - 3) steps = spr - 3;
  return steps;
}

void startMove(int32_t target, bool rehome) {
  noInterrupts();
  if (rehome) {
    s.homed = false;
    s.sinceEdge = 0;
  }
  s.target = target;
  s.edgesLeft = 1;
  s.hold = 0;
  s.arrived = s.stalled = s.lost = false;
  s.moving = true;
  const bool start = !s.timerOn;
  s.timerOn = true;
  interrupts();
  if (start) {
    timer1_enable(TIM_DIV16, TIM_EDGE, TIM_LOOP);
    timer1_write(timerTicks());
  }
}

void moveToFlap(uint8_t flap, bool rehome) {
  gMoveKind = MoveKind::Flap;
  gMoveFlap = flap;
  gShownFlap = sf::kUnknownFlap;
  startMove(stepsForFlap(flap), rehome);
}

void applyDriveMode(sf::DriveMode mode) {
  const uint32_t* table = mode == sf::DriveMode::Full ? kFull : kWave;
  noInterrupts();
  for (int i = 0; i < 4; i++) {
    s.on[i] = table[i];
    s.off[i] = kAllCoils & ~table[i];
  }
  interrupts();
}

}  // namespace

void begin(const sf::ModuleConfig& config) {
  for (uint8_t pin : {board::kMotorIn1, board::kMotorIn2, board::kMotorIn3, board::kMotorIn4}) {
    pinMode(pin, OUTPUT);
    digitalWrite(pin, LOW);
  }
  pinMode(board::kHall, INPUT);  // D0 has no internal pull-up; the PCB fix adds 10 kΩ

  gZeroOffset = config.zeroOffset;
  gRpm = config.rpm;
  applyDriveMode(config.driveMode);

  s.phase = 0;
  s.timerOn = false;
  s.moving = false;
  s.homed = false;
  s.sinceEdge = 0;
  s.stallLimit = gStepsPerRev + gStepsPerRev / 8;
  s.hallActive = hallNow();  // a magnet at the sensor now is not an edge
  s.hallCount = 0;
  s.measured = 0;

  timer1_disable();
  // Our own handler instead of timer1_attachInterrupt(): the core's handler
  // blocks all interrupts while it runs.
  ETS_FRC_TIMER1_INTR_ATTACH(onTimer, NULL);
  ETS_FRC1_INTR_ENABLE();
}

void update(sf::Out& log) {
  noInterrupts();
  const bool arrived = s.arrived;
  const bool stalled = s.stalled;
  const bool lost = s.lost;
  const int32_t measured = s.measured;
  s.arrived = s.stalled = s.lost = false;
  s.measured = 0;
  interrupts();

  if (measured) {
    const int32_t nominal = board::kNominalStepsPerRev;
    if (measured > nominal - nominal / 32 && measured < nominal + nominal / 32) {
      if (!gStepsMeasured || measured != gStepsPerRev) {
        gStepsPerRev = static_cast<uint16_t>(measured);
        s.stallLimit = gStepsPerRev + gStepsPerRev / 8;
        if (s.timerOn) timer1_write(timerTicks());
        log.printf("Motor: %d steps per turn (measured)\n", static_cast<int>(measured));
      }
      gStepsMeasured = true;
    } else {
      log.printf("Motor: ignored a turn of %d steps (expected about %d)\n", static_cast<int>(measured),
                 static_cast<int>(nominal));
    }
  }

  if (arrived) {
    gRetried = false;
    if (gMoveKind == MoveKind::Flap) gShownFlap = gMoveFlap;
  }

  if (stalled || lost) {
    if (gStalls < 255) gStalls++;
    const char* why = stalled ? "the magnet didn't come" : "missed the flap";
    if (!gRetried && gMoveKind == MoveKind::Flap) {
      gRetried = true;
      log.printf("Motor: %s, finding the magnet again\n", why);
      moveToFlap(gMoveFlap, true);
    } else {
      gStalled = true;
      gShownFlap = sf::kUnknownFlap;
      log.printf("Motor: %s, stopped. Check the motor and the hall sensor, then calibrate.\n", why);
    }
  }
}

bool showFlap(uint8_t flap) {
  if (flap >= sf::kFlapCount) return false;
  gTargetFlap = flap;
  if (gStalled) return false;
  if (!s.moving && s.homed && gShownFlap == flap) return true;
  moveToFlap(flap, false);
  return true;
}

void calibrate() {
  gStalled = false;
  gRetried = false;
  if (gTargetFlap == sf::kUnknownFlap) gTargetFlap = 0;
  moveToFlap(gTargetFlap, true);
}

bool jog(uint16_t steps) {
  if (gStalled || s.moving || !s.homed || steps == 0 || steps >= gStepsPerRev) return false;
  gMoveKind = MoveKind::Jog;
  gShownFlap = sf::kUnknownFlap;
  startMove((s.sinceEdge + steps) % gStepsPerRev, false);
  return true;
}

int32_t zeroHere() {
  if (gStalled || s.moving || !s.homed) return -1;
  gZeroOffset = static_cast<uint16_t>(s.sinceEdge);
  gTargetFlap = 0;
  gShownFlap = 0;
  return gZeroOffset;
}

void setZeroOffset(uint16_t steps) {
  gZeroOffset = steps;
  if (!gStalled && gTargetFlap != sf::kUnknownFlap) moveToFlap(gTargetFlap, false);
}

void setRpm(uint8_t rpm) {
  if (rpm < 1 || rpm > sf::kMaxRpm) return;
  gRpm = rpm;
  if (s.timerOn) timer1_write(timerTicks());
}

void setDriveMode(sf::DriveMode mode) { applyDriveMode(mode); }

Status status() {
  Status st;
  noInterrupts();
  const bool moving = s.moving;
  const bool homed = s.homed;
  const int32_t sinceEdge = s.sinceEdge;
  const bool hall = s.hallActive;
  interrupts();

  if (gStalled) {
    st.state = sf::MotorState::Stalled;
  } else if (moving) {
    st.state = homed ? sf::MotorState::Moving : sf::MotorState::Homing;
  } else {
    st.state = sf::MotorState::Idle;
  }
  st.flap = gShownFlap;
  st.targetFlap = gTargetFlap;
  st.homed = homed;
  st.position = homed ? sinceEdge : -1;
  st.hallActive = hall;
  st.stepsPerRev = gStepsPerRev;
  st.stepsMeasured = gStepsMeasured;
  st.stalls = gStalls;
  return st;
}

bool hallNow() { return digitalRead(board::kHall) == LOW; }

}  // namespace motor
