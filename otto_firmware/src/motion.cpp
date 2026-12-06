#include "motion.h"
#include "sequences.h"
#include "buzzer.h"
#include <math.h>

const int servoPins[SV_COUNT] = {
  PIN_HEAD_SERVO, PIN_LEFT_HAND_SERVO, PIN_RIGHT_HAND_SERVO,
  PIN_LEFT_LEG_SERVO, PIN_RIGHT_LEG_SERVO, PIN_LEFT_WHEEL_SERVO, PIN_RIGHT_WHEEL_SERVO
};
const char* servoNames[SV_COUNT] = {
  "head", "leftHand", "rightHand", "leftLeg", "rightLeg", "leftWheel", "rightWheel"
};

// ============================================================================
// SERVO DRIVER - explicit-channel LEDC + attach/detach lifecycle
// (unchanged from the last working fix - 12-bit resolution, one fixed
// channel per servo, auto-attach on command / auto-detach when idle)
// ============================================================================
#define SERVO_PWM_FREQ_HZ    50
#define SERVO_PWM_RES_BITS   12
#define SERVO_PULSE_MIN_US   500
#define SERVO_PULSE_MAX_US   2400
#define SERVO_PERIOD_US      (1000000UL / SERVO_PWM_FREQ_HZ)
#define SERVO_IDLE_DETACH_MS 400

static int           currentAngle[SV_COUNT];
static bool           channelReady[SV_COUNT];
static bool           channelAttached[SV_COUNT];
static unsigned long lastCommandTime[SV_COUNT];
static ServoUpdateCallback updateCallback = nullptr;

static uint32_t angleToDuty(int angle) {
  angle = constrain(angle, 0, 180);
  uint32_t pulseUs = map(angle, 0, 180, SERVO_PULSE_MIN_US, SERVO_PULSE_MAX_US);
  uint32_t maxDuty = (1UL << SERVO_PWM_RES_BITS) - 1;
  return (uint32_t)(((uint64_t)pulseUs * maxDuty) / SERVO_PERIOD_US);
}

static void servoAttachNow(uint8_t index) {
  if (!channelReady[index]) {
    double actualFreq = ledcSetup(index, SERVO_PWM_FREQ_HZ, SERVO_PWM_RES_BITS);
    if (actualFreq == 0) {
      Serial.printf("[SERVO] ERROR: ledcSetup FAILED for %s (channel %d)\n", servoNames[index], index);
      return;
    }
    channelReady[index] = true;
  }
  if (!channelAttached[index]) {
    ledcAttachPin(servoPins[index], index);
    channelAttached[index] = true;
  }
}

static void servoDetachNow(uint8_t index) {
  if (channelAttached[index]) {
    ledcDetachPin(servoPins[index]);
    channelAttached[index] = false;
  }
}

// ---- sequence player state --------------------------------------------
static const ServoStep* activeSequence   = nullptr;
static uint8_t           sequenceLength   = 0;
static uint8_t           sequenceIndex    = 0;
static unsigned long     sequenceStepTime = 0;
static bool              sequenceRunning  = false;
static String            activeSequenceTag = "";

// ---- dance mode state (ONE-SHOT: plays exactly one sequence then stops) --
static bool danceEnabled = false;

// ---- robot mode + movement state ----------------------------------------
static RobotMode currentMode = MODE_WHEEL;
static MoveDirection currentDir = MOVE_STOP;

// ============================================================================
// CORE SERVO ACCESS
// ============================================================================

void motionSetServoUpdateCallback(ServoUpdateCallback cb) { updateCallback = cb; }

// Parks legs at the calibrated HOME position (NOT flat 90 - that's not this
// robot's real standing pose) and stops both wheels. Used whenever movement
// halts or the mode changes. Staggered by a few ms per servo to soften the
// current-draw spike of several servos moving at once (see README - this is
// a firmware-side mitigation; the real fix is a hardware capacitor).
static void parkLegsAndWheels() {
  setServoAngle(SV_LEFT_LEG, HOME_LEFT_LEG_ANGLE);
  delay(15);
  setServoAngle(SV_RIGHT_LEG, HOME_RIGHT_LEG_ANGLE);
  delay(15);
  setServoAngle(SV_LEFT_WHEEL, SERVO_CENTER_ANGLE + WHEEL_LEFT_STOP_TRIM);
  delay(15);
  setServoAngle(SV_RIGHT_WHEEL, SERVO_CENTER_ANGLE + WHEEL_RIGHT_STOP_TRIM);
}

