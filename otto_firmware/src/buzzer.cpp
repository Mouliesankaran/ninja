#include "buzzer.h"
#include "config.h"

// ============================================================================
// NON-BLOCKING BUZZER
// ----------------------------------------------------------------------------
// Simple digitalWrite()-driven buzzer (works with both active buzzers and
// passive ones driven as an on/off click - if you have a passive piezo and
// want a tone instead of a click, swap the digitalWrite() calls below for
// tone(PIN_BUZZER, 2000) / noTone(PIN_BUZZER)).
//
// Entirely millis()-based - never blocks loop(), so it's safe to call from
// anywhere (mode switches, dance mode, obstacle-avoid toggle, etc.) without
// affecting servo timing or WebSocket responsiveness.
// ============================================================================

static bool          isOn            = false;
static uint8_t        beepsRemaining = 0;
static uint16_t       onDuration     = 100;
static uint16_t       offDuration    = 100;
static unsigned long stateChangeTime = 0;

void buzzerInit() {
  pinMode(PIN_BUZZER, OUTPUT);
  digitalWrite(PIN_BUZZER, LOW);
}

void buzzerBeepPattern(uint8_t times, uint16_t onMs, uint16_t offMs) {
  if (times == 0) return;
  beepsRemaining = times - 1;   // this first beep starts immediately below
  onDuration  = onMs;
  offDuration = offMs;
  isOn = true;
  digitalWrite(PIN_BUZZER, HIGH);
  stateChangeTime = millis();
}

void buzzerBeep(uint16_t durationMs) {
  buzzerBeepPattern(1, durationMs, 0);
}

void buzzerUpdate() {
  if (!isOn && beepsRemaining == 0) return; // fully idle
  unsigned long now = millis();

  if (isOn && (now - stateChangeTime >= onDuration)) {
    digitalWrite(PIN_BUZZER, LOW);
    isOn = false;
    stateChangeTime = now;
  } else if (!isOn && beepsRemaining > 0 && (now - stateChangeTime >= offDuration)) {
    digitalWrite(PIN_BUZZER, HIGH);
    isOn = true;
    beepsRemaining--;
    stateChangeTime = now;
  }
}
