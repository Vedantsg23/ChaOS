// The words and signs around the page.
#include "ui.h"

struct control control[16];
int controls, hovered = -1, hue = GOLD, big = 1, rubbing, help_open, panel_old = 1;
const char *hint_text;
float hint_since, hint_until, sun_at = 1;

static void place(int what, float x, float y, float w, float h, u8 sign, const char *word, const char *help, const char *elsewhere) {
  control[controls++] = (struct control){ area(x, y, w, h), what, sign, word, help, elsewhere };
}

static float pill_wide(float size, u8 sign, const char *word) {
  return (sign ? letter_wide(sign) * size + (*word ? 0.34f * size : 0) : 0) + text_wide(word, 99, size) + 1.3f * size;
}

struct area pill(struct picture p, float x, float y, float size, u8 sign, const char *word, int bright, int measure_only) {
  float w = pill_wide(size, sign, word), h = size * 1.95f, r = h / 2;
  struct area a = area(x, y, w, h);
  if (measure_only) return a;
  struct point last = { x + r, y };
  int tone = bright ? COOL : DIM;
  float thick = maxf(1.1f, size * 0.06f);
  for (int side = 0; side < 2; side++)
    for (int i = 0; i <= 10; i++) {
      float t = PI * (side + i / 10.0f) - PI / 2, cx = side ? x + r : x + w - r;
      struct point q = { cx + cosf(t) * r, y + r + sinf(t) * r };
      line(p, last, q, thick, tone), last = q;
    }
  line(p, last, (struct point){ x + w - r, y }, thick, tone);
  float tx = x + 0.72f * size, ty = y + h / 2 + 0.34f * size;
  if (sign) letter_draw(p, tx, ty, size, sign, COOL), tx += (letter_wide(sign) + 0.34f) * size;
  text_draw(p, tx, ty, size, word, 99, COOL);
  return a;
}

void controls_place(void) {
  float u = on.u, s = on.upright ? 19 * u : 21 * u, y = 18 * u, h = s * 1.95f, x = 20 * u, gap = 10 * u;
  controls = 0;
  int away = scene == FAR_AWAY;
  const struct { int what; u8 sign; const char *word, *help, *elsewhere; } top[] = {
    { PRESS_PAGES, away ? LEFT : PAGES, away ? "Back" : "Pages", "All your pages, day by day.", "Files and folders" },
    { PRESS_NEW, NEW_PAGE, on.upright ? "New" : "New page", "An empty page. The old one stays where it is.", "New file" },
    { PRESS_HELP, '?', on.upright ? "" : "Help", "These words. Press anywhere to close them.", "Help" },
  };
  for (int i = 0; i < 2; i++) {
    float w = pill_wide(s, top[i].sign, top[i].word);
    place(top[i].what, x, y, w, h, top[i].sign, top[i].word, top[i].help, top[i].elsewhere);
    x += w + gap;
  }
  float help = pill_wide(s, top[2].sign, top[2].word);
  place(top[2].what, on.w - 20 * u - help, y, help, h, top[2].sign, top[2].word, top[2].help, top[2].elsewhere);
  if (away) {
    float w = maxf(pill_wide(s, LEFT, "Older"), pill_wide(s, RIGHT, "Newer"));
    place(PRESS_OLDER, 20 * u, on.horizon - 62 * u, w, h, LEFT, "Older", "Fly back to older pages.", "Scroll up");
    place(PRESS_NEWER, on.w - 20 * u - w, on.horizon - 62 * u, w, h, RIGHT, "Newer", "Fly forward again.", "Scroll down");
    return;
  }
  static const char *const colours[] = { "Gold light.", "Pink light.", "Green light.", "Violet light." };
  for (int i = 0; i < 7; i++) {
    float cx = on.upright ? (i + 0.9f) * on.w / 7.8f : 48 * u, cy = on.upright ? on.horizon - 58 * u : (178 + i * 54 + (i > 3 ? 16 : 0) + (i > 5 ? 16 : 0)) * u;
    float r = 26 * u;
    if (i < 4) place(PRESS_HUE + i, cx - r, cy - r, 2 * r, 2 * r, 0, "", colours[i], "Colour");
    else if (i < 6) place(i == 4 ? PRESS_SMALL : PRESS_BIG, cx - r, cy - r, 2 * r, 2 * r, 0, "", i == 4 ? "Small letters, thin lines." : "Big letters, thick lines.", "Font size");
    else place(PRESS_RUB, cx - r, cy - r, 2 * r, 2 * r, 0, "", "Darkness. Move it over something and it's gone.", "Eraser");
  }
}

int control_at(float x, float y) {
  for (int i = 0; i < controls; i++)
    if (inside(grow(control[i].at, 4), x, y)) return i;
  return -1;
}