void motionInit() {
  for (int i = 0; i < SV_COUNT; i++) {
    currentAngle[i] = SERVO_CENTER_ANGLE;
    channelReady[i] = false;
    channelAttached[i] = false;
    lastCommandTime[i] = 0;
  }

  for (int i = 0; i < SV_COUNT; i++) {
    servoAttachNow(i);
    int bootAngle = SERVO_CENTER_ANGLE;
    if (i == SV_LEFT_LEG)  bootAngle = HOME_LEFT_LEG_ANGLE;
    if (i == SV_RIGHT_LEG) bootAngle = HOME_RIGHT_LEG_ANGLE;
    if (channelReady[i] && channelAttached[i]) {
      ledcWrite(i, angleToDuty(bootAngle));
      currentAngle[i] = bootAngle;
      lastCommandTime[i] = millis();
      Serial.printf("[SERVO] %-10s pin=%2d channel=%d -> home (%d deg)\n", servoNames[i], servoPins[i], i, bootAngle);
    } else {
      Serial.printf("[SERVO] %-10s pin=%2d channel=%d -> NOT READY (see error above)\n", servoNames[i], servoPins[i], i);
    }
    delay(15);
  }
}

void setServoAngle(uint8_t index, int angle) {
  if (index >= SV_COUNT) return;
  angle = constrain(angle, SERVO_MIN_ANGLE, SERVO_MAX_ANGLE);
  servoAttachNow(index);
  ledcWrite(index, angleToDuty(angle));
  currentAngle[index] = angle;
  lastCommandTime[index] = millis();
  if (updateCallback) updateCallback(index);
}

static void servoIdleSweep() {
  unsigned long now = millis();
  for (int i = 0; i < SV_COUNT; i++) {
    if (channelAttached[i] && (now - lastCommandTime[i] >= SERVO_IDLE_DETACH_MS)) {
      servoDetachNow(i);
    }
  }
}

int servoIndexFromName(const String& name) {
  for (int i = 0; i < SV_COUNT; i++) if (name == servoNames[i]) return i;
  return -1;
}

int  motionGetAngle(uint8_t index)          { return (index < SV_COUNT) ? currentAngle[index] : -1; }
bool motionGetServoAttached(uint8_t index)  { return (index < SV_COUNT) ? channelReady[index] : false; }
int  motionCountServosOk() {
  int ok = 0;
  for (int i = 0; i < SV_COUNT; i++) if (channelReady[i]) ok++;
  return ok;
}

// ============================================================================
// NON-BLOCKING SEQUENCE PLAYER (used by presets AND dance mode)
// ============================================================================

static void startSequence(const ServoStep* seq, uint8_t length, const char* tag) {
  activeSequence    = seq;
  sequenceLength    = length;
  sequenceIndex     = 0;
  sequenceRunning   = true;
  sequenceStepTime  = millis();
  activeSequenceTag = tag;
  setServoAngle(activeSequence[0].servo, activeSequence[0].angle);
}

static void updateSequencePlayer() {
  if (!sequenceRunning) return;
  const ServoStep& step = activeSequence[sequenceIndex];
  if (millis() - sequenceStepTime >= step.holdMs) {
    sequenceIndex++;
    if (sequenceIndex >= sequenceLength) {
      sequenceRunning = false;
      // Dance mode is now ONE-SHOT: when the single sequence finishes,
      // turn dance mode off automatically instead of chaining another.
      if (danceEnabled && activeSequenceTag == "dance") {
        danceEnabled = false;
        centerAllServos();
        buzzerBeep(80); // confirms dance auto-stopped
      }
      return;
    }
    sequenceStepTime = millis();
    setServoAngle(activeSequence[sequenceIndex].servo, activeSequence[sequenceIndex].angle);
  }
}

