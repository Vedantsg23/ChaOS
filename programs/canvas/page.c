#include "page.h"

struct sheet **sheets;
int sheet_count;
static int sheet_room;
struct paper paper;
struct fresh fresh[64];
int fresh_count;

static void *more(void *old, int have, int want, int each) {   // a longer piece of memory with the same beginning
  void *p = take(want * each);
  if (old) memcpy(p, old, have * each), give(old);
  return p;
}

// ---- the list of pages, and the steps on each

static struct sheet *sheet_at(int slot) {
  for (int i = sheet_count - 1; i >= 0; i--)
    if (sheets[i]->slot == slot) return sheets[i];
  return NULL;
}

static struct sheet *sheet_add(int slot, float w, float h, u32 time) {
  if (sheet_count == sheet_room) sheets = more(sheets, sheet_count, sheet_room = sheet_room * 2 + 16, sizeof *sheets);
  struct sheet *s = sheets[sheet_count++] = take(sizeof *s);
  s->slot = slot, s->w = w, s->h = h, s->made = s->touched = time;
  return s;
}

static int step_add(struct sheet *s, struct step step) {
  if (s->steps == s->room) s->step = more(s->step, s->steps, s->room = s->room * 2 + 32, sizeof *s->step);
  s->step[s->steps] = step;
  if (step.time > s->touched) s->touched = step.time;
  return s->steps++;
}

char owner[32];
u32 hints_known;

void pages_load(void) {
  u8 data[64];
  struct reading r = { 0, data, sizeof data, 0, 0, 0, 0 };
  while (ask(CALL_READ, (u32)&r, 0, 0, 0) == 1) {
    u32 time;
    memcpy(&time, data, 4);
    int size = r.size - 4;
    if (r.slot == 0) {
      if (r.type == DID_NAME) { int n = clamp(size, 0, 31); memcpy(owner, data + 4, n), owner[n] = 0; }
      if (r.type == DID_HINT) hints_known |= 1u << (data[4] & 31);
    } else if (r.type == DID_PAGE) {
      u16 v[2];
      memcpy(v, data + 4, 4);
      if (!sheet_at(r.slot)) sheet_add(r.slot, v[0], v[1], time);
    } else {
      struct sheet *s = sheet_at(r.slot);
      if (s) step_add(s, (struct step){ r.at, time, max(size, 0), r.type, r.flags, NULL });
    }
    r.at = r.next, r.size = sizeof data;
  }
}

const u8 *step_data(struct sheet *s, int i) {
  struct step *q = &s->step[i];
  if (!q->data) {
    u8 *d = take(q->size + 8);
    struct reading r = { q->at, d, q->size + 4, 0, 0, 0, 0 };
    ask(CALL_READ, (u32)&r, 0, 0, 0);
    memmove(d, d + 4, q->size);
    q->data = d;
  }
  return q->data;
}

// Writes a step down for good. This is the only place where anything is kept.
int record(struct sheet *s, int type, int flags, const void *data, int size) {
  static u8 both[16000];
  u32 time = now_wall();
  size = min(size, sizeof both - 4);
  memcpy(both, &time, 4), memcpy(both + 4, data, size);
  struct keep k = { s ? s->slot : 0, type, flags, both, size + 4, 0 };
  if (ask(CALL_KEEP, (u32)&k, 0, 0, 0)) return -1;
  if (!s || type == DID_PAGE) return 0;
  struct step step = { k.at, time, size, type, flags, take(size + 1) };
  memcpy(step.data, data, size);
  return step_add(s, step);
}

struct sheet *sheet_new(float w, float h) {
  int slot = ask(CALL_KEY, 0, KEY_NEW, 0, 0);
  if (slot <= 0) return NULL;
  struct sheet *s = sheet_add(slot, w, h, now_wall());
  u16 v[2] = { w, h };
  record(s, DID_PAGE, 0, v, 4);
  return s;
}

void sheet_throw(struct sheet *s) {
  ask(CALL_KEY, s->slot, KEY_DESTROY, 0, 0);             // without its key nobody can read it again
  for (int i = 0; i < sheet_count; i++)
    if (sheets[i] == s) { memmove(&sheets[i], &sheets[i + 1], (--sheet_count - i) * sizeof *sheets); break; }
  for (int i = 0; i < s->steps; i++) give(s->step[i].data);
  forget(&s->small), give(s->step), give(s->words), give(s);
}

