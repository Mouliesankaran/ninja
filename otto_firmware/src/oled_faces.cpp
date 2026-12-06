#include "oled_faces.h"
#include "config.h"
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SH110X.h>
#include <math.h>

// ============================================================================
// OLED EXPRESSION ANIMATION SYSTEM
// ----------------------------------------------------------------------------
// Every expression is drawn every frame from a formula based on elapsed time
// (t = millis() since the expression started), instead of a single static
// bitmap. That's what makes the eyes "breathe", blink, drift, wobble, etc.
// Nothing here uses delay() - facesUpdate() is called from loop() and simply
// redraws the current frame if enough time has passed.
// ============================================================================

static Adafruit_SH1106G display(OLED_WIDTH, OLED_HEIGHT, &Wire, -1);
static bool   oledReady   = false;

static String        currentExpr     = "happy";
static unsigned long exprStartTime   = 0;
static unsigned long lastFrameTime   = 0;
static const unsigned long FRAME_INTERVAL_MS = 50;   // ~20 fps

// One-shot manual "blink" expression: auto-returns to previous expression.
static bool           manualBlinkActive = false;
static String         prevExprBeforeBlink = "happy";
static const unsigned long MANUAL_BLINK_MS = 260;

// Idle auto-blink: periodically blinks over whatever expression is showing,
// like a living face rather than a frozen icon. Skipped for sleep/battery/
// charging/clear since those already have their own animated "eye state".
static unsigned long nextIdleBlinkAt   = 0;
static unsigned long idleBlinkStartedAt = 0;
static bool           idleBlinkActive  = false;
static const unsigned long IDLE_BLINK_DURATION_MS = 160;

static long randomBlinkGap() { return random(2800, 6500); }

// ---- small helpers ---------------------------------------------------------
static void clearScreen() { display.clearDisplay(); }

// Draws one eye as an "arc" (a filled circle with the bottom clipped away),
// used for the happy/smiling look. cx/cy = center, r = radius, yOffset lets
// callers apply a gentle vertical bob for a breathing effect.
static void drawHappyEye(int cx, int cy, int r, int yOffset) {
  cy += yOffset;
  display.fillCircle(cx, cy, r, SH110X_WHITE);
  display.fillRect(cx - r, cy + r / 3, r * 2, r, SH110X_BLACK);
}

// ---- HAPPY: gently bobbing smile eyes + breathing smile --------------------
static void drawHappy(unsigned long t) {
  clearScreen();
  int bob = (int)round(sin(t / 450.0) * 2.0);
  drawHappyEye(40, 30, 14, bob);
  drawHappyEye(88, 30, 14, -bob);

  // Smile curve: series of pixels along a shallow arc, width breathing subtly
  int smileWidth = 34 + (int)round(sin(t / 900.0) * 3.0);
  int cx = 64, cy = 50, r = 22;
  for (int a = -smileWidth; a <= smileWidth; a += 2) {
    float rad = radians(a);
    int x = cx + (int)(r * sin(rad));
    int y = cy + (int)(r * 0.35 * cos(rad));
    display.drawPixel(x, y, SH110X_WHITE);
    display.drawPixel(x, y + 1, SH110X_WHITE);
  }
  display.display();
}

// ---- SAD: drooping eyes, angled brows, animated falling tear ---------------
static void drawSad(unsigned long t) {
  clearScreen();
  // settle-in droop over the first ~600ms when the expression starts
  float settle = min(1.0f, t / 600.0f);
  int droop = (int)(settle * 6);

  display.fillCircle(40, 34 + droop, 13, SH110X_WHITE);
  display.fillCircle(88, 34 + droop, 13, SH110X_WHITE);
  display.fillRect(20, 20 + droop, 40, 11, SH110X_BLACK);
  display.fillRect(68, 20 + droop, 40, 11, SH110X_BLACK);
  display.fillTriangle(22, 22, 54, 22, 22, 36, SH110X_BLACK);
  display.fillTriangle(106, 22, 74, 22, 106, 36, SH110X_BLACK);

  // a single tear drop looping down the right eye
  float cyclePos = fmod(t, 1600.0) / 1600.0;   // 0..1
  int tearY = 46 + (int)(cyclePos * 16);
  int tearAlpha = tearY < 60 ? 1 : 0;
  if (tearAlpha) {
    display.fillCircle(96, tearY, 2, SH110X_WHITE);
  }
  display.display();
}

// ---- ANGRY: pressed brows + tiny shake -------------------------------------
static void drawAngry(unsigned long t) {
  clearScreen();
  int shake = (t / 60) % 2 == 0 ? 0 : 1;
  int lx = 40 + shake, rx = 88 - shake;

  display.fillRoundRect(lx - 14, 28, 28, 12, 3, SH110X_WHITE);
  display.fillRoundRect(rx - 14, 28, 28, 12, 3, SH110X_WHITE);
  // angled brows pressing down toward the nose
  display.fillTriangle(lx - 16, 18, lx + 16, 26, lx - 16, 30, SH110X_BLACK);
  display.fillTriangle(rx + 16, 18, rx - 16, 26, rx + 16, 30, SH110X_BLACK);
  // flat, tense mouth line
  display.fillRect(48, 50, 32, 3, SH110X_WHITE);
  display.display();
}