void centerAllServos() {
  sequenceRunning = false;
  danceEnabled = false;
  for (int i = 0; i < SV_COUNT; i++) setServoAngle(i, SERVO_CENTER_ANGLE);
}

// Legs to their calibrated standing position, everything else to 90 - this
// is the "ready to move" pose, distinct from the flat-90 Reset.
static void goHome() {
  sequenceRunning = false;
  danceEnabled = false;
  setServoAngle(SV_HEAD, SERVO_CENTER_ANGLE);
  setServoAngle(SV_LEFT_HAND, SERVO_CENTER_ANGLE);
  setServoAngle(SV_RIGHT_HAND, SERVO_CENTER_ANGLE);
  setServoAngle(SV_LEFT_LEG, HOME_LEFT_LEG_ANGLE);
  setServoAngle(SV_RIGHT_LEG, HOME_RIGHT_LEG_ANGLE);
  setServoAngle(SV_LEFT_WHEEL, SERVO_CENTER_ANGLE + WHEEL_LEFT_STOP_TRIM);
  setServoAngle(SV_RIGHT_WHEEL, SERVO_CENTER_ANGLE + WHEEL_RIGHT_STOP_TRIM);
}

void runPreset(const String& name) {
  danceEnabled = false;
  if (name == "reset" || name == "center") {
    centerAllServos();                 // flat 90 on every servo, as requested
  } else if (name == "home") {
    goHome();                           // calibrated standing pose
  } else if (name == "headLeft") {
    sequenceRunning = false;
    setServoAngle(SV_HEAD, 30);
  } else if (name == "headRight") {
    sequenceRunning = false;
    setServoAngle(SV_HEAD, 150);
  } else if (name == "wave") {
    startSequence(SEQ_WAVE, SEQ_LEN(SEQ_WAVE), "preset");
  } else if (name == "waveLeft") {
    startSequence(SEQ_WAVE_LEFT, SEQ_LEN(SEQ_WAVE_LEFT), "preset");
  } else if (name == "walk") {
    startSequence(SEQ_WALK_POSE, SEQ_LEN(SEQ_WALK_POSE), "preset");
  } else if (name == "dance") {
    startSequence(SEQ_DANCE_GROOVE, SEQ_LEN(SEQ_DANCE_GROOVE), "preset");
  }
}

// ============================================================================
// DANCE MODE - ONE-SHOT: pressing Dance plays exactly one sequence, then
// auto-stops (see updateSequencePlayer() above for the auto-stop logic).
// ============================================================================

void danceModeSet(bool enable) {
  if (enable) {
    danceEnabled = true;
    currentDir = MOVE_STOP;
    buzzerBeepPattern(2, 80, 80);
    // Always the same friendly "groove" sequence for one clean dance;
    // swap in a random pick from DANCE_LIBRARY here if variety is wanted.
    startSequence(DANCE_LIBRARY[0].steps, DANCE_LIBRARY[0].length, "dance");
  } else {
    // Manual stop mid-dance (from the UI) - also allowed.
    danceEnabled = false;
    sequenceRunning = false;
    centerAllServos();
    buzzerBeep(80);
  }
}
bool danceModeIsActive() { return danceEnabled; }

// ============================================================================
// ROBOT MODE: WHEEL vs WALK
// ============================================================================

const char* robotModeName(RobotMode mode) { return mode == MODE_WHEEL ? "wheel" : "walk"; }
RobotMode getRobotMode() { return currentMode; }

void setRobotMode(RobotMode mode) {
  bool changed = (mode != currentMode);
  currentDir = MOVE_STOP;
  sequenceRunning = false;
  currentMode = mode;
  parkLegsAndWheels();   // staggered writes - see parkLegsAndWheels() above
  if (changed) buzzerBeep(150);
}

