// What you can press, and what the parts of the canvas share.
#pragma once
#include "page.h"
#include "../../lib/helper.h"

enum { BEGINNING, WRITING, FAR_AWAY };                   // FAR_AWAY: all pages, floating
extern int scene;
extern struct picture frame, panel;                      // the next picture on the screen; the words and signs around the page
extern int panel_old;                                    // the panel has to be drawn again
extern float now_s, pointer_x, pointer_y;
extern int pointer_down, calm;                           // calm: no movement for its own sake
extern int fingers;                                      // a screen to touch instead of a mouse

enum { PRESS_NONE, PRESS_PAGES, PRESS_NEW, PRESS_HELP, PRESS_OLDER, PRESS_NEWER, PRESS_SMALL, PRESS_BIG, PRESS_RUB, PRESS_HUE };
struct control { struct area at; int what; u8 sign; const char *word, *help, *elsewhere; };
extern struct control control[16];
extern int controls, hovered;
extern int hue, big, rubbing;

void controls_place(void);
int control_at(float x, float y);
void panel_draw(void);
struct area pill(struct picture p, float x, float y, float size, u8 sign, const char *word, int bright, int measure_only);
float centred(struct picture p, float y, float size, const char *text, int n, int hue);      // gives back where it starts
void darken(struct picture p, struct area a, int shift);

// A few words in the middle, one at a time.
void say_hint(const char *text, float seconds);
void hint_done(int number);
void hint_tick(void);
void help_draw(void);
extern int help_open;
extern const char *hint_text;
extern float hint_since, hint_until;

// The sun.
extern float sun_at;
void sun_marks(void);
int sun_near(float x, float y);

// All pages, far away.
void far_enter(void);
void far_draw(float dt);
int far_press(float x, float y);                         // a page was pressed: its number, or -1
void far_move(float by);
void far_to(float sun);
void far_key(u8 c);
struct area far_place(struct sheet *s);
extern int far_throw;                                    // the page that may be thrown away, if you say yes; or -1
void page_go(struct sheet *s);
void page_new(void);
void time_words(u32 seconds, char *out, int size);
