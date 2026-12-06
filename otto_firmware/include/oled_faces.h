#pragma once
#include <Arduino.h>

// Initializes the OLED and I2C bus. Returns true on success.
bool facesInit();

// Switches to a named expression. Resets the animation clock so every
// expression starts from a clean frame. Valid names:
// happy, sad, angry, thinking, sleep, surprised, love, blink,
// batteryLow, charging, clear
void facesSetExpression(const String& expr);

// Must be called every loop() iteration. Non-blocking. Internally throttles
// itself to ~20fps and handles idle auto-blink + the timed "blink" expression.
void facesUpdate();

// Current expression name, used for diagnostics/status reporting.
String facesGetCurrent();