// ---- pens

void pen_start(struct pen *q, float x, float y, float thick, int hue) {
  *q = (struct pen){ { x, y }, { x, y }, 1, thick, hue };
}

static void pen_line(struct paper *p, struct pen *q, struct point a, struct point b, int rubbing) {
  a = to_screen(p, a.x, a.y), b = to_screen(p, b.x, b.y);
  if (rubbing) rub(p->ink, a, b, q->thick * p->k);
  else line(p->ink, a, b, maxf(1, q->thick * p->k), q->hue);
}

// The pen passes halfway between every two points and bends at the points, which
// turns the corners of a shaky hand into curves.
void pen_move(struct paper *p, struct pen *q, float x, float y, int rubbing) {
  struct point c = { x, y }, from = { (q->a.x + q->b.x) / 2, (q->a.y + q->b.y) / 2 }, to = { (q->b.x + x) / 2, (q->b.y + y) / 2 }, last = from;
  float bend = absf(from.x - 2 * q->b.x + to.x) + absf(from.y - 2 * q->b.y + to.y);
  int n = rubbing ? 1 : clamp(1 + (int)(bend / 2.5f), 1, 8);
  for (int i = 1; i <= n; i++) {
    float t = (float)i / n, u = 1 - t;
    struct point next = { u * u * from.x + 2 * u * t * q->b.x + t * t * to.x, u * u * from.y + 2 * u * t * q->b.y + t * t * to.y };
    pen_line(p, q, last, next, rubbing);
    last = next;
  }
  q->a = q->b, q->b = c, q->points++;
}

void pen_end(struct paper *p, struct pen *q, int rubbing) {
  struct point from = { (q->a.x + q->b.x) / 2, (q->a.y + q->b.y) / 2 };
  pen_line(p, q, from, q->b, rubbing);
}

static void stroke_again(struct paper *p, const u8 *d, int size, int flags, int rubbing) {
  i16 at[2];
  memcpy(at, d + 2, 4);
  if (!(flags & GOES_ON)) pen_start(&p->pen, at[0] / 4.0f, at[1] / 4.0f, rubbing ? 46 : pen_thick(d[1]), d[0] % HUES);
  for (int i = 6; i + 1 < size;) {
    int dx = (i8)d[i], dy = (i8)d[i + 1];
    i += 2;
    if (dx == -128 && i + 3 < size) memcpy(at, d + i, 4), i += 4;
    else at[0] += dx, at[1] += dy;
    pen_move(p, &p->pen, at[0] / 4.0f, at[1] / 4.0f, rubbing);
  }
  if (flags & ENDS) pen_end(p, &p->pen, rubbing);
}

// ---- what the computer draws

static void draw_again(struct paper *p, const u8 *d, int size) {
  for (int i = 0; i + 10 <= size;) {
    i16 v[5];
    int hue = d[i + 1] % HUES;
    if (d[i] == 1 && i + 12 <= size) {
      memcpy(v, d + i + 2, 10), i += 12;
      line(p->ink, to_screen(p, v[0] / 4.0f, v[1] / 4.0f), to_screen(p, v[2] / 4.0f, v[3] / 4.0f), maxf(1, v[4] / 16.0f * p->k), hue);
    } else if (d[i] == 2) {
      memcpy(v, d + i + 2, 6);
      int n = min(d[i + 8], size - i - 10);
      struct point q = to_screen(p, v[0] / 4.0f, v[1] / 4.0f);
      text_draw(p->ink, q.x, q.y, v[2] / 16.0f * p->k, (const char *)d + i + 10, n, hue);
      i += 10 + n;
    } else break;
  }
}

// ---- text

struct block *block_by_id(struct paper *p, int id) {
  for (int i = 0; i < p->blocks; i++)
    if (p->block[i].id == id) return &p->block[i];
  return NULL;
}

