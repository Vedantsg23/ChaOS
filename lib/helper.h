// What the canvas and its helpers say to each other. A helper sees one line of
// writing or one stroke at a time, and answers every question, even if it has
// nothing to say.
#pragma once
#include "program.h"
#include "real.h"

enum {
  ASK_LINE = MSG_FIRST,    // struct asked_line
  ASK_STROKE,              // struct asked_stroke
  ANSWER                   // struct answer
};
struct asked_line {
  u32 ticket, now;         // now: seconds since 1970, local time
  u16 above, size;         // where the line starts in the text: what comes before is the lines above it
  char text[];
};
struct asked_stroke { u32 ticket, points; struct { float x, y; } at[]; };

enum { NOTHING, NOTE, OFFER_BELL, OFFER_DRAWING, OFFER_SHAPE };
struct answer {
  u32 ticket, kind, when, size;
  char text[64];           // a note is written behind the line; an offer waits to be pressed
  u8 data[];               // a drawing, or the points of a neat shape
};

extern int helper_line(const struct asked_line *q, struct answer *a);       // each helper has its own
extern int helper_stroke(const struct asked_stroke *q, struct answer *a);

// The same items the canvas keeps, in page units counted from the line.
void put_line(struct answer *a, float x0, float y0, float x1, float y1, float thick, int hue);
void put_word(struct answer *a, float x, float y, float size, int hue, const char *text);

// dates
struct date { int year, month, day, weekday; };        // month 1..12, weekday 0 is Sunday
struct date date_of(u32 seconds);
int days_to(int year, int month, int day);             // since 1970
int days_in(int year, int month);
extern const char *const months[12], *const weekdays[7];

// reading a line word by word
struct words { const char *at, *end; };
int word_next(struct words *w, char *out, int size);   // letters only, or digits only, or one sign; small letters
int month_named(const char *word);                     // 1..12, or 0