// ============================================================================
// WHEEL-MODE DRIVING - ONLY the two wheel servos move in this mode, exactly
// like a 2-wheel RC car. Legs stay parked at HOME the whole time.
// ============================================================================
static void driveWheels(int leftSpeed, int rightSpeed) {
  leftSpeed  = constrain(leftSpeed, -100, 100);
  rightSpeed = constrain(rightSpeed, -100, 100);
  int leftAngle  = SERVO_CENTER_ANGLE + WHEEL_LEFT_STOP_TRIM  + (leftSpeed  * 60) / 100;
  int rightAngle = SERVO_CENTER_ANGLE + WHEEL_RIGHT_STOP_TRIM - (rightSpeed * 60) / 100;
  setServoAngle(SV_LEFT_WHEEL, leftAngle);
  setServoAngle(SV_RIGHT_WHEEL, rightAngle);
}

// ============================================================================
// WALK-MODE GAIT - ported directly from the user's proven OttoNinjaHumanoid
// reference (NinjaWalkForward/Backward/Left/Right). The core idea:
//   1. Tilt both legs to shift weight onto one side  (~300ms)
//   2. Briefly spin the now-unweighted foot/wheel forward (a "step")
//   3. Short pause
//   4. Tilt legs to shift weight the other way        (~300ms)
//   5. Briefly spin the other foot/wheel forward
//   6. Short pause, then repeat
// Turning is done the same way the reference does it: shortening the push
// duration on one side (a weak/short step) while the other side gets a full
// step, so the robot pivots instead of walking straight.
// Ported to be non-blocking (millis()-based state machine) instead of the
// reference's delay()-based version, so WiFi/OLED/etc keep running smoothly.
// ============================================================================
#define LEG_TILT_AMOUNT     35   // tune to your leg geometry if it wobbles
#define FOOT_PUSH_SPEED     15   // matches the reference's conservative default
#define GAIT_TILT_MS       300
#define GAIT_PUSH_MS       300   // full step duration (straight walking)
#define GAIT_TURN_PUSH_MS   50   // short step duration (turning side)
#define GAIT_PAUSE_MS      100

enum WalkGaitState { WALK_TILT_A, WALK_PUSH_A, WALK_PAUSE_A, WALK_TILT_B, WALK_PUSH_B, WALK_PAUSE_B };
static WalkGaitState walkState = WALK_TILT_A;
static unsigned long walkStateStart = 0;
static int      rightPushAngle = SERVO_CENTER_ANGLE;
static int      leftPushAngle  = SERVO_CENTER_ANGLE;
static uint16_t rightPushMs    = GAIT_PUSH_MS;
static uint16_t leftPushMs     = GAIT_PUSH_MS;

static void walkGaitSetDirectionParams(MoveDirection dir) {
  switch (dir) {
    case MOVE_FORWARD:
      rightPushAngle = SERVO_CENTER_ANGLE - FOOT_PUSH_SPEED; rightPushMs = GAIT_PUSH_MS;
      leftPushAngle  = SERVO_CENTER_ANGLE + FOOT_PUSH_SPEED; leftPushMs  = GAIT_PUSH_MS;
      break;
    case MOVE_BACKWARD:
      rightPushAngle = SERVO_CENTER_ANGLE + FOOT_PUSH_SPEED; rightPushMs = GAIT_PUSH_MS;
      leftPushAngle  = SERVO_CENTER_ANGLE - FOOT_PUSH_SPEED; leftPushMs  = GAIT_PUSH_MS;
      break;
    case MOVE_LEFT: // pivot left: right side gets a short/weak step
      rightPushAngle = SERVO_CENTER_ANGLE - FOOT_PUSH_SPEED; rightPushMs = GAIT_TURN_PUSH_MS;
      leftPushAngle  = SERVO_CENTER_ANGLE + FOOT_PUSH_SPEED; leftPushMs  = GAIT_PUSH_MS;
      break;
    case MOVE_RIGHT: // pivot right: left side gets a short/weak step
      rightPushAngle = SERVO_CENTER_ANGLE - FOOT_PUSH_SPEED; rightPushMs = GAIT_PUSH_MS;
      leftPushAngle  = SERVO_CENTER_ANGLE + FOOT_PUSH_SPEED; leftPushMs  = GAIT_TURN_PUSH_MS;
      break;
    default: break;
  }
}

