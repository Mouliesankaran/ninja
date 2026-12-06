#pragma once
#include <Arduino.h>

void buzzerInit();

// Non-blocking. A single short beep.
void buzzerBeep(uint16_t durationMs = 120);

// Non-blocking. `times` beeps of `onMs` each, separated by `offMs` gaps.
void buzzerBeepPattern(uint8_t times, uint16_t onMs = 100, uint16_t offMs = 100);

// Must be called every loop() - advances the current beep pattern.
void buzzerUpdate();
