#pragma once
#include <Arduino.h>
#include "config.h"

// Callback fired whenever a servo's angle changes, so web_comm.cpp can push
// the update to connected browser tabs without motion.cpp knowing about
// WebSockets at all.
typedef void (*ServoUpdateCallback)(uint8_t servoIndex);
void motionSetServoUpdateCallback(ServoUpdateCallback cb);

void motionInit();
void motionUpdate();   // call every loop() - advances sequences, gait, dance

// ---- direct servo access ----
void setServoAngle(uint8_t index, int angle);
int  servoIndexFromName(const String& name);
int  motionGetAngle(uint8_t index);
bool motionGetServoAttached(uint8_t index);
int  motionCountServosOk();

// ---- presets / sequences ----
void runPreset(const String& name);
void centerAllServos();

// ---- dance mode ----
void danceModeSet(bool enable);
bool danceModeIsActive();

// ---- robot mode (Wheel vs Walk) ----
void setRobotMode(RobotMode mode);
RobotMode getRobotMode();
const char* robotModeName(RobotMode mode);

// ---- directional movement (routes to wheel-drive or walk-gait) ----
void motionMove(MoveDirection dir);
MoveDirection motionGetCurrentDirection();
