// Motor test for one SplitFlap module.
//
// Turns the motor one full turn (360°) as soon as the D1 Mini gets power,
// then switches the coils off. Press the D1 Mini's reset button to run it again.
// The D1 Mini's onboard LED is on while the motor stands still and off while
// it turns.
//
// Uses the same pins, step sequence, direction and speed as the firmware
// (include/Config.h, src/Motor.cpp): ULN2003 inputs on D5-D8, 2038 steps
// per turn, 15 RPM. The hall sensor is not used.
//
// Arduino IDE: install the ESP8266 board package and pick the board
// "LOLIN(WEMOS) D1 R2 & mini". Serial monitor: 57600 baud.
//
// Power: 12 V on 12VIN for the motor, and 5 V for the D1 Mini over USB.
// Plug in the 12 V before USB (see README, Power).
//
// Afterwards, flash the real firmware again with `pio run -t upload`.

const int PINS[4] = { D5, D6, D7, D8 };  // MOTOR_IN1..IN4
const int LED = LED_BUILTIN;             // D4, lights when LOW

// One coil on at a time, in the firmware's order (IN1, IN4, IN3, IN2).
const bool STEPS[4][4] = {
  { true,  false, false, false },
  { false, false, false, true  },
  { false, false, true,  false },
  { false, true,  false, false },
};

const int STEPS_PER_TURN = 2038;            // MOTOR_STEPS
const float DEGREES = 360.0;                // how far to turn
const int RPM = 15;                         // the firmware's default
const unsigned long US_PER_STEP = 60000000UL / RPM / STEPS_PER_TURN;  // about 1960 µs

void setCoils(int state) {
  for (int i = 0; i < 4; i++) {
    digitalWrite(PINS[i], state < 0 ? LOW : STEPS[state][i]);
  }
}

void setup() {
  for (int i = 0; i < 4; i++) {
    pinMode(PINS[i], OUTPUT);
  }
  setCoils(-1);
  pinMode(LED, OUTPUT);
  digitalWrite(LED, LOW);  // LED on: standing still

  Serial.begin(57600);
  delay(500);  // let the 12 V settle

  int steps = (int)(STEPS_PER_TURN * DEGREES / 360.0 + 0.5);
  Serial.printf("\nMotor test: %d steps (%.0f degrees)\n", steps, DEGREES);

  digitalWrite(LED, HIGH);  // LED off: turning
  for (int s = 0; s < steps; s++) {
    setCoils(s % 4);
    delayMicroseconds(US_PER_STEP);
    yield();  // keep the ESP8266 watchdog happy
  }

  setCoils(-1);  // coils off, so the motor doesn't get hot
  digitalWrite(LED, LOW);  // LED on: standing still
  Serial.println("Done. Press reset to turn again.");
}

void loop() {
}