// ---- THINKING: one eye squinted, other pupil drifts, dots pop in ----------
static void drawThinking(unsigned long t) {
  clearScreen();
  display.fillRoundRect(74, 26, 28, 12, 6, SH110X_WHITE); // squinted eye

  // roaming pupil in the open eye
  int roam = (int)round(sin(t / 700.0) * 6.0);
  display.fillCircle(40, 32, 13, SH110X_WHITE);
  display.fillCircle(40 + roam, 32, 4, SH110X_BLACK);

  // "..." dots appear one-by-one on a 1.2s loop
  int dotPhase = (t / 400) % 4; // 0,1,2,3(pause)
  int dotsX[3] = {98, 106, 114};
  int dotsY[3] = {16, 12, 8};
  for (int i = 0; i < 3; i++) {
    if (dotPhase > i) display.fillCircle(dotsX[i], dotsY[i], 2, SH110X_WHITE);
  }
  display.display();
}

// ---- SLEEP: slow breathing closed eyes + floating "z"s ---------------------
static void drawSleep(unsigned long t) {
  clearScreen();
  float breathe = (sin(t / 1100.0) + 1.0) / 2.0; // 0..1
  int h = 3 + (int)round(breathe * 2.0);
  display.fillRoundRect(26, 30, 30, h, 2, SH110X_WHITE);
  display.fillRoundRect(74, 30, 30, h, 2, SH110X_WHITE);

  // two "z"s drifting up-right and fading (simulated by shrinking size)
  display.setTextColor(SH110X_WHITE);
  float p1 = fmod(t, 2200.0) / 2200.0;
  float p2 = fmod(t + 1100.0, 2200.0) / 2200.0;
  display.setTextSize(1);
  display.setCursor(96 - (int)(p1 * 6), 20 - (int)(p1 * 12));
  display.print("z");
  display.setTextSize(1);
  display.setCursor(104 - (int)(p2 * 6), 20 - (int)(p2 * 12));
  display.print("z");
  display.display();
}

// ---- SURPRISED: wide eyes pop in, raised brows, small "o" mouth -----------
static void drawSurprised(unsigned long t) {
  clearScreen();
  float pop = min(1.0f, t / 220.0f);         // pop-in scale over 220ms
  int r = 8 + (int)round(pop * 8.0);
  display.fillCircle(40, 30, r, SH110X_WHITE);
  display.fillCircle(88, 30, r, SH110X_WHITE);
  display.fillCircle(40, 30, r / 3, SH110X_BLACK);
  display.fillCircle(88, 30, r / 3, SH110X_BLACK);
  display.drawFastHLine(22, 12, 16, SH110X_WHITE);
  display.drawFastHLine(90, 12, 16, SH110X_WHITE);
  int mouthR = 4 + (int)round(sin(t / 300.0) * 1.5);
  display.drawCircle(64, 52, mouthR, SH110X_WHITE);
  display.display();
}

// ---- LOVE: heart eyes with a pulsing "heartbeat" scale ---------------------
static void drawHeartEye(int cx, int cy, int scale) {
  display.fillCircle(cx - scale / 2, cy, scale / 2, SH110X_WHITE);
  display.fillCircle(cx + scale / 2, cy, scale / 2, SH110X_WHITE);
  display.fillTriangle(cx - scale, cy + 2, cx + scale, cy + 2, cx, cy + scale + 4, SH110X_WHITE);
}
static void drawLove(unsigned long t) {
  clearScreen();
  float pulse = fabs(sin(t / 300.0));
  int scale = 9 + (int)round(pulse * 3.0);
  drawHeartEye(40, 30, scale);
  drawHeartEye(88, 30, scale);
  display.display();
}

// ---- BATTERY LOW: frame steady, fill segment blinks ------------------------
static void drawBatteryLow(unsigned long t) {
  clearScreen();
  display.drawRect(44, 20, 40, 20, SH110X_WHITE);
  display.fillRect(84, 26, 4, 8, SH110X_WHITE);
  bool blinkOn = (t / 400) % 2 == 0;
  if (blinkOn) display.fillRect(47, 23, 8, 14, SH110X_WHITE);
  display.setTextSize(1);
  display.setTextColor(SH110X_WHITE);
  display.setCursor(28, 46);
  display.print("BATTERY LOW");
  display.display();
}

// ---- CHARGING: fill level rises repeatedly, bolt cut-out -------------------
static void drawCharging(unsigned long t) {
  clearScreen();
  display.drawRect(44, 20, 40, 20, SH110X_WHITE);
  display.fillRect(84, 26, 4, 8, SH110X_WHITE);
  float cyclePos = fmod(t, 1400.0) / 1400.0;      // 0..1
  int fillW = (int)(cyclePos * 34);
  display.fillRect(47, 23, fillW, 14, SH110X_WHITE);
  display.fillTriangle(66, 20, 58, 32, 65, 32, SH110X_BLACK);
  display.fillTriangle(65, 32, 72, 32, 62, 44, SH110X_BLACK);
  display.setTextSize(1);
  display.setTextColor(SH110X_WHITE);
  display.setCursor(32, 46);
  display.print("CHARGING");
  display.display();
}

