#pragma once
#include <Arduino.h>

void  ultrasonicInit();
float ultrasonicReadCm();          // single blocking ping, -1 if no echo

void  obstacleAvoidSet(bool enable);
bool  obstacleAvoidIsActive();
void  obstacleAvoidUpdate();       // call every loop() - non-blocking state machine
float obstacleAvoidGetLastDistanceCm();
