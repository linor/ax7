#include <Arduino.h>
#include <SPI.h>
#include <mcp2515.h>
#include <Encoder.h>
#include <PID_v1.h>
#include "../../Receiver/src/messages.h"

struct can_frame canMsg;
MCP2515 mcp2515(4);

#define ROTARY_A 3
#define ROTARY_B 6

#define MOTOR_DIR 9
#define MOTOR_PWM 10

#define HALL_SENSOR 5

Encoder domeEncoder(ROTARY_A, ROTARY_B);

// -----------------------------------------------------------------------------
// Dome constants
// -----------------------------------------------------------------------------

static const int32_t COUNTS_PER_DOME_REV = 8000;

static const float DOME_LIMIT_DEG = 100.0;
static const int32_t DOME_LIMIT_COUNTS =
    (int32_t)((DOME_LIMIT_DEG / 360.0) * COUNTS_PER_DOME_REV + 0.5);

// RC input
static const uint16_t RC_MIN = 172;
static const uint16_t RC_CENTER = 1024;
static const uint16_t RC_MAX = 1811;

// Timing
static const uint32_t COMMAND_TIMEOUT_MS = 500;
static const uint32_t CONTROL_PERIOD_MS = 10;

// Motor tuning
static const int MAX_CONT_PWM = 220;
static const int MAX_LIMITED_PWM = 220;
static const int MIN_EFFECTIVE_PWM = 40;
static const int PWM_SLEW_PER_UPDATE = 5;

// PID tuning for limited mode
static double Kp = 0.45;
static double Ki = 0.00;
static double Kd = 0.08;

// Position settling
static const int POSITION_TOLERANCE_COUNTS = 40;
static const int BREAKAWAY_ERROR_COUNTS = 60;

// -----------------------------------------------------------------------------
// State
// -----------------------------------------------------------------------------

bool homed = false;
bool hallActive = false;
bool lastHallLow = false;
int32_t hallEnterCount = 0;

uint16_t commandedSpinInput = RC_CENTER;
uint8_t commandedMode = DOME_MODE_CONTINUOUS;
uint32_t lastCommandMs = 0;

uint32_t lastControlMs = 0;
int currentMotorPwm = 0;

// PID variables
double pidInput = 0.0;
double pidOutput = 0.0;
double pidSetpoint = 0.0;

PID domePid(&pidInput, &pidOutput, &pidSetpoint, Kp, Ki, Kd, DIRECT);

// -----------------------------------------------------------------------------
// Helpers
// -----------------------------------------------------------------------------

static inline int signInt(int v) {
  if (v > 0) return 1;
  if (v < 0) return -1;
  return 0;
}

static inline uint16_t clampInput(uint16_t v) {
  if (v < RC_MIN) return RC_MIN;
  if (v > RC_MAX) return RC_MAX;
  return v;
}

int32_t getEncoderCount() {
  return domeEncoder.read();
}

void setEncoderCount(int32_t v) {
  domeEncoder.write(v);
}

double normalizedInput(uint16_t input) {
  if (input < RC_MIN) input = RC_MIN;
  if (input > RC_MAX) input = RC_MAX;

  if (input == RC_CENTER) {
    return 0.0;
  }

  if (input < RC_CENTER) {
    return -((double)(RC_CENTER - input) / (double)(RC_CENTER - RC_MIN));
  } else {
    return ((double)(input - RC_CENTER) / (double)(RC_MAX - RC_CENTER));
  }
}

// Cubic shaping for softer movement around center.
double shapedNormalizedInput(uint16_t input) {
  double n = normalizedInput(input);
  return n * n * n;
}

int inputToContinuousPwm(uint16_t input) {
  double n = shapedNormalizedInput(input);

  if (n == 0.0) {
    return 0;
  }

  int pwm = (int)(fabs(n) * MAX_CONT_PWM);
  if (pwm > 0 && pwm < MIN_EFFECTIVE_PWM) {
    pwm = MIN_EFFECTIVE_PWM;
  }

  return (n > 0.0) ? pwm : -pwm;
}

int32_t inputToTargetCounts(uint16_t input) {
  double n = shapedNormalizedInput(input);
  return (int32_t)(n * (double)DOME_LIMIT_COUNTS);
}

int slewToward(int current, int target, int step) {
  if (current < target) {
    current += step;
    if (current > target) current = target;
  } else if (current > target) {
    current -= step;
    if (current < target) current = target;
  }
  return current;
}

void setMotorPwmSigned(int pwmSigned) {
  pwmSigned = constrain(pwmSigned, -255, 255);

  if (pwmSigned == 0) {
    analogWrite(MOTOR_PWM, 0);
    return;
  }

  digitalWrite(MOTOR_DIR, pwmSigned >= 0 ? HIGH : LOW);
  analogWrite(MOTOR_PWM, abs(pwmSigned));
}