static void walkGaitReset() {
  walkState = WALK_TILT_A;
  walkStateStart = millis();
}

static void walkGaitUpdate() {
  if (currentDir == MOVE_STOP) return;
  unsigned long now = millis();
  unsigned long elapsed = now - walkStateStart;

  switch (walkState) {
    case WALK_TILT_A: // shift weight onto the LEFT leg (right foot free to step)
      setServoAngle(SV_LEFT_LEG,  HOME_LEFT_LEG_ANGLE  - LEG_TILT_AMOUNT);
      setServoAngle(SV_RIGHT_LEG, HOME_RIGHT_LEG_ANGLE - LEG_TILT_AMOUNT);
      if (elapsed >= GAIT_TILT_MS) { walkState = WALK_PUSH_A; walkStateStart = now; }
      break;
    case WALK_PUSH_A: // right foot/wheel steps
      setServoAngle(SV_RIGHT_WHEEL, rightPushAngle);
      if (elapsed >= rightPushMs) {
        setServoAngle(SV_RIGHT_WHEEL, SERVO_CENTER_ANGLE + WHEEL_RIGHT_STOP_TRIM);
        walkState = WALK_PAUSE_A; walkStateStart = now;
      }
      break;
    case WALK_PAUSE_A:
      if (elapsed >= GAIT_PAUSE_MS) { walkState = WALK_TILT_B; walkStateStart = now; }
      break;
    case WALK_TILT_B: // shift weight onto the RIGHT leg (left foot free to step)
      setServoAngle(SV_LEFT_LEG,  HOME_LEFT_LEG_ANGLE  + LEG_TILT_AMOUNT);
      setServoAngle(SV_RIGHT_LEG, HOME_RIGHT_LEG_ANGLE + LEG_TILT_AMOUNT);
      if (elapsed >= GAIT_TILT_MS) { walkState = WALK_PUSH_B; walkStateStart = now; }
      break;
    case WALK_PUSH_B: // left foot/wheel steps
      setServoAngle(SV_LEFT_WHEEL, leftPushAngle);
      if (elapsed >= leftPushMs) {
        setServoAngle(SV_LEFT_WHEEL, SERVO_CENTER_ANGLE + WHEEL_LEFT_STOP_TRIM);
        walkState = WALK_PAUSE_B; walkStateStart = now;
      }
      break;
    case WALK_PAUSE_B:
      if (elapsed >= GAIT_PAUSE_MS) { walkState = WALK_TILT_A; walkStateStart = now; }
      break;
  }
}

// ============================================================================
// PUBLIC MOVEMENT DISPATCH
// ============================================================================

void motionMove(MoveDirection dir) {
  if (danceEnabled) return;
  bool directionChanged = (dir != currentDir);
  currentDir = dir;

  if (currentMode == MODE_WHEEL) {
    // Wheel Mode: ONLY the two wheel servos move, like a 2-wheel RC car.
    switch (dir) {
      case MOVE_FORWARD:  driveWheels(80, 80);   break;
      case MOVE_BACKWARD: driveWheels(-80, -80); break;
      case MOVE_LEFT:     driveWheels(-60, 60);  break;
      case MOVE_RIGHT:    driveWheels(60, -60);  break;
      default:             driveWheels(0, 0);     break;
    }
  } else {
    // Walk Mode: weight-shift gait, ported from the reference project.
    if (dir == MOVE_STOP) {
      parkLegsAndWheels();
    } else if (directionChanged) {
      walkGaitSetDirectionParams(dir);
      walkGaitReset();
    }
  }
}

MoveDirection motionGetCurrentDirection() { return currentDir; }

// ============================================================================
// PER-LOOP UPDATE
// ============================================================================

void motionUpdate() {
  updateSequencePlayer();
  if (currentMode == MODE_WALK && !danceEnabled) walkGaitUpdate();
  servoIdleSweep();
}
