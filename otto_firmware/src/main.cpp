// ============================================================================
// OTTO NINJA-STYLE ROBOT FIRMWARE - V3.1
// ESP32-S3 Super Mini | Wheel Mode + Walk Mode | Obstacle Avoidance |
// Dance Mode | Animated OLED Faces | OTA Updates | Buzzer Feedback |
// Web UI served from LittleFS
// ============================================================================
#include <Arduino.h>
#include "config.h"
#include "motion.h"
#include "oled_faces.h"
#include "ultrasonic.h"
#include "web_comm.h"
#include "buzzer.h"

void setup() {
  Serial.begin(115200);
  delay(200); // one-time boot settle delay only - never used in the control loop
  Serial.println("\n=== Otto Firmware V3.1 - Booting ===")
  buzzerInit();

  if (facesInit()) Serial.println("[OLED] Initialized OK");
  else              Serial.println("[OLED] FAILED to initialize - check wiring/address");

  motionInit();
  Serial.println("[SERVO] All servos attached and centered");

  ultrasonicInit();
  Serial.println("[ULTRASONIC] HC-SR04 ready");

  setRobotMode(MODE_WHEEL);   // boot into Wheel Mode by default

  webCommInit();

  buzzerBeepPattern(3, 60, 80);  // triple chirp: boot complete, ready to connect
  Serial.println("=== Setup complete. Connect to WiFi and open 192.168.4.1 ===");
}

void loop() {
  motionUpdate();            // sequences, dance-mode chaining, walk gait, servo idle-detach
  facesUpdate();              // animated OLED expression frames
  obstacleAvoidUpdate();      // no-op unless obstacle-avoid mode is enabled
  webCommUpdate();            // periodic diagnostics + WS housekeeping
  buzzerUpdate();              // non-blocking beep pattern state machine
}
