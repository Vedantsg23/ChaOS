// Numbers with a point in them, and the few functions we need on them.
#pragma once
#include "types.h"

#define PI 3.14159265f
static inline float rootf(float v) { return __builtin_sqrtf(v); }
static inline float absf(float v) { return v < 0 ? -v : v; }
static inline float minf(float a, float b) { return a < b ? a : b; }
static inline float maxf(float a, float b) { return a > b ? a : b; }
static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static inline float mixf(float a, float b, float t) { return a + (b - a) * t; }
static inline int down(float v) { int i = (int)v; return i - (v < i); }        // to the whole number below
static inline int up(float v) { return -down(-v); }
static inline int nearest(float v) { return down(v + 0.5f); }
static inline float smooth(float from, float to, float v) {                    // 0 before, 1 after, soft between
  v = clampf((v - from) / (to - from), 0, 1);
  return v * v * (3 - 2 * v);
}
static inline float sinf(float a) {
  a = a / (2 * PI);
  a -= down(a + 0.5f);                                                         // -0.5..0.5 of a turn
  float y = 8 * a - 16 * a * absf(a);
  return 0.225f * (y * absf(y) - y) + y;
}
static inline float cosf(float a) { return sinf(a + PI / 2); }
static inline float expf(float v) {                                            // e to the v, for v below 20 or so
  if (v < -30) return 0;
  float r = 1 + v / 256;
  for (int i = 0; i < 8; i++) r *= r;
  return r;
}
