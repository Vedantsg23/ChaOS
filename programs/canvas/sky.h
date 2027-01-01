// The night sky everything floats in, the planet below it, and the sun that
// shows what time it is in your work.
#pragma once
#include "letters.h"

struct layout {
  float u;                                               // one point on a screen of 1024 x 768
  int w, h, upright;                                     // upright: taller than wide, like a phone
  float horizon, radius, middle;                         // the edge of the planet is a part of a big circle
  float sun_from, sun_to;                                // how far the sun can go
};
extern struct layout on;
extern struct picture sky;                               // as it is right now, sun included

void sky_make(int w, int h);
struct point horizon_at(float x);                        // the point on the edge above x
void sky_light(float sun, float strength);               // where the sun stands: 0 at the left, 1 at the right
static inline float sun_x(float at) { return mixf(on.sun_from, on.sun_to, at); }

// Sparks: what things are made of before they are things.
void spark_add(float x, float y, float vx, float vy, float life, u32 colour);
void spark_burst(float x, float y, int n, float speed, u32 colour);
void sparks_move(float seconds);
void sparks_show(struct picture p);
int sparks_alive(void);
void towns_show(struct picture p, float seconds);
void dust_show(struct picture p, float seconds, float px, float py);

// The beginning: chaos, then order. Gives back 0 once it's over.
void beginning_make(void);
int beginning_show(struct picture p, float seconds);
