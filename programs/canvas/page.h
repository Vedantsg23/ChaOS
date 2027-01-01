// Pages. A page isn't a picture, and it isn't a file: it's the list of everything
// you did on it. To show it at any moment of its life, do the first so many
// things again.
#pragma once
#include "sky.h"

enum {                                                   // what can be done; the numbers are on people's disks, never change one
  DID_PAGE = 1,      // u16 w, h                         a new page
  DID_STROKE,        // u8 hue, thick; i16 x, y; then steps of i8 or i16
  DID_RUB,           // the same
  DID_BLOCK,         // u16 id; i16 x, y; u8 hue, big    a place where writing starts
  DID_PUT,           // u16 id, at; letters              typed
  DID_CUT,           // u16 id, at, n                    letters gone; GAP: their place stays empty
  DID_BACK,          // u32 step                         back to how it was after that step
  DID_NOTE,          // u16 id, at; letters              the computer's answer, behind letter number `at`
  DID_DRAWING,       // lines and words, see put_line in lib/helper.c       the computer drew something
  DID_SWAP,          // u32 step                         a stroke gives way to the neat one that follows
  DID_BELL,          // u32 when; letters                ring a bell
  DID_RUNG,          // u32 when                         it has rung, or isn't wanted any more
  DID_NAME = 40,     // letters                          what the owner is called
  DID_HINT,          // u8 number                        which hints were understood already
};
enum { GOES_ON = 1, ENDS = 2, ACTION = 4, GAP = 8 };     // flags; ACTION: the first step of something you'd call one thing

struct step { u32 at, time; u16 size; u8 type, flags; u8 *data; };
struct sheet {
  int slot;
  float w, h;                                            // in page units; on a screen of 1024 x 768 one unit is one point
  u32 made, touched;
  struct step *step;
  int steps, room;
  struct picture small;                                  // as it looks from far away
  int small_at;                                          // the number of steps when that was made
  char *words;                                           // all that's written on it, to search in
};
extern struct sheet **sheets;                            // oldest first
extern int sheet_count;

struct note { u16 at; char text[62]; u32 since; };    // since: when the computer began to write it; 0: it's done
struct block { u16 id; float x, y; u8 hue, big; char *text; int n, room; struct note note[12]; int notes; };
struct text_line { int from, to; float x, y, end; };     // letters from..to-1, the line they stand on, and where they end

static inline float pen_thick(int big) { return big ? 6.5f : 3; }
struct pen { struct point a, b; int points; float thick; int hue; };
struct snapshot { u32 *runs; int size, drawn; u32 mark; };
struct paper {                                           // a page as it looks at one moment
  struct sheet *sheet;
  int at;                                                // the step it shows; -1 is the empty page
  float k, x0, y0;                                       // from page units to points on the screen
  struct picture ink, text;
  struct block *block;
  int blocks, block_room;
  int *drawn, drawn_count, drawn_room;                   // the steps that are in the ink
  struct pen pen;
  struct snapshot shot[20];
  int shots;
};
extern struct paper paper;                               // the page in front of you

void pages_load(void);                                   // reads the log: what pages are there
struct sheet *sheet_new(float w, float h);
void sheet_throw(struct sheet *s);
const u8 *step_data(struct sheet *s, int i);
int record(struct sheet *s, int type, int flags, const void *data, int size);

void paper_open(struct paper *p, struct sheet *s, int w, int h);
void paper_close(struct paper *p);
void paper_show(struct paper *p, int at);
int paper_do(struct paper *p, int type, int flags, const void *data, int size);     // do something new on it
int paper_did(struct paper *p, int type, int flags, const void *data, int size);    // the same, but it's in the ink already
int paper_chain(struct sheet *s, int at, int **list);    // the steps that made it what it is at this moment
void paper_words(struct paper *p, int at);               // only finds out what is written, draws nothing
void paper_text(struct paper *p);                        // writes all text again
static inline struct point to_screen(const struct paper *p, float x, float y) { return (struct point){ p->x0 + x * p->k, p->y0 + y * p->k }; }
static inline struct point to_page(const struct paper *p, float x, float y) { return (struct point){ (x - p->x0) / p->k, (y - p->y0) / p->k }; }

struct block *block_by_id(struct paper *p, int id);
int note_line(const struct text_line *l, int lines, const struct note *n);       // behind which line it stands
int block_lines(const struct paper *p, const struct block *b, struct text_line *out, int most);
static inline float size_of(const struct block *b) { return b->big ? 44 : 27; }
static inline float row_of(const struct block *b) { return b->big ? 62 : 40; }
static inline u8 gap_for(float wide) { return 0xC0 + clamp((int)((wide - 0.17f) * 72), 0, 63); }
static inline float gap_wide(u8 c) { return (c - 0xC0) / 72.0f + 0.17f; }
static inline float wide_at(u8 c) { return c >= 0xC0 ? gap_wide(c) : letter_wide(c); }

// Letters that are being written at this moment; they aren't in the text yet.
struct fresh { u16 block, at; u32 since; };
extern struct fresh fresh[64];
extern int fresh_count;

// Strokes as they are kept: whole numbers of a quarter of a unit.
void pen_start(struct pen *q, float x, float y, float thick, int hue);
void pen_move(struct paper *p, struct pen *q, float x, float y, int rubbing);
void pen_end(struct paper *p, struct pen *q, int rubbing);

extern char owner[32];
extern u32 hints_known;
