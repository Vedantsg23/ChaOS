// All your pages, far away. Every day is a row that floats in space, and the
// older it is the further back it stands. Nobody has to give a page a name.
#include "ui.h"

struct row { int first, count; u32 day; int more; };     // more: the same day goes on from the row in front
static struct row *rows;
static int row_count, hovered_page = -1, hovered_bin;
static float cam, cam_to, entered;
static char looking[32];
int far_throw = -1;

static int page_of(int row, int i) { return rows[row].first + i; }

void far_enter(void) {
  int most = on.upright ? 2 : 4;
  give(rows);
  rows = take((sheet_count + 1) * sizeof *rows);
  row_count = 0;
  for (int end = sheet_count; end > 0;) {                // newest first
    u32 day = sheets[end - 1]->made / 86400;
    int n = 0;
    while (n < most && end - n > 0 && sheets[end - 1 - n]->made / 86400 == day) n++;
    rows[row_count] = (struct row){ end - n, n, day, row_count && rows[row_count - 1].day == day };
    row_count++, end -= n;
  }
  looking[0] = 0, far_throw = -1, entered = now_s, hovered_page = -1;
  cam = cam_to = 0;
  for (int r = 0; r < row_count; r++)
    for (int i = 0; i < rows[r].count; i++)
      if (sheets[page_of(r, i)] == paper.sheet) cam = cam_to = r;
}

static int matches(struct sheet *s) {
  if (!looking[0]) return 1;
  if (!s->words) {                                       // everything typed on it, in small letters
    struct paper p = { .sheet = s, .at = -1 };
    paper_words(&p, s->steps - 1);
    int total = 1;
    for (int i = 0; i < p.blocks; i++) total += p.block[i].n + 1;
    char *o = s->words = take(total);
    for (int i = 0; i < p.blocks; i++) {
      for (int k = 0; k < p.block[i].n; k++) { u8 c = p.block[i].text[k]; *o++ = c >= 0xC0 || c == '\n' ? ' ' : c >= 'A' && c <= 'Z' ? c + 32 : c; }
      *o++ = ' ';
    }
    paper_close(&p);
  }
  int n = strlen(looking);
  for (const char *w = s->words; *w; w++) if (!strncmp(w, looking, n)) return 1;
  return 0;
}

static struct area place(int row, int i) {
  float d = row - cam, near = 1 / (1 + 0.72f * maxf(d, -0.9f)), u = on.u;
  float w = (on.upright ? 240 : 206) * u * near, h = w * (paper.sheet ? paper.sheet->h / paper.sheet->w : 0.75f);
  float x = on.w / 2 + (i - (rows[row].count - 1) / 2.0f) * (w + 26 * u * near), y = on.h * (on.upright ? 0.62f : 0.6f) - (1 - near) * on.h * 0.56f;
  return (struct area){ nearest(x - w / 2), nearest(y - h / 2), nearest(x + w / 2), nearest(y + h / 2) };
}

struct area far_place(struct sheet *s) {
  for (int r = 0; r < row_count; r++)
    for (int i = 0; i < rows[r].count; i++) if (sheets[page_of(r, i)] == s) return place(r, i);
  return area(on.w / 2 - 50, on.h / 2, 100, 75);
}

static void small_picture(struct sheet *s) {             // how the page looks from here
  struct paper p;
  paper_open(&p, s, on.w / 2, on.h / 2);
  for (int i = 0; i < p.ink.w * p.ink.h; i++) p.ink.px[i] = add(p.ink.px[i], p.text.px[i]);
  forget(&s->small);
  int w = (on.upright ? 240 : 206) * on.u;
  s->small = shrunk(p.ink, w, w * on.h / on.w);
  s->small_at = s->steps;
  paper_close(&p);
}

static void border(struct area a, int tone) {
  struct point p[4] = { { a.x0, a.y0 }, { a.x1, a.y0 }, { a.x1, a.y1 }, { a.x0, a.y1 } };
  for (int i = 0; i < 4; i++) line(frame, p[i], p[(i + 1) % 4], 1.1f, tone);
}

static struct area bin_of(struct area a) { int s = 34 * on.u; return area(a.x1 - s, a.y0, s, s); }