int block_lines(const struct paper *p, const struct block *b, struct text_line *out, int most) {
  float size = size_of(b), right = p->sheet->w - 36, y = b->y;
  int n = 0, i = 0;
  while (n < most) {
    float x = b->x;
    int from = i, word = -1;
    float word_x = 0;
    while (i < b->n && b->text[i] != '\n') {
      float w = wide_at(b->text[i]) * size;
      if (x + w > right + 0.15f * size && b->text[i] != ' ' && i > from) {
        if (word > from) i = word, x = word_x;           // the last word goes to the next line
        break;
      }
      x += w;
      if (b->text[i++] == ' ') word = i, word_x = x;
    }
    out[n++] = (struct text_line){ from, i, b->x, y, x };
    if (i >= b->n) break;
    if (b->text[i] == '\n') i++;
    y += row_of(b);
    if (i == b->n && b->text[i - 1] == '\n' && n < most) {     // an empty last line is a line too
      out[n++] = (struct text_line){ i, i, b->x, y, b->x };
      break;
    }
  }
  return n;
}

int note_line(const struct text_line *l, int lines, const struct note *n) {
  for (int i = 0; i < lines; i++) if (n->at <= l[i].to) return i;
  return lines - 1;
}

void paper_text(struct paper *p) {
  static struct text_line lines[120];
  wipe(p->text, area(0, 0, p->text.w, p->text.h));
  for (int i = 0; i < p->blocks; i++) {
    struct block *b = &p->block[i];
    int n = block_lines(p, b, lines, COUNT(lines));
    float size = size_of(b);
    for (int l = 0; l < n; l++) {
      float x = lines[l].x;
      for (int c = lines[l].from; c < lines[l].to; c++) {
        u8 ch = b->text[c];
        int wet = 0;
        for (int f = 0; f < fresh_count && p == &paper; f++) wet |= fresh[f].block == b->id && fresh[f].at == c;
        struct point q = to_screen(p, x, lines[l].y);
        if (!wet && ch > ' ' && ch < 0xC0) letter_draw(p->text, q.x, q.y, size * p->k, ch, b->hue);
        x += wide_at(ch) * size;
      }
    }
    for (int k = 0; k < b->notes; k++) {
      int l = note_line(lines, n, &b->note[k]);
      struct point q = to_screen(p, lines[l].end + 0.25f * size, lines[l].y);
      if (!b->note[k].since) text_draw(p->text, q.x, q.y, size * p->k, b->note[k].text, sizeof b->note[k].text, COOL);
    }
  }
}

static void text_again(struct paper *p, const struct step *s, const u8 *d) {
  u16 v[3] = { 0, 0, 0 };
  memcpy(v, d, min(6, s->size));
  if (s->type == DID_BLOCK) {
    if (p->blocks == p->block_room) p->block = more(p->block, p->blocks, p->block_room = p->block_room * 2 + 8, sizeof *p->block);
    struct block *b = &p->block[p->blocks++];
    *b = (struct block){ v[0], (i16)v[1], (i16)v[2], d[6] % HUES, d[7], NULL, 0, 0, { { 0 } }, 0 };
    return;
  }
  struct block *b = block_by_id(p, v[0]);
  if (!b) return;
  int at = min(v[1], b->n);
  if (s->type == DID_PUT) {
    int n = s->size - 4;
    if (b->n + n >= b->room) b->text = more(b->text, b->n, b->room = (b->n + n) * 2 + 24, 1);
    memmove(b->text + at + n, b->text + at, b->n - at);
    memcpy(b->text + at, d + 4, n);
    b->n += n;
    for (int k = 0; k < b->notes; k++)
      if (b->note[k].at > at || (b->note[k].at == at && d[4] != '\n')) b->note[k].at += n;
  } else if (s->type == DID_CUT) {
    int n = min(v[2], b->n - at);
    if (s->flags & GAP) {
      for (int i = at; i < at + n; i++)
        if (b->text[i] != '\n' && (u8)b->text[i] < 0xC0) b->text[i] = gap_for(letter_wide(b->text[i]));
      while (b->n && (u8)b->text[b->n - 1] >= 0xC0) b->n--;      // nothing stands behind it, so there is no gap
    } else {
      memmove(b->text + at, b->text + at + n, b->n - at - n);
      b->n -= n;
      for (int k = 0; k < b->notes; k++)
        if (b->note[k].at > at) b->note[k].at = b->note[k].at >= at + n ? b->note[k].at - n : at;
    }
    for (int k = 0; k < b->notes; k++) b->note[k].at = min(b->note[k].at, b->n);
  } else if (s->type == DID_NOTE) {
    int k = 0, n = min(s->size - 4, 60);
    while (k < b->notes && b->note[k].at != v[1]) k++;
    if (n <= 0) {
      if (k < b->notes) b->note[k] = b->note[--b->notes];
      return;
    }
    if (k == COUNT(b->note)) return;
    if (k == b->notes) b->notes++;
    b->note[k].at = v[1], b->note[k].since = 0;
    memcpy(b->note[k].text, d + 4, n), b->note[k].text[n] = 0;
  }
}

