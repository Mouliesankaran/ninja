#pragma once
#include <Arduino.h>

// ============================================================================
// WIFI ACCESS POINT
// ============================================================================
extern const char* AP_SSID;
extern const char* AP_PASSWORD;

// ============================================================================
// OLED
// ============================================================================
#define OLED_WIDTH      128
#define OLED_HEIGHT     64
#define OLED_I2C_ADDR   0x3C
#define OLED_SDA_PIN    8
#define OLED_SCL_PIN    9

// ============================================================================
// SERVO PIN MAP (ESP32-S3 Super Mini)
// ============================================================================
#define PIN_HEAD_SERVO        1
#define PIN_LEFT_HAND_SERVO   2
#define PIN_RIGHT_HAND_SERVO  3
#define PIN_LEFT_LEG_SERVO    4   // hip
#define PIN_RIGHT_LEG_SERVO   5   // hip
#define PIN_LEFT_WHEEL_SERVO  6   // ankle / foot (continuous-rotation in Wheel Mode)
#define PIN_RIGHT_WHEEL_SERVO 7   // ankle / foot (continuous-rotation in Wheel Mode)

// ============================================================================
// ULTRASONIC (HC-SR04) - "eyes" for obstacle avoidance
// ============================================================================
#define PIN_ULTRASONIC_TRIG   10
#define PIN_ULTRASONIC_ECHO   11

// ============================================================================
// BUZZER - mode-change / event beeps
// ============================================================================
#define PIN_BUZZER             12

enum ServoIndex {
  SV_HEAD = 0,
  SV_LEFT_HAND,
  SV_RIGHT_HAND,
  SV_LEFT_LEG,
  SV_RIGHT_LEG,
  SV_LEFT_WHEEL,
  SV_RIGHT_WHEEL,
  SV_COUNT
};

extern const int   servoPins[SV_COUNT];
extern const char* servoNames[SV_COUNT];

const int SERVO_CENTER_ANGLE = 90;
const int SERVO_MIN_ANGLE    = 0;
const int SERVO_MAX_ANGLE    = 180;

// ============================================================================
// CALIBRATED HOME / STANDING POSITION
// ----------------------------------------------------------------------------
// Measured on the physical robot - NOT 90/90. This is the leg pose the robot
// rests in whenever idle, and the neutral point the walking gait tilts
// around. Adjust these two if your leg geometry differs even slightly -
// a few degrees off here shows up as a lean/wobble in Walk Mode.
// ============================================================================
const int HOME_LEFT_LEG_ANGLE  = 37;   
const int HOME_RIGHT_LEG_ANGLE = 134;    

// ============================================================================
// WHEEL SERVO TRIM
// ----------------------------------------------------------------------------
// Continuous-rotation servos rarely stop dead-center at exactly 90 - cheap
// units commonly have a real stop point anywhere from 80-100. If a wheel
// creeps while "stopped", adjust its trim a few degrees (do NOT touch
// SERVO_CENTER_ANGLE itself - that's shared with every other servo).
// ============================================================================
const int WHEEL_LEFT_STOP_TRIM  = 0;   // e.g. try -5 or +5 if it creeps
const int WHEEL_RIGHT_STOP_TRIM = 0;

// ============================================================================
// ROBOT MODE
// ============================================================================
enum RobotMode {
  MODE_WHEEL = 0,   // rolls on ankle/foot servos set to continuous rotation
  MODE_WALK  = 1    // bipedal hip+ankle walking gait (Otto-style)
};

// ============================================================================
// MOVEMENT DIRECTIONS (used by both Wheel & Walk mode drivers)
// ============================================================================
enum MoveDirection {
  MOVE_STOP = 0,
  MOVE_FORWARD,
  MOVE_BACKWARD,
  MOVE_LEFT,
  MOVE_RIGHT
};