void far_draw(float dt) {
  float u = on.u;
  cam += (cam_to - cam) * minf(1, dt * 7);
  sun_at = row_count > 1 ? 1 - clampf(cam / (row_count - 1), 0, 1) : 1;
  int made = 0;
  hovered_page = -1, hovered_bin = 0;
  for (int r = 0; r < row_count; r++)                    // which one is the pointer on? the nearest row wins
    for (int i = 0; i < rows[r].count && hovered_page < 0 && hovered < 0; i++) {
      struct area a = place(r, i);
      if (r - cam > -0.5f && inside(a, pointer_x, pointer_y)) hovered_page = page_of(r, i), hovered_bin = inside(bin_of(a), pointer_x, pointer_y);
    }
  for (int r = row_count - 1; r >= 0; r--) {             // from the back to the front
    float d = r - cam, seen = smooth(-0.75f, -0.2f, d) * smooth(9, 5, d) * smooth(0, 0.4f, now_s - entered), near = 1 / (1 + 0.72f * maxf(d, -0.9f));
    if (seen <= 0.02f) continue;
    for (int i = 0; i < rows[r].count; i++) {
      struct sheet *s = sheets[page_of(r, i)];
      struct area a = place(r, i);
      int found = matches(s), over = hovered_page == page_of(r, i);
      if (is_empty(both(a, area(0, 0, on.w, on.h)))) continue;
      darken(frame, a, found ? 2 : 1);
      if ((!s->small.px || s->small_at != s->steps) && !made) small_picture(s), made = 1;       // one in every frame is enough
      float bright = seen * (found ? 0.45f + 0.55f * near : 0.12f) * (over ? 1.25f : 1);
      if (s->small.px) shine_fit(frame, a, s->small, area(0, 0, on.w, on.h), minf(1, bright));
      if (found) border(a, over ? COOL : DIM);
      if (found && near > 0.5f) {
        char t[24];
        time_words(s->made, t, sizeof t);
        text_draw(frame, a.x0 + 2 * u, a.y1 + 20 * u * near, 15 * u * near, t, 99, s == paper.sheet ? GOLD : DIM);
      }
      if (over && found) {
        struct area b = bin_of(a);
        letter_draw(frame, b.x0 + 8 * u, b.y0 + 24 * u, 20 * u, BIN, hovered_bin ? ROSE : DIM);
      }
    }
    if (!rows[r].more && near > 0.2f) {
      char t[48];
      struct date day = date_of(rows[r].day * 86400);
      u32 today = now_wall() / 86400;
      if (rows[r].day == today) format(t, sizeof t, "Today");
      else if (rows[r].day + 1 == today) format(t, sizeof t, "Yesterday");
      else format(t, sizeof t, "%s %d %s", weekdays[day.weekday], day.day, months[day.month - 1]);
      struct area a = place(r, 0);
      text_draw(frame, a.x0, a.y0 - 10 * u * near, 23 * u * maxf(near, 0.45f), t, 99, near > 0.8f ? COOL : DIM);
    }
  }
  char t[64];
  if (looking[0]) format(t, sizeof t, "Looking for  %s", looking), centred(frame, 108 * u, 27 * u, t, 99, COOL);
  else if (!row_count) centred(frame, on.h * 0.45f, 27 * u, "No pages yet.", 99, COOL);
  else if (sheet_count > 3) centred(frame, 108 * u, 18 * u, "Type a word to find a page", 99, DIM);
}

int far_press(float x, float y) {
  if (hovered_page < 0) return -1;
  if (hovered_bin) { far_throw = hovered_page; return -1; }
  return hovered_page;
}

void far_move(float by) { cam_to = clampf(nearest(cam_to + by), 0, max(0, row_count - 1)); }
void far_to(float sun) { cam_to = (1 - sun) * max(0, row_count - 1); }

void far_key(u8 c) {
  int n = strlen(looking);
  if (c == 8) { if (n) looking[n - 1] = 0; }
  else if (c >= ' ' && c < 127 && n < 30) looking[n] = c >= 'A' && c <= 'Z' ? c + 32 : c, looking[n + 1] = 0;
  for (int r = 0; looking[0] && r < row_count; r++)      // fly to the first row that has it
    for (int i = 0; i < rows[r].count; i++) if (matches(sheets[page_of(r, i)])) { cam_to = r; return; }
}