static void ring(float x, float y, float r, float thick, int tone) {
  for (int i = 0; i < 20; i++)
    line(panel, (struct point){ x + cosf(i * PI / 10) * r, y + sinf(i * PI / 10) * r }, (struct point){ x + cosf((i + 1) * PI / 10) * r, y + sinf((i + 1) * PI / 10) * r }, thick, tone);
}

float centred(struct picture p, float y, float size, const char *text, int n, int tone) {
  float w = text_wide(text, 99, size) - 0.15f * size;
  while (w > p.w * 0.94f) w *= 0.94f, size *= 0.94f;
  text_draw(p, (p.w - w) / 2, y, size, text, n, tone);
  return (p.w - w) / 2;
}

void time_words(u32 t, char *out, int size) {
  int h = t % 86400 / 3600, m = t % 3600 / 60;
  format(out, size, "%d:%02d %s", h % 12 ? h % 12 : 12, m, h < 12 ? "am" : "pm");
}

void panel_draw(void) {
  float u = on.u;
  struct area all = area(0, 0, on.w, on.h);
  panel_old = 0;
  wipe(panel, all);
  controls_place();
  for (int i = 0; i < controls; i++) {
    struct control *c = &control[i];
    int over = i == hovered;
    if (*c->word || c->sign) { pill(panel, c->at.x0, c->at.y0, (on.upright ? 19 : 21) * u, c->sign, c->word, over, 0); continue; }
    float x = (c->at.x0 + c->at.x1) / 2.0f, y = (c->at.y0 + c->at.y1) / 2.0f;
    if (c->what >= PRESS_HUE) {
      int k = c->what - PRESS_HUE, chosen = k == hue && !rubbing;
      glow(panel, all, x, y, (chosen ? 25 : 19) * u, dim(hue_colour[k], chosen ? 0.9f : 0.6f));
      glow(panel, all, x, y, 11 * u, dim(add(hue_colour[k], RGB(120, 120, 110)), chosen ? 1 : 0.75f));
      if (chosen || over) ring(x, y, 21 * u, 1.3f * u, chosen ? COOL : DIM);
    } else if (c->what == PRESS_RUB) {
      ring(x, y, 12 * u, 1.4f * u, rubbing || over ? COOL : DIM);
      line(panel, (struct point){ x - 8 * u, y + 8 * u }, (struct point){ x + 8 * u, y - 8 * u }, 1.4f * u, rubbing || over ? COOL : DIM);
      if (rubbing) ring(x, y, 21 * u, 1.3f * u, COOL);
    } else {
      int b = c->what == PRESS_BIG;
      float size = (b ? 31 : 20) * u;
      letter_draw(panel, x - 0.19f * size, y + 0.25f * size, size, 'a', big == b || over ? COOL : DIM);
      if (big == b) ring(x, y, 21 * u, 1.3f * u, COOL);
    }
  }
  u32 t = now_wall();
  char text[48];
  struct date d = date_of(t);
  if (on.upright) time_words(t, text, sizeof text), centred(panel, 84 * u, 17 * u, text, 99, DIM);
  else {
    time_words(t, text, sizeof text), centred(panel, 40 * u, 22 * u, text, 99, COOL);
    format(text, sizeof text, "%s %d %s", weekdays[d.weekday], d.day, months[d.month - 1]), centred(panel, 62 * u, 15 * u, text, 99, DIM);
  }
}

// ---- hints: one thing at a time, and only until you've done it once

static const char *const hints[] = {
  "Write anything. Just start typing.",
  "Now try a sum:  12 + 5 =",
  "Hold the button down and move. You can draw, too.",
  "Pull the sun back, and your work goes back in time.",
  "Nothing here has to be saved. Switch off whenever you like.",
};
static const char *const for_fingers[COUNT(hints)] = {      // where there is no mouse, and no keyboard until you ask for it
  [0] = "Press Keyboard, and write anything.",
  [2] = "Put a finger down and move. You can draw, too.",
};
static int hint_now = -1;

void hint_done(int n) {
  if (hints_known >> n & 1) return;
  hints_known |= 1u << n;
  u8 b = n;
  record(NULL, DID_HINT, 0, &b, 1);
  if (hint_now == n) hint_now = -1, hint_text = NULL, hint_until = now_s + 1.2f;
}

void say_hint(const char *text, float seconds) { hint_text = text, hint_since = now_s, hint_until = now_s + seconds, hint_now = -2; }

void hint_tick(void) {
  if (hint_now == 4 && now_s - hint_since > 14) hint_done(4);
  if (hint_now == -2 && now_s > hint_until) hint_now = -1, hint_text = NULL, hint_until = now_s + 1;
  if (hint_now != -1 || now_s < hint_until || scene != WRITING) return;
  for (int i = 0; i < COUNT(hints); i++)
    if (!(hints_known >> i & 1)) { hint_now = i, hint_text = fingers && for_fingers[i] ? for_fingers[i] : hints[i], hint_since = now_s; return; }
}