int applyMotorDeadzone(int pwm) {
  if (pwm == 0) {
    return 0;
  }

  int mag = abs(pwm);
  if (mag < MIN_EFFECTIVE_PWM) {
    mag = MIN_EFFECTIVE_PWM;
  }

  return signInt(pwm) * mag;
}

// -----------------------------------------------------------------------------
// Homing
// -----------------------------------------------------------------------------

void updateHallSensor() {
  bool hallLow = (digitalRead(HALL_SENSOR) == LOW);
  int32_t enc = getEncoderCount();

  if (hallLow && !lastHallLow) {
    hallEnterCount = enc;
    hallActive = true;
  }

  if (!hallLow && lastHallLow && hallActive) {
    int32_t hallExitCount = enc;
    int32_t hallCenter = (hallEnterCount + hallExitCount) / 2;

    setEncoderCount(enc - hallCenter);
    homed = true;
    hallActive = false;
  }

  lastHallLow = hallLow;
}

// -----------------------------------------------------------------------------
// Control
// -----------------------------------------------------------------------------

void updateControl() {
  uint32_t now = millis();
  if ((now - lastControlMs) < CONTROL_PERIOD_MS) {
    return;
  }
  lastControlMs = now;

  bool timedOut = ((now - lastCommandMs) > COMMAND_TIMEOUT_MS);
  bool treatAsContinuous = !homed;

  int targetPwm = 0;
  bool limitedModeActive = (!treatAsContinuous && commandedMode == DOME_MODE_LIMITED);

  if (timedOut) {
    if (limitedModeActive) {
      pidSetpoint = 0.0;
      pidInput = (double)getEncoderCount();
      domePid.Compute();
      targetPwm = (int)pidOutput;
    } else {
      targetPwm = 0;
    }
  } else {
    if (commandedMode == DOME_MODE_CONTINUOUS || treatAsContinuous) {
      targetPwm = inputToContinuousPwm(commandedSpinInput);
    } else {
      pidSetpoint = (double)inputToTargetCounts(commandedSpinInput);
      pidInput = (double)getEncoderCount();
      domePid.Compute();
      targetPwm = (int)pidOutput;
    }
  }

  if (limitedModeActive || (timedOut && !treatAsContinuous && commandedMode == DOME_MODE_LIMITED)) {
    double error = pidSetpoint - pidInput;

    if (fabs(error) <= POSITION_TOLERANCE_COUNTS) {
      targetPwm = 0;
    } else if (fabs(error) >= BREAKAWAY_ERROR_COUNTS) {
      if (targetPwm != 0 && abs(targetPwm) < MIN_EFFECTIVE_PWM) {
        targetPwm = signInt(targetPwm) * MIN_EFFECTIVE_PWM;
      }
    }
  } else {
    targetPwm = applyMotorDeadzone(targetPwm);
  }

  currentMotorPwm = slewToward(currentMotorPwm, targetPwm, PWM_SLEW_PER_UPDATE);
  setMotorPwmSigned(currentMotorPwm);
}

// -----------------------------------------------------------------------------
// Setup / loop
// -----------------------------------------------------------------------------

void setup() {
  Serial.begin(9600);
  SPI.begin();

  pinMode(HALL_SENSOR, INPUT);
  pinMode(MOTOR_DIR, OUTPUT);
  pinMode(MOTOR_PWM, OUTPUT);

  digitalWrite(MOTOR_DIR, LOW);
  analogWrite(MOTOR_PWM, 0);

  lastHallLow = (digitalRead(HALL_SENSOR) == LOW);
  if (lastHallLow) {
    setEncoderCount(0);
    homed = true;
  }

  mcp2515.reset();
  mcp2515.setBitrate(CAN_125KBPS, MCP_8MHZ);

  mcp2515.setFilterMask(MCP2515::MASK0, false, 0x7FF);
  mcp2515.setFilter(MCP2515::RXF0, false, DomeCmdId);

  mcp2515.setFilterMask(MCP2515::MASK1, false, 0x7FF);
  mcp2515.setFilter(MCP2515::RXF2, false, DomeCmdId);

  mcp2515.setNormalMode();

  domePid.SetOutputLimits(-MAX_LIMITED_PWM, MAX_LIMITED_PWM);
  domePid.SetSampleTime(CONTROL_PERIOD_MS);
  domePid.SetMode(AUTOMATIC);

  lastCommandMs = millis();
}

void loop() {
  updateHallSensor();

  if (mcp2515.readMessage(&canMsg) == MCP2515::ERROR_OK) {
    if ((canMsg.can_id & CAN_SFF_MASK) == DomeCmdId) {
      auto *payload = reinterpret_cast<const DomeCmdPayload *>(canMsg.data);

      commandedSpinInput = clampInput(payload->spinInput);
      commandedMode = payload->mode;
      lastCommandMs = millis();

      // Serial.print("spinInput: "); Serial.print(commandedSpinInput);
      // Serial.print(" mode: "); Serial.println(commandedMode);
    }
  }

  updateControl();
}