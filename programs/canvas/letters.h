// Writing, one stroke at a time.
#pragma once
#include "draw.h"

// Text is plain English, one byte for each letter. A few signs sit above it.
enum { TIMES = 128, DIVIDE, DEGREE, RUPEE, RIGHT, LEFT, TICK, ROOT, SQUARED, PAGES, NEW_PAGE, BELL, BIN };

void letters_make(void);
float letter_wide(u8 c);                                 // as a part of the letter size
float text_wide(const char *s, int n, float size);
struct area letter_draw(struct picture p, float x, float y, float size, u8 c, int hue);
int letter_ahead(float size, int hue);                     // makes one that will be needed, when there is time for it
struct area text_draw(struct picture p, float x, float y, float size, const char *s, int n, int hue);

float letter_way(u8 c);                                  // how far the pen travels to write it
struct area letter_part(struct picture p, float x, float y, float size, u8 c, int hue, float from, float to, struct point *tip);
struct point letter_point(u8 c, float way);              // where the pen is after going so far
static inline float pen_for(float size) { return maxf(1.15f, size * 0.07f); }