// ---- help: every thing on the screen says what it is

void darken(struct picture p, struct area a, int shift) {
  a = both(a, area(0, 0, p.w, p.h));
  u32 keep = (0xFF >> shift) * 0x010101;
  for (int y = a.y0; y < a.y1; y++)
    for (int x = a.x0; x < a.x1; x++) p.px[y * p.w + x] = p.px[y * p.w + x] >> shift & keep;
}

static void explain(float x, float y, float fx, float fy, const char *help, const char *elsewhere, float size, int from_right) {
  // from the thing to its words
  float w = text_wide(help, 99, size);
  if (from_right) x -= w;
  line(frame, (struct point){ fx, fy }, (struct point){ from_right ? x + w + 8 : x - 8, y - size * 0.3f }, 1.2f, DIM);
  text_draw(frame, x, y, size, help, 99, COOL);
  char other[80];
  format(other, sizeof other, "On other computers: %s", elsewhere);
  text_draw(frame, from_right ? x + w - text_wide(other, 99, size * 0.72f) : x, y + size * 1.15f, size * 0.72f, other, 99, DIM);
}

void help_draw(void) {
  float u = on.u, s = (on.upright ? 17 : 20) * u;
  darken(frame, area(0, 0, on.w, on.h), 2);
  shine_part(frame, 0, 0, panel, area(0, 0, on.w, on.h), 0.8f);
  float row = 128 * u;
  for (int i = 0; i < controls; i++) {
    struct control *c = &control[i];
    float cx = (c->at.x0 + c->at.x1) / 2.0f, cy = (c->at.y0 + c->at.y1) / 2.0f;
    if (on.upright) {
      if (c->what >= PRESS_HUE && c->what != PRESS_HUE + 1) continue;
      const char *help = c->what == PRESS_HUE + 1 ? "Four colours of light." : c->help;
      explain(40 * u, row, cx, c->at.y0 > on.h / 2 ? c->at.y0 : c->at.y1, help, c->elsewhere, s * 0.9f, 0), row += 62 * u;
    } else if (c->at.y0 < 60 * u) {
      explain(cx < on.w / 2 ? 190 * u : on.w - 30 * u, row, cx, c->at.y1, c->help, c->elsewhere, s, cx > on.w / 2);
      row += i == 1 ? -28 * u : 56 * u;
      if (i == 1) row = 128 * u + 112 * u;
    } else if (c->what >= PRESS_HUE) {
      if (c->what == PRESS_HUE + 1) explain(110 * u, cy + 30 * u, c->at.x1, cy + 25 * u, "Your light. Four colours to write and draw with.", c->elsewhere, s, 0);
    } else if (c->what < PRESS_OLDER || c->what > PRESS_NEWER) explain(110 * u, cy + 4 * u, c->at.x1, cy, c->help, c->elsewhere, s, 0);
  }
  struct point sun = horizon_at(sun_x(sun_at));
  explain(on.w - 40 * u, on.horizon - 58 * u, sun.x, sun.y - 18 * u, scene == WRITING ? "The sun is the time. Pull it back, and your work goes back." : "Pull the sun back to see older pages.", "Undo, Ctrl + Z", s, 1);
  centred(frame, on.horizon + 66 * u, 17 * u, "Warm light is you. Cool light is the computer.", 99, COOL);
}

// ---- the sun and the lights on the horizon

int sun_near(float x, float y) {
  struct point p = horizon_at(sun_x(sun_at));
  float dx = x - p.x, dy = y - p.y;
  if (dx * dx + dy * dy < 1500 * on.u * on.u) return 1;
  return x > on.sun_from - 20 && x < on.sun_to + 20 && absf(y - horizon_at(x).y) < 15 * on.u;
}

// Everything you did is a small light on the horizon. It's faint until it's on
// the disk, which takes a moment, and then it's bright.
extern u32 kept_until;
void sun_marks(void) {
  if (scene != WRITING || !paper.sheet) return;
  int n = paper.sheet->steps, each = n / 150 + 1;
  for (int i = 0; i < n; i += each) {
    struct point p = horizon_at(sun_x((i + 0.5f) / n));
    int kept = paper.sheet->step[i].at < kept_until, ahead = i > paper.at;
    glow(frame, area(0, 0, on.w, on.h), p.x, p.y - 1, (kept ? 4.6f : 3) * on.u, dim(kept ? RGB(255, 236, 200) : RGB(90, 120, 170), ahead ? 0.35f : 0.9f));
  }
}