// ---- showing any moment

// Which steps made the page what it is after step `at`? Going back in time is
// itself a step, so the answer isn't simply all of them.
int paper_chain(struct sheet *s, int at, int **list) {
  static int *out, room;
  static u8 *hidden;
  if (room < s->steps + 1) {
    give(out), give(hidden);
    room = s->steps * 2 + 64;
    out = take(room * sizeof *out), hidden = take(room);
  }
  int n = 0;
  for (int i = min(at, s->steps - 1); i >= 0;) {
    if (s->step[i].type == DID_BACK) { i32 to; memcpy(&to, step_data(s, i), 4); i = to < i ? to : i - 1; continue; }
    out[n++] = i--;
  }
  for (int i = 0; i < n / 2; i++) { int t = out[i]; out[i] = out[n - 1 - i], out[n - 1 - i] = t; }
  int swaps = 0;
  for (int i = 0; i < n; i++)
    if (s->step[out[i]].type == DID_SWAP) {
      u32 gone;
      if (!swaps++) memset(hidden, 0, s->steps + 1);
      memcpy(&gone, step_data(s, out[i]), 4);
      for (u32 k = gone; k < (u32)s->steps; k++) {       // a stroke can have several parts
        if (k > gone && !(s->step[k].flags & GOES_ON)) break;
        hidden[k] = 1;
      }
    }
  if (swaps) {
    int m = 0;
    for (int i = 0; i < n; i++) if (!hidden[out[i]]) out[m++] = out[i];
    n = m;
  }
  *list = out;
  return n;
}

static int is_ink(int type) { return type == DID_STROKE || type == DID_RUB || type == DID_DRAWING; }

static u32 mark_of(const int *list, int n) {
  u32 h = 2166136261u;
  for (int i = 0; i < n; i++) h = (h ^ (list[i] + 1)) * 16777619u;
  return h;
}

// A snapshot is the ink with the empty parts left out.
static void snapshot_take(struct paper *p) {
  struct picture q = p->ink;
  int n = q.w * q.h, size = 0;
  for (int pass = 0; pass < 2; pass++) {
    u32 *out = NULL;
    if (pass) {
      if (p->shots == COUNT(p->shot)) {                  // drop every second one; they stay spread out
        for (int i = 0; i < COUNT(p->shot); i++) {
          if (i & 1) p->shot[i / 2] = p->shot[i];
          else give(p->shot[i].runs);
        }
        p->shots /= 2;
      }
      out = take(size * 4);
    }
    int o = 0;
    for (int i = 0; i < n;) {
      int from = i;
      while (i < n && !q.px[i]) i++;
      int skip = i - from, start = i;
      while (i < n && q.px[i]) i++;
      if (out) out[o] = skip, out[o + 1] = i - start, memcpy(out + o + 2, q.px + start, (i - start) * 4);
      o += 2 + i - start;
    }
    size = o;
    if (pass) p->shot[p->shots++] = (struct snapshot){ out, size, p->drawn_count, mark_of(p->drawn, p->drawn_count) };
  }
}

static void snapshot_back(struct paper *p, const struct snapshot *s) {
  wipe(p->ink, area(0, 0, p->ink.w, p->ink.h));
  if (!s) return;
  for (int i = 0, o = 0; o < s->size; o += 2 + s->runs[o + 1]) {
    i += s->runs[o];
    memcpy(p->ink.px + i, s->runs + o + 2, s->runs[o + 1] * 4);
    i += s->runs[o + 1];
  }
}

