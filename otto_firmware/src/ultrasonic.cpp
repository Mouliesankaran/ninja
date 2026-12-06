#include "ultrasonic.h"
#include "config.h"
#include "motion.h"
#include "buzzer.h"

// ============================================================================
// HC-SR04 ULTRASONIC + NON-BLOCKING OBSTACLE AVOIDANCE STATE MACHINE
// ----------------------------------------------------------------------------
// The state machine drives the robot forward via motionMove(), which already
// knows how to translate FORWARD/BACKWARD/LEFT/RIGHT into either wheel-drive
// or walking-gait commands depending on the active RobotMode. That means
// obstacle avoidance works identically in Wheel Mode and Walk Mode.
// ============================================================================

static const float OBSTACLE_THRESHOLD_CM = 20.0f;
static const unsigned long PING_INTERVAL_MS   = 120;
static const unsigned long REACT_PAUSE_MS     = 200;
static const unsigned long REVERSE_MS         = 500;
static const unsigned long TURN_MS            = 450;

enum OAState { OA_FORWARD, OA_REACT_STOP, OA_REVERSE, OA_TURN };

static bool          enabled       = false;
static float         lastDistance  = -1.0f;
static unsigned long lastPingTime  = 0;
static OAState       state         = OA_FORWARD;
static unsigned long stateStartTime = 0;
static bool          turnRightNext = true;

void ultrasonicInit() {
  pinMode(PIN_ULTRASONIC_TRIG, OUTPUT);
  pinMode(PIN_ULTRASONIC_ECHO, INPUT);
  digitalWrite(PIN_ULTRASONIC_TRIG, LOW);
}

// Single ping. Uses pulseIn() with a 25ms timeout (~4m max range), so this
// briefly blocks - kept short and only called on a throttled interval from
// obstacleAvoidUpdate(), never on every loop() iteration.
float ultrasonicReadCm() {
  digitalWrite(PIN_ULTRASONIC_TRIG, LOW);
  delayMicroseconds(2);
  digitalWrite(PIN_ULTRASONIC_TRIG, HIGH);
  delayMicroseconds(10);
  digitalWrite(PIN_ULTRASONIC_TRIG, LOW);

  unsigned long duration = pulseIn(PIN_ULTRASONIC_ECHO, HIGH, 25000UL);
  if (duration == 0) return -1.0f;      // timeout - out of range or no echo
  return duration / 58.0f;              // speed of sound -> cm
}

void obstacleAvoidSet(bool enable) {
  enabled = enable;
  if (enabled) {
    state = OA_FORWARD;
    stateStartTime = millis();
    buzzerBeepPattern(2, 60, 60);   // double-beep: obstacle avoidance ON
  } else {
    motionMove(MOVE_STOP);
    buzzerBeep(80);                  // single beep: obstacle avoidance OFF
  }
}

bool  obstacleAvoidIsActive()          { return enabled; }
float obstacleAvoidGetLastDistanceCm() { return lastDistance; }

void obstacleAvoidUpdate() {
  if (!enabled) return;
  unsigned long now = millis();

  if (now - lastPingTime >= PING_INTERVAL_MS) {
    lastPingTime = now;
    lastDistance = ultrasonicReadCm();
  }

  switch (state) {
    case OA_FORWARD:
      motionMove(MOVE_FORWARD);
      if (lastDistance > 0 && lastDistance < OBSTACLE_THRESHOLD_CM) {
        motionMove(MOVE_STOP);
        buzzerBeep(60);              // short chirp: obstacle detected
        state = OA_REACT_STOP;
        stateStartTime = now;
      }
      break;

    case OA_REACT_STOP:
      if (now - stateStartTime >= REACT_PAUSE_MS) {
        state = OA_REVERSE;
        stateStartTime = now;
      }
      break;

    case OA_REVERSE:
      motionMove(MOVE_BACKWARD);
      if (now - stateStartTime >= REVERSE_MS) {
        turnRightNext = !turnRightNext;   // alternate turn direction each time
        state = OA_TURN;
        stateStartTime = now;
      }
      break;

    case OA_TURN:
      motionMove(turnRightNext ? MOVE_RIGHT : MOVE_LEFT);
      if (now - stateStartTime >= TURN_MS) {
        state = OA_FORWARD;
        stateStartTime = now;
      }
      break;
  }
}
