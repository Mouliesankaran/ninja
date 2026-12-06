#pragma once
#include <Arduino.h>
#include "config.h"

// A single step in a non-blocking servo sequence: move `servo` to `angle`
// and hold for `holdMs` before advancing to the next step.
struct ServoStep {
  uint8_t  servo;
  uint8_t  angle;
  uint16_t holdMs;
};

// ---- Wave --------------------------------------------------------------
static const ServoStep SEQ_WAVE[] = {
  { SV_RIGHT_HAND, 150, 300 },
  { SV_RIGHT_HAND,  30, 300 },
  { SV_RIGHT_HAND, 150, 300 },
  { SV_RIGHT_HAND,  30, 300 },
  { SV_RIGHT_HAND,  90, 300 },
};

static const ServoStep SEQ_WAVE_LEFT[] = {
  { SV_LEFT_HAND, 150, 300 },
  { SV_LEFT_HAND,  30, 300 },
  { SV_LEFT_HAND, 150, 300 },
  { SV_LEFT_HAND,  30, 300 },
  { SV_LEFT_HAND,  90, 300 },
};

// ---- Static walk pose (used by the "Walk Pose" preset button) ----------
static const ServoStep SEQ_WALK_POSE[] = {
  { SV_LEFT_LEG,   60, 400 },
  { SV_RIGHT_LEG, 120, 400 },
  { SV_LEFT_WHEEL, 60, 400 },
  { SV_RIGHT_WHEEL,120, 400 },
};

// ---- Dance library (Dance Mode auto-cycles through these) --------------
static const ServoStep SEQ_DANCE_GROOVE[] = {
  { SV_HEAD,        60, 300 },
  { SV_LEFT_HAND,  140, 300 },
  { SV_RIGHT_HAND,  40, 300 },
  { SV_HEAD,       120, 300 },
  { SV_LEFT_HAND,   40, 300 },
  { SV_RIGHT_HAND, 140, 300 },
  { SV_HEAD,        90, 300 },
  { SV_LEFT_HAND,   90, 300 },
  { SV_RIGHT_HAND,  90, 300 },
};

static const ServoStep SEQ_DANCE_ARMSWING[] = {
  { SV_LEFT_HAND,   20, 250 },
  { SV_RIGHT_HAND, 160, 250 },
  { SV_LEFT_HAND,  160, 250 },
  { SV_RIGHT_HAND,  20, 250 },
  { SV_LEFT_HAND,   20, 250 },
  { SV_RIGHT_HAND, 160, 250 },
  { SV_LEFT_HAND,   90, 250 },
  { SV_RIGHT_HAND,  90, 250 },
};

static const ServoStep SEQ_DANCE_HIPWIGGLE[] = {
  { SV_LEFT_LEG,   70, 220 },
  { SV_RIGHT_LEG, 110, 220 },
  { SV_LEFT_LEG,  110, 220 },
  { SV_RIGHT_LEG,  70, 220 },
  { SV_LEFT_LEG,   70, 220 },
  { SV_RIGHT_LEG, 110, 220 },
  { SV_HEAD,       70, 220 },
  { SV_HEAD,      110, 220 },
  { SV_LEFT_LEG,   90, 220 },
  { SV_RIGHT_LEG,  90, 220 },
  { SV_HEAD,       90, 220 },
};

struct SequenceRef {
  const ServoStep* steps;
  uint8_t length;
  const char* name;
};

#define SEQ_LEN(arr) (sizeof(arr) / sizeof(ServoStep))

static const SequenceRef DANCE_LIBRARY[] = {
  { SEQ_DANCE_GROOVE,    SEQ_LEN(SEQ_DANCE_GROOVE),    "groove" },
  { SEQ_DANCE_ARMSWING,  SEQ_LEN(SEQ_DANCE_ARMSWING),  "armswing" },
  { SEQ_DANCE_HIPWIGGLE, SEQ_LEN(SEQ_DANCE_HIPWIGGLE), "hipwiggle" },
};
static const uint8_t DANCE_LIBRARY_SIZE = sizeof(DANCE_LIBRARY) / sizeof(SequenceRef);