// ---- BLINK (manual one-shot): eyes close then reopen -----------------------
static void drawBlinkFrame(unsigned long t) {
  clearScreen();
  float half = MANUAL_BLINK_MS / 2.0;
  float closeAmt = t < half ? (t / half) : (1.0 - (t - half) / half);
  closeAmt = constrain(closeAmt, 0.0f, 1.0f);
  int h = 14 - (int)round(closeAmt * 12.0);
  display.fillRoundRect(26, 30, 30, max(2, h), 2, SH110X_WHITE);
  display.fillRoundRect(74, 30, 30, max(2, h), 2, SH110X_WHITE);
  display.display();
}

// Renders whichever expression is active, given elapsed ms.
static void renderFrame(const String& expr, unsigned long t) {
  if (expr == "happy")          drawHappy(t);
  else if (expr == "sad")       drawSad(t);
  else if (expr == "angry")     drawAngry(t);
  else if (expr == "thinking")  drawThinking(t);
  else if (expr == "sleep")     drawSleep(t);
  else if (expr == "surprised") drawSurprised(t);
  else if (expr == "love")      drawLove(t);
  else if (expr == "batteryLow")drawBatteryLow(t);
  else if (expr == "charging")  drawCharging(t);
  else if (expr == "clear")     { clearScreen(); display.display(); }
  else                          drawHappy(t); // fallback
}

// ============================================================================
// PUBLIC API
// ============================================================================

bool facesInit() {
  Wire.begin(OLED_SDA_PIN, OLED_SCL_PIN);
  oledReady = display.begin(OLED_I2C_ADDR, true);
  if (oledReady) {
    display.setRotation(0);
    randomSeed(analogRead(0));

    // --- DIAGNOSTIC SPLASH ---
    // Bypasses all the animated-face drawing code, mirrors the exact same
    // call sequence as the isolated test sketch that was confirmed working
    // (clearDisplay -> setTextSize -> setTextColor -> setCursor -> println
    // -> display). If this doesn't show up on screen, the problem is in the
    // basic display pipeline (wiring/power/timing), not in the animated
    // face-drawing functions below.
    display.clearDisplay();
    display.setTextSize(2);
    display.setTextColor(SH110X_WHITE);
    display.setCursor(10, 20);
    display.println("OTTO");
    display.display();
    Serial.println("[OLED] Diagnostic splash sent to display");
    delay(1500);
    // --- end diagnostic splash ---

    exprStartTime = millis();
    nextIdleBlinkAt = millis() + randomBlinkGap();
    drawHappy(0);
    Serial.println("[OLED] First animated frame (happy) sent to display");
  }
  return oledReady;
}

void facesSetExpression(const String& expr) {
  if (expr == "blink") {
    // Manual blink overlays on top of whatever is currently shown, then
    // automatically restores it - handled inside facesUpdate().
    prevExprBeforeBlink = currentExpr;
    manualBlinkActive = true;
    exprStartTime = millis();
    return;
  }
  currentExpr = expr;
  exprStartTime = millis();
  manualBlinkActive = false;
  idleBlinkActive = false;
  nextIdleBlinkAt = millis() + randomBlinkGap();
}

void facesUpdate() {
  if (!oledReady) return;
  unsigned long now = millis();
  if (now - lastFrameTime < FRAME_INTERVAL_MS) return;
  lastFrameTime = now;

  // --- one-shot manual blink takes priority, then auto-restores ---
  if (manualBlinkActive) {
    unsigned long t = now - exprStartTime;
    if (t >= MANUAL_BLINK_MS) {
      manualBlinkActive = false;
      currentExpr = prevExprBeforeBlink;
      exprStartTime = now;
      nextIdleBlinkAt = now + randomBlinkGap();
    } else {
      drawBlinkFrame(t);
      return;
    }
  }

  // --- idle auto-blink: only for "alive" expressions, not icon screens ---
  bool blinkable = (currentExpr == "happy" || currentExpr == "sad" ||
                    currentExpr == "angry" || currentExpr == "thinking" ||
                    currentExpr == "surprised" || currentExpr == "love");

  if (blinkable) {
    if (!idleBlinkActive && now >= nextIdleBlinkAt) {
      idleBlinkActive = true;
      idleBlinkStartedAt = now;
    }
    if (idleBlinkActive) {
      unsigned long t = now - idleBlinkStartedAt;
      if (t >= IDLE_BLINK_DURATION_MS) {
        idleBlinkActive = false;
        nextIdleBlinkAt = now + randomBlinkGap();
      } else {
        drawBlinkFrame(t < IDLE_BLINK_DURATION_MS / 2 ? t * 2 : MANUAL_BLINK_MS - (IDLE_BLINK_DURATION_MS - t) * 2);
        return;
      }
    }
  }

  renderFrame(currentExpr, now - exprStartTime);
}

String facesGetCurrent() { return currentExpr; }
