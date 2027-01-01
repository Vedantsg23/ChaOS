// Pictures made of light: everything you see is added to a night sky.
#pragma once
#include "../../lib/program.h"
#include "../../lib/real.h"

struct picture { u32 *px; int w, h; };
struct area { int x0, y0, x1, y1; };                     // x1 and y1 are just outside
struct point { float x, y; };

static inline struct area area(int x, int y, int w, int h) { return (struct area){ x, y, x + w, y + h }; }
static inline int is_empty(struct area a) { return a.x0 >= a.x1 || a.y0 >= a.y1; }
static inline int inside(struct area a, float x, float y) { return x >= a.x0 && x < a.x1 && y >= a.y0 && y < a.y1; }
struct area both(struct area a, struct area b);          // where they overlap
struct area around(struct area a, struct area b);        // what holds the two
static inline struct area grow(struct area a, int by) { return (struct area){ a.x0 - by, a.y0 - by, a.x1 + by, a.y1 + by }; }

#define RGB(r, g, b) ((u32)(r) << 16 | (u32)(g) << 8 | (u32)(b))
struct picture picture(int w, int h);
void forget(struct picture *p);
void wipe(struct picture p, struct area a);
u32 add(u32 a, u32 b);                                   // two lights together
u32 dim(u32 c, float by);

void shine(struct picture to, const struct picture a, const struct picture b, const struct picture c, const struct picture d);   // to = a + b + c + d
void shine_part(struct picture to, int x, int y, struct picture from, struct area clip, float strength);   // added, at a place
void shine_fit(struct picture to, struct area where, struct picture from, struct area clip, float strength);   // added, smaller or larger
struct picture shrunk(struct picture from, int w, int h);

// Light itself. Warm is the person, cool is the computer.
enum { GOLD, ROSE, LIME, VIOLET, COOL, DIM, HUES };
extern const u32 hue_colour[HUES];
struct area line(struct picture p, struct point a, struct point b, float thick, int hue);      // the brighter of old and new
struct area rub(struct picture p, struct point a, struct point b, float wide);                 // darkness, with a soft edge
void glow(struct picture p, struct area clip, float x, float y, float r, u32 colour);          // a soft ball, added
void spark(struct picture p, float x, float y, u32 colour);                                    // a single point, added

float noise(float x, float y, u32 seed);                 // 0..1, smooth, the same every time
float cloud(float x, float y, int layers, u32 seed);     // several noises, each finer than the last
static inline float chance(void) { return (random() & 0xFFFF) / 65536.0f; }