static void ink_step(struct paper *p, int i, int there_already) {
  struct step *s = &p->sheet->step[i];
  const u8 *d = step_data(p->sheet, i);
  if (there_already) ;
  else if (s->type == DID_DRAWING) draw_again(p, d, s->size);
  else stroke_again(p, d, s->size, s->flags, s->type == DID_RUB);
  if (p->drawn_count == p->drawn_room) p->drawn = more(p->drawn, p->drawn_count, p->drawn_room = p->drawn_room * 2 + 64, sizeof *p->drawn);
  p->drawn[p->drawn_count++] = i;
  if ((s->flags & ENDS) && p->drawn_count >= 24 + (p->shots ? p->shot[p->shots - 1].drawn : 0)) snapshot_take(p);
}

static void forget_blocks(struct paper *p) {
  for (int i = 0; i < p->blocks; i++) give(p->block[i].text);
  p->blocks = 0;
}

void paper_words(struct paper *p, int at) {
  int *list, n = paper_chain(p->sheet, at, &list);
  forget_blocks(p);
  for (int i = 0; i < n; i++) {
    struct step *s = &p->sheet->step[list[i]];
    if (s->type == DID_BLOCK || s->type == DID_PUT || s->type == DID_CUT || s->type == DID_NOTE) text_again(p, s, step_data(p->sheet, list[i]));
  }
}

void paper_show(struct paper *p, int at) {
  int *list, n = paper_chain(p->sheet, at, &list), *ink = take((n + 1) * sizeof *ink), inks = 0;
  for (int i = 0; i < n; i++) if (is_ink(p->sheet->step[list[i]].type)) ink[inks++] = list[i];
  int same = 0;
  while (same < inks && same < p->drawn_count && ink[same] == p->drawn[same]) same++;
  if (same < p->drawn_count) {                           // something has to disappear: start from the last good snapshot
    const struct snapshot *best = NULL;
    for (int i = 0; i < p->shots; i++)
      if (p->shot[i].drawn <= same && p->shot[i].mark == mark_of(ink, p->shot[i].drawn) && (!best || p->shot[i].drawn > best->drawn)) best = &p->shot[i];
    snapshot_back(p, best);
    p->drawn_count = best ? best->drawn : 0;
  }
  for (int i = p->drawn_count; i < inks; i++) ink_step(p, ink[i], 0);
  give(ink);
  paper_words(p, at);
  p->at = at;
  if (p == &paper) fresh_count = 0;
  paper_text(p);
}

static int do_it(struct paper *p, int type, int flags, const void *data, int size, int there_already) {
  if (p->at != p->sheet->steps - 1) {                    // doing something in the past: first say where we are
    i32 to = p->at;
    if (record(p->sheet, DID_BACK, 0, &to, 4) < 0) return -1;
  }
  int i = record(p->sheet, type, flags, data, size);
  if (i < 0) return -1;
  p->at = i;
  if (is_ink(type)) ink_step(p, i, there_already);
  else if (type == DID_BLOCK || type == DID_PUT || type == DID_CUT || type == DID_NOTE) text_again(p, &p->sheet->step[i], data);
  return i;
}
int paper_do(struct paper *p, int type, int flags, const void *data, int size) { return do_it(p, type, flags, data, size, 0); }
int paper_did(struct paper *p, int type, int flags, const void *data, int size) { return do_it(p, type, flags, data, size, 1); }

void paper_open(struct paper *p, struct sheet *s, int w, int h) {
  *p = (struct paper){ .sheet = s, .at = -1 };
  p->k = minf(w / s->w, h / s->h);
  p->x0 = (w - s->w * p->k) / 2, p->y0 = (h - s->h * p->k) / 2;
  p->ink = picture(w, h), p->text = picture(w, h);
  paper_show(p, s->steps - 1);
}

void paper_close(struct paper *p) {
  forget_blocks(p);
  for (int i = 0; i < p->shots; i++) give(p->shot[i].runs);
  give(p->block), give(p->drawn), forget(&p->ink), forget(&p->text);
  *p = (struct paper){ 0 };
}
