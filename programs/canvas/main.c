// The canvas: the program you see. It listens to your hands, writes down what
// you do, asks the helpers about it, and draws the next picture.
#include "ui.h"

int scene = BEGINNING, pointer_down, calm, fingers;
struct picture frame, panel;
float now_s, pointer_x, pointer_y;
u32 kept_until;
static struct screen screen;
static union { struct message m; u8 room[MESSAGE_MAX + 64]; } box;
static float beginning_since, last_input;

// ---- what the hand is doing

enum { IDLE, PRESSED, DRAWING, RUBBING, SUN, BUSY };
static int doing = IDLE;
static struct point press_at;
static float press_since;
static struct { int block, at; float x, y; } caret = { -1, 0, 0, 0 };     // block -1: an empty place
static float caret_since;

static void caret_home(void) {
  caret.block = -1, caret.at = 0;
  caret.x = on.upright ? 34 : 112, caret.y = on.upright ? 170 : 176;
  for (int i = 0; i < paper.blocks; i++) {               // below what's written already
    static struct text_line l[120];
    struct block *b = &paper.block[i];
    int n = block_lines(&paper, b, l, COUNT(l));
    if (l[n - 1].y + row_of(b) > caret.y) caret.y = l[n - 1].y + row_of(b), caret.x = b->x;
  }
  if (caret.y > paper.sheet->h - 130) caret.y = on.upright ? 170 : 176, caret.x = paper.sheet->w * 0.55f;
}

// Everything that was light and is dark now turns into sparks.
static struct picture before;
static void remember(void) {
  if (!before.px) before = picture(on.w, on.h);
  for (int i = 0, n = on.w * on.h; i < n; i++) before.px[i] = paper.ink.px[i] | paper.text.px[i];
}
static void sparks_from_change(int most) {
  if (calm) return;
  int n = on.w * on.h, left = most;
  for (int i = random() % 11; i < n && left > 0; i += 11) {
    u32 was = before.px[i], is = paper.ink.px[i] | paper.text.px[i];
    int a = (was >> 16 & 255) + (was >> 8 & 255), b = (is >> 16 & 255) + (is >> 8 & 255);
    if (a < 260 || a - b < 180) continue;
    float t = chance() * 2 * PI, v = (20 + 110 * chance()) * on.u;
    spark_add(i % on.w, i / on.w, cosf(t) * v, sinf(t) * v - 20 * on.u, 0.5f + chance(), dim(was & 0xFFFFFF, 0.9f)), left--;
  }
}

// ---- bells

static struct bell { struct sheet *sheet; u32 when; char text[72]; } bells[24];
static int bell_count, ringing = -1;
static float ringing_since;
static u32 tone;

static void tone_now(u32 hertz) { if (hertz != tone) ask(CALL_TONE, tone = hertz, 0, 0, 0); }

static void bells_forget(struct sheet *s, u32 when) {    // when 0: all of this page
  for (int k = 0; k < bell_count; k++) {
    if (bells[k].sheet != s || (when && bells[k].when != when)) continue;
    if (ringing == k) ringing = -1, tone_now(0);
    else if (ringing == bell_count - 1) ringing = k;     // the last one moves to this place
    bells[k--] = bells[--bell_count];
  }
}

static void bells_of(struct sheet *s) {
  int *list, n = paper_chain(s, s->steps - 1, &list);
  for (int i = 0; i < n; i++) {
    struct step *q = &s->step[list[i]];
    if (q->type != DID_BELL && q->type != DID_RUNG) continue;
    u32 when;
    const u8 *d = step_data(s, list[i]);
    memcpy(&when, d, 4);
    if (q->type == DID_BELL && bell_count < COUNT(bells)) {
      struct bell *b = &bells[bell_count++];
      int k = min(q->size - 4, sizeof b->text - 1);
      *b = (struct bell){ s, when, "" };
      memcpy(b->text, d + 4, k), b->text[k] = 0;
    } else bells_forget(s, when);
  }
}

static void bell_quiet(void) {
  tone_now(0);
  if (ringing < 0) return;
  struct bell b = bells[ringing];
  int now = paper.sheet == b.sheet && paper.at == paper.sheet->steps - 1;
  record(b.sheet, DID_RUNG, 0, &b.when, 4);
  if (now) paper.at++;
  bells_forget(b.sheet, b.when);
}

static void bell_tick(void) {
  u32 wall = now_wall();
  for (int i = 0; i < bell_count && ringing < 0; i++)
    if (bells[i].when <= wall) ringing = i, ringing_since = now_s;
  if (ringing < 0) return;
  float t = now_s - ringing_since;
  int part = (int)(t * 8) % 12;
  tone_now(t < 60 && part < 6 ? (part & 1 ? 1568 : 2093) : 0);
}

// ---- helpers

static struct helper { const char *name; u32 pid; float again, heard; int owes; } helpers[] = { { .name = "sums" }, { .name = "bell" }, { .name = "calendar" }, { .name = "shapes" } };   // owes: answers
enum { SUMS, BELLS, CALENDAR, SHAPES, HELPERS };
static struct asked { u32 ticket; int block, at, waiting; char note[64]; int note_from; float since; } asked[12];
static struct offer { int kind, block, at, stroke; char text[64]; u32 when; u8 *data; int size; struct area place; float since; } offers[6];
static int offer_count, hovered_offer = -1;
static u32 next_ticket = 1;
static struct soon { int block, at; float due; } soon[8];      // lines to ask about in a moment; due 0: nothing
static int start_of(const struct block *b, int at) { at = min(at, b->n); while (at > 0 && b->text[at - 1] != '\n') at--; return at; }

static void offer_drop(int i) { give(offers[i].data), offers[i] = offers[--offer_count]; }
static void offers_drop_all(void) { while (offer_count) offer_drop(0); }

static int put_question(int h, u32 type, const void *q, u32 size) {
  if (!helpers[h].pid || send(helpers[h].pid, type, q, size)) return 0;
  if (!helpers[h].owes++) helpers[h].heard = now_s;
  return 1;
}

// Asks about the line of writing that has letter `at` in it.
static void ask_about(int block, int at) {
  struct block *b = block_by_id(&paper, block);
  static u8 out[sizeof(struct asked_line) + 4000];
  struct asked_line *q = (void *)out;
  if (!b) return;
  int from = start_of(b, at), to = min(at, b->n);
  while (to < b->n && b->text[to] != '\n') to++;
  int start = max(0, from - 3000);
  if (to - start > 3900) return;
  q->now = now_wall(), q->above = from - start, q->size = to - start;
  for (int i = start; i < to; i++) q->text[i - start] = (u8)b->text[i] >= 0xC0 ? ' ' : b->text[i];
  for (int i = 0; i < offer_count; i++) if (offers[i].block == block && offers[i].at >= from && offers[i].at <= to + 1) offer_drop(i--);
  struct asked *a = &asked[0];
  for (int i = 0; i < COUNT(asked); i++) {
    if (asked[i].ticket && asked[i].block == block && asked[i].at == to) asked[i].ticket = 0;
    if (!asked[i].ticket) a = &asked[i];
  }
  *a = (struct asked){ next_ticket++, block, to, 0, "", 9, now_s };
  q->ticket = a->ticket;
  for (int h = 0; h < SHAPES; h++) a->waiting += put_question(h, ASK_LINE, q, sizeof *q + q->size);
  if (!a->waiting) a->ticket = 0;
}

// All have answered: write the answer behind the line, if it isn't there yet.
static void settle(struct asked *a) {
  a->ticket = 0;
  struct block *b = block_by_id(&paper, a->block);
  if (!b || paper.at != paper.sheet->steps - 1) return;
  const char *old = "";
  for (int i = 0; i < b->notes; i++) if (b->note[i].at == a->at) old = b->note[i].text;
  if (!strcmp(old, a->note)) return;
  struct { u16 id, at; char text[64]; } v = { a->block, a->at, "" };
  int n = strlen(a->note);
  memcpy(v.text, a->note, n);
  if (*old) remember();
  paper_do(&paper, DID_NOTE, 0, &v, 4 + n);
  for (int i = 0; i < b->notes; i++) if (b->note[i].at == a->at && n) b->note[i].since = now_ms() | 1;
  paper_text(&paper);
  if (*old) sparks_from_change(60);
  if (n) hint_done(1);
}

static void answered(u32 from, const struct answer *a, u32 size) {
  if (size < sizeof *a) return;
  int who = 0;
  while (who < HELPERS && helpers[who].pid != from) who++;
  if (who == HELPERS) return;
  helpers[who].heard = now_s, helpers[who].owes = max(0, helpers[who].owes - 1);
  for (int i = 0; i < COUNT(asked); i++) {
    struct asked *q = &asked[i];
    if (!q->ticket || q->ticket != a->ticket) continue;
    if (a->kind == NOTE && who < q->note_from) memcpy(q->note, a->text, 63), q->note[63] = 0, q->note_from = who;
    if (a->kind >= OFFER_BELL && q->block >= -1 && offer_count < COUNT(offers) && sizeof *a + a->size <= size + (a->kind == OFFER_BELL ? a->size : 0)) {
      int known = 0;                                     // a bell that hangs already isn't offered again
      for (int k = 0; k < bell_count; k++) known |= a->kind == OFFER_BELL && bells[k].when == a->when && bells[k].sheet == paper.sheet;
      if (!known) {
        struct offer *o = &offers[offer_count++];
        *o = (struct offer){ a->kind, q->block, q->at, q->block < 0 ? q->at : -1, "", a->when, NULL, 0, { 0, 0, 0, 0 }, now_s };
        memcpy(o->text, a->text, 63);
        if (a->kind != OFFER_BELL) o->data = take(a->size + 4), memcpy(o->data, a->data, a->size), o->size = a->size;
      }
    }
    if (--q->waiting <= 0) { if (q->block >= 0) settle(q); else q->ticket = 0; }
  }
}

static void helper_gone(int i, const char *how) {
  static char text[80];
  helpers[i].pid = 0, helpers[i].owes = 0, helpers[i].again = now_s + 0.6f;
  format(text, sizeof text, "The helper \"%s\" %s. A new one is coming.", helpers[i].name, how);
  say_hint(text, 4);
  for (int k = 0; k < COUNT(asked); k++) asked[k].ticket = 0;
}

static void helper_died(const struct died *d) {
  for (int i = 0; i < HELPERS; i++) if (helpers[i].pid == d->pid) helper_gone(i, "fell over");
}

static void helpers_tick(void) {
  for (int i = 0; i < HELPERS; i++)                      // one that hasn't answered for three seconds hangs
    if (helpers[i].pid && helpers[i].owes && now_s - helpers[i].heard > 3) {
      u32 pid = helpers[i].pid;
      helper_gone(i, "doesn't answer");
      ask(CALL_STOP, pid, 0, 0, 0);
    }
  for (int i = 0; i < HELPERS; i++)
    if (!helpers[i].pid && now_s >= helpers[i].again) {
      char name[12] = "";
      memcpy(name, helpers[i].name, strlen(helpers[i].name));
      helpers[i].pid = ask(CALL_START, (u32)name, 0, 0, 0);
      helpers[i].again = now_s + 2;
    }
  for (int i = 0; i < COUNT(asked); i++)                 // a helper that hangs doesn't hold up the others
    if (asked[i].ticket && now_s - asked[i].since > 0.8f) { if (asked[i].block >= 0 && asked[i].note[0]) settle(&asked[i]); else asked[i].ticket = 0; }
  for (int i = 0; i < COUNT(soon); i++) {
    if (!soon[i].due || now_s < soon[i].due) continue;
    int block = soon[i].block, at = soon[i].at;
    soon[i].due = 0;
    struct block *b = block_by_id(&paper, block);
    if (!b) continue;
    ask_about(block, at);
    int below[12], n = 0;                                // a total further down may have changed as well
    while (at < b->n && b->text[at] != '\n') at++;
    for (int k = 0; k < b->notes; k++) if (b->note[k].at > at) below[n++] = b->note[k].at;
    for (int k = 0; k < n; k++) ask_about(block, below[k]);
  }
}

static void ask_soon(int block, int at, float after) {
  struct block *b = block_by_id(&paper, block);
  if (!b) return;
  int use = 0;
  for (int i = 0; i < COUNT(soon); i++) {
    if (!soon[i].due) use = i;
    else if (soon[i].block == block && start_of(b, soon[i].at) == start_of(b, at)) { use = i; break; }      // the same line again
  }
  soon[use] = (struct soon){ block, at, now_s + after + 0.001f };
}

static void offer_take(int i) {
  struct offer o = offers[i];
  offers[i].data = NULL;
  offer_drop(i);
  if (o.kind == OFFER_BELL) {
    struct block *b = block_by_id(&paper, o.block);
    struct { u32 when; char text[72]; } v = { o.when, "" };
    int n = 0;
    if (b) {
      int from = min(o.at, b->n);
      while (from > 0 && b->text[from - 1] != '\n') from--;
      for (int k = from; k < o.at && k < b->n && n < 70; k++) v.text[n++] = (u8)b->text[k] >= 0xC0 ? ' ' : b->text[k];
    }
    paper_do(&paper, DID_BELL, ACTION, &v, 4 + n);
    bell_count = 0;
    for (int k = 0; k < sheet_count; k++) bells_of(sheets[k]);
    char when[32];
    static char text[64];
    time_words(o.when, when, sizeof when);
    format(text, sizeof text, "A bell will ring at %s.", when);
    say_hint(text, 4);
  } else if (o.kind == OFFER_DRAWING) {
    struct block *b = block_by_id(&paper, o.block);
    static struct text_line l[120];
    if (b) {                                             // below the line it belongs to
      int n = block_lines(&paper, b, l, COUNT(l)), k = 0;
      while (k < n - 1 && o.at > l[k].to) k++;
      for (int p = 0; p + 10 <= o.size;) {
        i16 v[4];
        memcpy(v, o.data + p + 2, 8);
        v[0] += b->x * 4, v[1] += l[k].y * 4;
        if (o.data[p] == 1) v[2] += b->x * 4, v[3] += l[k].y * 4;
        memcpy(o.data + p + 2, v, 8);
        p += o.data[p] == 1 ? 12 : 10 + o.data[p + 8];
      }
    }
    paper_do(&paper, DID_DRAWING, ACTION, o.data, o.size);
  } else if (o.kind == OFFER_SHAPE && o.stroke >= 0 && o.stroke < paper.sheet->steps) {
    u32 gone = o.stroke;
    const u8 *d = step_data(paper.sheet, o.stroke);
    static u8 v[1200];
    const float *p = (const float *)o.data;
    int n = o.size / 8, size = 6;
    remember();
    record(paper.sheet, DID_SWAP, ACTION, &gone, 4);
    v[0] = d[0], v[1] = d[1];
    i16 at[2] = { p[0] * 4, p[1] * 4 };
    memcpy(v + 2, at, 4);
    for (int i = 1; i < n && size < 1190; i++) {
      i16 to[2] = { p[2 * i] * 4, p[2 * i + 1] * 4 };
      v[size] = 128, v[size + 1] = 0, memcpy(v + size + 2, to, 4), size += 6;
    }
    record(paper.sheet, DID_STROKE, ENDS, v, size);
    paper_show(&paper, paper.sheet->steps - 1);
    sparks_from_change(200);
  }
  give(o.data);
  panel_old = 1;
}

// ---- typing

static struct point letter_place(struct block *b, int at) {
  static struct text_line l[120];
  int n = block_lines(&paper, b, l, COUNT(l)), k = 0;
  while (k < n - 1 && at >= l[k + 1].from) k++;
  float x = l[k].x;
  for (int i = l[k].from; i < at && i < l[k].to; i++) x += wide_at(b->text[i]) * size_of(b);
  return (struct point){ x, l[k].y };
}

static void type_letter(u8 c) {
  struct block *b = caret.block >= 0 ? block_by_id(&paper, caret.block) : NULL;
  static float last;
  int action = now_s - last > 1.2f || c == ' ' || c == '\n' ? ACTION : 0;
  last = now_s;
  if (!b) {
    if (c == '\n') { caret.y += big ? 62 : 40; return; }
    int id = 1;
    for (int i = 0; i < paper.sheet->steps; i++) if (paper.sheet->step[i].type == DID_BLOCK) id++;
    struct { u16 id; i16 x, y; u8 hue, big; } v = { id, caret.x, caret.y, hue, big };
    paper_do(&paper, DID_BLOCK, ACTION, &v, 8);
    caret.block = id, caret.at = 0;
    b = block_by_id(&paper, id);
    if (!b) return;
    action = 0;
  }
  if (letter_place(b, caret.at).y + (c == '\n' ? row_of(b) : 0) > paper.sheet->h - 96) {
    say_hint("This page is full. Press \"New page\" for the next one.", 4);
    return;
  }
  struct { u16 id, at; u8 c; u8 pad; } put = { b->id, caret.at, c, 0 };
  if (caret.at < b->n && (u8)b->text[caret.at] >= 0xC0 && c != '\n') {          // writing into a gap fills it
    u16 cut[3] = { b->id, caret.at, 1 };
    paper_do(&paper, DID_CUT, action, cut, 6), action = 0;
  }
  paper_do(&paper, DID_PUT, action, &put, 5);
  b = block_by_id(&paper, caret.block);
  for (int i = 0; i < fresh_count; i++) if (fresh[i].block == b->id && fresh[i].at >= caret.at) fresh[i].at++;
  if (c > ' ' && !calm && fresh_count < COUNT(fresh)) fresh[fresh_count++] = (struct fresh){ b->id, caret.at, now_ms() };
  caret.at++;
  caret_since = now_s;
  paper_text(&paper);
  ask_soon(b->id, caret.at - (c == '\n'), c == '=' || c == '\n' ? 0 : 0.35f);
  if (b->n > 5) hint_done(0);
}

static void type_back(void) {
  struct block *b = caret.block >= 0 ? block_by_id(&paper, caret.block) : NULL;
  if (!b || !caret.at) return;
  u16 cut[3] = { b->id, caret.at - 1, 1 };
  u8 c = b->text[caret.at - 1];
  struct point q = letter_place(b, caret.at - 1);
  q = to_screen(&paper, q.x, q.y);
  if (c > ' ' && c < 0xC0 && !calm)
    for (int i = 0; i < 16; i++) {
      struct point p = letter_point(c, letter_way(c) * i / 15);
      float size = size_of(b) * paper.k, t = chance() * 2 * PI, v = (15 + 70 * chance()) * on.u;
      spark_add(q.x + p.x * size, q.y - p.y * size, cosf(t) * v, sinf(t) * v, 0.35f + 0.5f * chance(), hue_colour[b->hue]);
    }
  paper_do(&paper, DID_CUT, 0, cut, 6);
  for (int i = 0; i < fresh_count; i++) {
    if (fresh[i].block != b->id || fresh[i].at < caret.at - 1) continue;
    if (fresh[i].at == caret.at - 1) fresh[i--] = fresh[--fresh_count];
    else fresh[i].at--;
  }
  caret.at--, caret_since = now_s;
  paper_text(&paper);
  ask_soon(b->id, caret.at, 0.35f);
}

static void caret_to(float x, float y) {                 // x and y in page units
  static struct text_line l[120];
  for (int i = 0; i < paper.blocks; i++) {
    struct block *b = &paper.block[i];
    int n = block_lines(&paper, b, l, COUNT(l));
    for (int k = 0; k < n; k++) {
      if (y < l[k].y - size_of(b) * 0.95f || y > l[k].y + size_of(b) * 0.4f || x < l[k].x - 14 || x > l[k].end + 26) continue;
      float at = l[k].x;
      int c = l[k].from;
      for (; c < l[k].to; c++) {
        float w = wide_at(b->text[c]) * size_of(b);
        if (x < at + w / 2) break;
        at += w;
      }
      caret.block = b->id, caret.at = c, caret_since = now_s;
      return;
    }
  }
  float size = big ? 44 : 27, best = 22;
  caret.block = -1, caret.x = clampf(x, 8, paper.sheet->w - 60), caret.y = clampf(y + size * 0.3f, size, paper.sheet->h - 40), caret_since = now_s;
  float want = caret.y;
  for (int i = 0; i < paper.blocks; i++) {               // close to a line that's there: stand on the same line
    int n = block_lines(&paper, &paper.block[i], l, COUNT(l));
    for (int k = 0; k < n; k++) if (absf(l[k].y - want) < best) best = absf(l[k].y - want), caret.y = l[k].y;
  }
}

// ---- drawing and rubbing

static struct { u8 data[900]; int size, parts, first; i16 x, y; float since; } out;
static struct pen hand;
static struct { float x, y; } trail[1200];
static int trail_count;

static void out_begin(float x, float y) {
  out.x = nearest(x * 4), out.y = nearest(y * 4);
  out.data[0] = hue, out.data[1] = big;
  memcpy(out.data + 2, &out.x, 2), memcpy(out.data + 4, &out.y, 2);
  out.size = 6, out.since = now_s;
}

static void out_flush(int ends) {                        // in parts, so that a power cut takes only the last moment
  int i = paper_did(&paper, rubbing ? DID_RUB : DID_STROKE, (out.parts ? GOES_ON : ACTION) | (ends ? ENDS : 0), out.data, out.size);
  if (!out.parts++) out.first = i;
  out_begin(out.x / 4.0f, out.y / 4.0f);
}

static void out_point(float x, float y) {
  i16 nx = nearest(x * 4), ny = nearest(y * 4);
  int dx = nx - out.x, dy = ny - out.y;
  if (dx > -128 && dx < 128 && dy > -129 && dy < 128) out.data[out.size++] = dx, out.data[out.size++] = dy;
  else out.data[out.size++] = 128, out.data[out.size++] = 0, memcpy(out.data + out.size, &nx, 2), memcpy(out.data + out.size + 2, &ny, 2), out.size += 4;
  out.x = nx, out.y = ny;
  if (trail_count < COUNT(trail)) trail[trail_count].x = x, trail[trail_count++].y = y;
}

static void rub_letters(struct point a, struct point b) {
  static struct text_line l[120];
  float dx = b.x - a.x, dy = b.y - a.y, per = dx * dx + dy * dy > 0 ? 1 / (dx * dx + dy * dy) : 0;
  int changed = 0;
  for (int i = 0; i < paper.blocks; i++) {
    struct block *q = &paper.block[i];
    int n = block_lines(&paper, q, l, COUNT(l)), from = -1, to = -1, notes = 0;
    float size = size_of(q);
    for (int k = 0; k < n; k++) {
      float x = l[k].x;
      for (int c = l[k].from; c < l[k].to; c++) {
        float w = wide_at(q->text[c]) * size, cx = x + w * 0.42f - a.x, cy = l[k].y - size * 0.27f - a.y;
        float t = clampf((cx * dx + cy * dy) * per, 0, 1), ex = cx - t * dx, ey = cy - t * dy;
        if ((u8)q->text[c] > ' ' && (u8)q->text[c] < 0xC0 && ex * ex + ey * ey < (23 + size * 0.12f) * (23 + size * 0.12f)) { if (from < 0) from = c; to = c + 1; }
        x += w;
      }
      for (int m = 0; m < q->notes; m++) {               // rubbing out the computer's answer
        if (note_line(l, n, &q->note[m]) != k) continue;
        float nx = l[k].end + 0.25f * size, nw = text_wide(q->note[m].text, 99, size), cy = l[k].y - size * 0.27f - b.y;
        if (b.x > nx && b.x < nx + nw && absf(cy) < 24) notes = m + 1;
      }
    }
    if (from >= 0 || notes) { if (!changed++) remember(); }
    if (notes) {
      u16 v[2] = { q->id, q->note[notes - 1].at };
      paper_do(&paper, DID_NOTE, GOES_ON, v, 4);
    }
    if (from >= 0) {
      u16 v[3] = { q->id, from, to - from };
      paper_do(&paper, DID_CUT, GAP | GOES_ON, v, 6);
      if (caret.block == q->id) caret.at = min(caret.at, q->n);
      ask_soon(q->id, min(from, q->n), 0.5f);
    }
  }
  if (changed) fresh_count = 0, paper_text(&paper), sparks_from_change(140);
}

static void draw_to(float x, float y) {
  struct point q = to_page(&paper, x, y);
  float dx = q.x - hand.b.x, dy = q.y - hand.b.y;
  if (dx * dx + dy * dy < (rubbing ? 9 : 2.2f)) return;
  out_point(q.x, q.y);
  q = (struct point){ out.x / 4.0f, out.y / 4.0f };
  if (rubbing) {
    struct point a = hand.b;
    if (!calm) remember();
    pen_move(&paper, &hand, q.x, q.y, 1);
    if (!calm) sparks_from_change(40);
    rub_letters(a, q);
  } else {
    pen_move(&paper, &hand, q.x, q.y, 0);
    if (!calm && chance() < 0.7f) spark_burst(x, y, 1, 90 * on.u, hue_colour[hue]);
  }
  if (out.size > 700) out_flush(0);
}

static void drawing_tick(void) {                         // also while the hand rests in the middle of a line
  if ((doing == DRAWING || doing == RUBBING) && out.size > 6 && now_s - out.since > 0.12f) out_flush(0);
}

static void draw_begin(float x, float y) {
  struct point q = to_page(&paper, x, y);
  out.parts = 0, trail_count = 0;
  out_begin(q.x, q.y);
  trail[0].x = q.x, trail[0].y = q.y, trail_count = 1;
  pen_start(&hand, out.x / 4.0f, out.y / 4.0f, rubbing ? 46 : pen_thick(big), hue);
  if (rubbing) rub_letters(q, q);
  fresh_count = 0;
}

static void draw_end(void) {
  pen_end(&paper, &hand, rubbing);
  out_flush(1);
  if (rubbing) return;
  hint_done(2);
  static u8 b[sizeof(struct asked_stroke) + sizeof trail];
  struct asked_stroke *q = (void *)b;
  for (int i = 0; i < offer_count; i++) if (offers[i].kind == OFFER_SHAPE) offer_drop(i--);
  if (trail_count < 6) return;
  struct asked *a = &asked[0];
  for (int i = 0; i < COUNT(asked); i++) if (!asked[i].ticket) a = &asked[i];
  *a = (struct asked){ next_ticket++, -1, out.first, 1, "", 9, now_s };
  q->ticket = a->ticket, q->points = trail_count;
  memcpy(q->at, trail, trail_count * 8);
  if (!put_question(SHAPES, ASK_STROKE, q, sizeof *q + trail_count * 8)) a->ticket = 0;
}

// ---- time travel

static void time_to(int at) {
  at = clamp(at, -1, paper.sheet->steps - 1);
  while (at >= 0 && at < paper.sheet->steps - 1 && (paper.sheet->step[at + 1].flags & GOES_ON)) at++;      // not in the middle of a stroke
  while (at >= 0 && at < paper.sheet->steps - 1 && paper.sheet->step[at].type == DID_SWAP) at++;
  if (at == paper.at) return;
  int back = at < paper.at;
  if (back) remember();
  paper_show(&paper, at);
  if (back) sparks_from_change(260);
  offers_drop_all();
  caret_home();
}

static void time_step_back(void) {                       // one thing less, as Ctrl + Z does elsewhere
  int i = paper.at;
  while (i > 0 && !(paper.sheet->step[i].flags & ACTION)) i--;
  time_to(i - 1);
}

static void sun_to(float x) {
  sun_at = clampf((x - on.sun_from) / (on.sun_to - on.sun_from), 0, 1);
  if (scene == FAR_AWAY) { far_to(sun_at); return; }
  if (sun_at > 0.985f) sun_at = 1;
  time_to(nearest(sun_at * paper.sheet->steps) - 1);
}

// ---- moving between pages

static struct { float since; int out; struct area place; struct picture whole; } zoom;

static void whole_page(void) {
  if (!zoom.whole.px) zoom.whole = picture(on.w, on.h);
  for (int i = 0, n = on.w * on.h; i < n; i++) zoom.whole.px[i] = add(paper.ink.px[i], paper.text.px[i]);
}

static void page_leave(void) {
  offers_drop_all(), fresh_count = 0;
  memset(soon, 0, sizeof soon);
  for (int i = 0; i < COUNT(asked); i++) asked[i].ticket = 0;
}

static void go_far(void) {
  page_leave();
  whole_page();
  scene = FAR_AWAY, hovered = -1, panel_old = 1;
  far_enter();
  zoom.since = now_s, zoom.out = 1, zoom.place = far_place(paper.sheet);
}

void page_go(struct sheet *s) {
  page_leave();
  struct area from = scene == FAR_AWAY ? far_place(s) : area(on.w * 0.4f, on.h * 0.4f, on.w / 5, on.h / 5);
  if (paper.sheet != s || paper.at != s->steps - 1) {
    if (paper.sheet) paper_close(&paper);
    paper_open(&paper, s, on.w, on.h);
  }
  whole_page();
  give(s->words), s->words = NULL;
  scene = WRITING, sun_at = 1, hovered = -1, panel_old = 1, rubbing = 0;
  caret_home();
  zoom.since = now_s, zoom.out = 0, zoom.place = from;
}

void page_new(void) {
  // An empty page is as good as a new one.
  struct sheet *s = sheet_count && !sheets[sheet_count - 1]->steps ? sheets[sheet_count - 1] : sheet_new(on.w / on.u, on.h / on.u);
  if (!s) { say_hint("There is no room for another page. Throw one away first.", 5); return; }
  page_go(s);
}

static void page_throw(int i) {
  struct sheet *s = sheets[i];
  struct area a = far_place(s);
  if (!calm) for (int k = 0; k < 500; k++) spark_burst(a.x0 + chance() * (a.x1 - a.x0), a.y0 + chance() * (a.y1 - a.y0), 1, 160 * on.u, k & 1 ? hue_colour[COOL] : hue_colour[GOLD]);
  bells_forget(s, 0);
  int here = paper.sheet == s;
  if (here) paper_close(&paper);
  sheet_throw(s);
  if (here) {
    struct sheet *n = sheet_count ? sheets[sheet_count - 1] : sheet_new(on.w / on.u, on.h / on.u);
    paper_open(&paper, n, on.w, on.h);
    whole_page();
  }
  far_enter();
  zoom.since = -9;
}

static void page_throw_by(int slot, u32 made) {          // both have to be right, because a slot is used again
  struct sheet *s = NULL, *next = NULL;
  for (int i = 0; i < sheet_count; i++) if (sheets[i]->slot == slot && sheets[i]->made == made) s = sheets[i];
  if (!s) return;
  if (scene == FAR_AWAY) page_go(paper.sheet);
  bells_forget(s, 0);
  int here = paper.sheet == s;
  if (here) page_leave(), paper_close(&paper);
  sheet_throw(s);
  if (!here) return;
  for (int i = 0; i < sheet_count; i++) if (!next || sheets[i]->touched >= next->touched) next = sheets[i];
  if (!next) next = sheet_new(on.w / on.u, on.h / on.u);
  if (scene == BEGINNING) paper_open(&paper, next, on.w, on.h), caret_home();
  else page_go(next);
}

// ---- pressing things

static struct area yes_at, no_at;

static void press_control(int what) {
  if (what >= PRESS_HUE) hue = what - PRESS_HUE, rubbing = 0;
  else switch (what) {
    case PRESS_PAGES: if (scene == FAR_AWAY) page_go(paper.sheet); else go_far(); break;
    case PRESS_NEW: page_new(); break;
    case PRESS_HELP: help_open = 1; break;
    case PRESS_OLDER: far_move(1); break;
    case PRESS_NEWER: far_move(-1); break;
    case PRESS_SMALL: big = 0, rubbing = 0; break;
    case PRESS_BIG: big = 1, rubbing = 0; break;
    case PRESS_RUB: rubbing = !rubbing; break;
  }
  panel_old = 1;
}

static void pointer_pressed(float x, float y) {
  if (scene == BEGINNING) { beginning_since = -100; doing = BUSY; return; }
  if (help_open) { help_open = 0, doing = BUSY; return; }
  if (ringing >= 0) { if (inside(yes_at, x, y)) bell_quiet(); doing = BUSY; return; }
  if (far_throw >= 0) {
    if (inside(yes_at, x, y)) { int i = far_throw; far_throw = -1; page_throw(i); }
    else if (inside(no_at, x, y)) far_throw = -1;
    doing = BUSY;
    return;
  }
  int c = control_at(x, y);
  if (c >= 0) { press_control(control[c].what), doing = BUSY; return; }
  if (sun_near(x, y)) { doing = SUN, sun_to(x); return; }
  if (scene == FAR_AWAY) {
    int i = far_press(x, y);
    doing = BUSY;
    if (i >= 0) page_go(sheets[i]);
    return;
  }
  for (int i = 0; i < offer_count; i++) if (inside(grow(offers[i].place, 4), x, y)) { offer_take(i), doing = BUSY; return; }
  press_at = (struct point){ x, y }, press_since = now_s;
  if (rubbing) doing = RUBBING, draw_begin(x, y);
  else doing = PRESSED;
}

static void pointer_moved(float x, float y) {
  if (doing == PRESSED) {
    float dx = x - press_at.x, dy = y - press_at.y;
    if (dx * dx + dy * dy < 16 * on.u * on.u) return;
    doing = DRAWING;
    draw_begin(press_at.x, press_at.y);
  }
  if (doing == DRAWING || doing == RUBBING) draw_to(x, y);
  else if (doing == SUN) sun_to(x);
  else {
    int h = scene == BEGINNING || far_throw >= 0 || ringing >= 0 ? -1 : control_at(x, y);
    if (h != hovered) hovered = h, panel_old = 1;
    hovered_offer = -1;
    for (int i = 0; i < offer_count; i++) if (inside(grow(offers[i].place, 4), x, y)) hovered_offer = i;
  }
}

static void pointer_released(void) {
  if (doing == PRESSED) {
    struct point q = to_page(&paper, press_at.x, press_at.y);
    caret_to(q.x, q.y);
  } else if (doing == DRAWING || doing == RUBBING) draw_end();
  else if (doing == SUN) { if (scene == WRITING && paper.at < paper.sheet->steps - 1) hint_done(3); }
  doing = IDLE;
}

// ---- keys

static const char plain_keys[] = "\0\0331234567890-=\b\tqwertyuiop[]\n\0asdfghjkl;'`\0\\zxcvbnm,./\0*\0 ";
static const char shift_keys[] = "\0\033!@#$%^&*()_+\b\tQWERTYUIOP{}\n\0ASDFGHJKL:\"~\0|ZXCVBNM<>?\0*\0 ";

static void key(const struct key_event *k) {
  static int shift, ctrl, caps;
  if (k->code == 0x2A || k->code == 0x36) { if (!k->extended) shift = k->down; return; }
  if (k->code == 0x1D) { ctrl = k->down; return; }
  if (!k->down) return;
  if (k->code == 0x3A) { caps = !caps; return; }
  if (scene == BEGINNING) { beginning_since = -100; if (k->code == 1 || k->code == 0x1C) return; }
  if (help_open) { help_open = 0; return; }
  if (ringing >= 0) { if (k->code == 1 || k->code == 0x1C || k->code == 0x39) bell_quiet(); return; }
  if (far_throw >= 0) { if (k->code == 1) far_throw = -1; return; }
  if (k->code == 0x3B) { help_open = 1; return; }        // F1, as elsewhere
  if (k->extended) {
    struct block *b = caret.block >= 0 ? block_by_id(&paper, caret.block) : NULL;
    switch (k->code) {
      case 0x48: if (scene == FAR_AWAY) far_move(1); else if (b) { struct point q = letter_place(b, caret.at); caret_to(q.x, q.y - row_of(b) - 8); } return;
      case 0x50: if (scene == FAR_AWAY) far_move(-1); else if (b) { struct point q = letter_place(b, caret.at); caret_to(q.x, q.y + row_of(b) - 8); } return;
      case 0x4B: if (b && caret.at) caret.at--, caret_since = now_s; return;
      case 0x4D: if (b && caret.at < b->n) caret.at++, caret_since = now_s; return;
      case 0x53: if (b && caret.at < b->n) caret.at++, type_back(); return;
      case 0x1C: case 0x35: break;                       // Enter and / on the number keys
      default: return;
    }
  }
  u8 c = 0;
  if (k->code >= 0x47 && k->code <= 0x53 && !k->extended) c = "789-456+1230."[k->code - 0x47];
  else if (k->code < sizeof plain_keys - 1) {
    c = shift ? shift_keys[k->code] : plain_keys[k->code];
    if (caps && ((c | 32) >= 'a' && (c | 32) <= 'z')) c ^= 32;
  }
  if (ctrl) { if ((c | 32) == 'z' && scene == WRITING) time_step_back(); return; }
  if (!c) return;
  if (scene == FAR_AWAY) { if (c == 27) page_go(paper.sheet); else far_key(c); return; }
  if (c == 27) return;
  if (c == '\b') type_back();
  else if (c == '\t') for (int i = 0; i < 4; i++) type_letter(' ');
  else type_letter(c);
}

static void told(const char *line) {                     // from the website, over the serial line
  if (!strncmp(line, "calm ", 5)) calm = line[5] == '1';
  else if (!strncmp(line, "hue ", 4)) hue = clamp(line[4] - '0', 0, 3), rubbing = 0, panel_old = 1;
  else if (!strncmp(line, "size ", 5)) big = line[5] == '1', panel_old = 1;
  else if (!strcmp(line, "new")) {
    if (scene != BEGINNING) page_new();
    if (paper.sheet && !paper.sheet->steps) say("page %d %u", paper.sheet->slot, paper.sheet->made);
  }
  else if (!strncmp(line, "throw ", 6)) {                // its slot, and when it was made
    u32 v[2] = { 0, 0 };
    for (int k = 0, i = 6; line[i] && k < 2; i++) { if (line[i] == ' ') k++; else v[k] = v[k] * 10 + line[i] - '0'; }
    page_throw_by(v[0], v[1]);
  }
  else if (!strcmp(line, "pages")) { if (scene == WRITING) go_far(); }
  else if (!strcmp(line, "back")) { if (scene == FAR_AWAY) page_go(paper.sheet); }
  else if (!strcmp(line, "skip")) beginning_since = -100;
  else if (!strcmp(line, "end")) { if (paper.blocks) caret.block = paper.block[paper.blocks - 1].id, caret.at = paper.block[paper.blocks - 1].n; }
  else if (!strcmp(line, "read") && paper.sheet) {       // for the tests: what is on the page?
    for (int i = 0; i < paper.blocks; i++) {
      struct block *b = &paper.block[i];
      for (int k = 0; k < b->n || !k; k += 120) {
        char part[130];
        int n = clamp(b->n - k, 0, 120);
        for (int c = 0; c < n; c++) part[c] = b->text[k + c] == '\n' ? '|' : (u8)b->text[k + c] >= 0xC0 ? '_' : b->text[k + c];
        part[n] = 0;
        say("text %d.%d \"%s\"", i, k, part);
      }
      for (int k = 0; k < b->notes; k++) say("note %d at %d \"%s\"", i, b->note[k].at, b->note[k].text);
    }
    for (int i = 0; i < offer_count; i++) say("offer at %d %d \"%s\"", (offers[i].place.x0 + offers[i].place.x1) / 2, (offers[i].place.y0 + offers[i].place.y1) / 2, offers[i].text);
    if (ringing >= 0) say("ringing \"%s\"", bells[ringing].text);
    u32 sum = 0;
    for (int i = 0, n = on.w * on.h; i < n; i++) sum = sum * 31 + paper.ink.px[i];
    say("steps %d shown %d ink %x pages %d", paper.sheet->steps, paper.at + 1, sum, sheet_count);
  }
  else if (!strncmp(line, "sun ", 4)) {                  // in thousandths of the way
    int v = 0;
    for (const char *c = line + 4; *c >= '0' && *c <= '9'; c++) v = v * 10 + *c - '0';
    if (scene != BEGINNING) sun_to(mixf(on.sun_from, on.sun_to, v / 1000.0f));
  }
}

static void listen(void) {
  struct message *m = &box.m;
  switch (m->type) {
    case MSG_KEY: last_input = now_s, key((const struct key_event *)m->data); break;
    case MSG_POINTER: {
      const struct pointer_event *e = (const void *)m->data;
      last_input = now_s;
      if (e->absolute) pointer_x = e->x * (float)on.w / 65536, pointer_y = e->y * (float)on.h / 65536;
      else {
        float fast = absf(e->x) + absf(e->y) > 8 ? 1.9f : 1.1f;
        pointer_x = clampf(pointer_x + e->x * fast, 0, on.w - 1), pointer_y = clampf(pointer_y + e->y * fast, 0, on.h - 1);
      }
      if (scene == FAR_AWAY && e->wheel) far_move(e->wheel > 0 ? -1 : 1);
      pointer_moved(pointer_x, pointer_y);
      int down = e->buttons & 1;
      if (down && !pointer_down) pointer_pressed(pointer_x, pointer_y);
      if (!down && pointer_down) pointer_released();
      pointer_down = down;
      break;
    }
    case MSG_KEPT: memcpy(&kept_until, m->data, 4); break;
    case MSG_DIED: helper_died((const struct died *)m->data); break;
    case MSG_TOLD: told((const char *)m->data); break;
    case ANSWER: answered(m->from, (const struct answer *)m->data, m->size); break;
  }
}

// ---- the picture

static void draw_fresh(void) {
  for (int i = 0; i < fresh_count; i++) {                // letters on their way
    struct block *b = block_by_id(&paper, fresh[i].block);
    float t = (now_ms() - fresh[i].since) / 120.0f;
    u8 c = b && fresh[i].at < b->n ? b->text[fresh[i].at] : 0;
    if (c > ' ' && c < 0xC0) {
      struct point q = letter_place(b, fresh[i].at), tip = { 0, 0 };
      q = to_screen(&paper, q.x, q.y);
      float size = size_of(b) * paper.k;
      if (t < 1) {
        letter_part(frame, q.x, q.y, size, c, b->hue, 0, letter_way(c) * t, &tip);
        glow(frame, area(0, 0, on.w, on.h), tip.x, tip.y, 13 * on.u, RGB(255, 236, 200));
        spark_burst(tip.x, tip.y, 1, 130 * on.u, hue_colour[b->hue]);
        continue;
      }
      letter_draw(paper.text, q.x, q.y, size, c, b->hue);
      letter_draw(frame, q.x, q.y, size, c, b->hue);     // this picture was begun without it
    }
    fresh[i--] = fresh[--fresh_count];
  }
  static struct text_line l[120];
  for (int i = 0; i < paper.blocks; i++) {               // and the computer's answers
    struct block *b = &paper.block[i];
    for (int k = 0; k < b->notes; k++) {
      struct note *n = &b->note[k];
      if (!n->since) continue;
      int lines = block_lines(&paper, b, l, COUNT(l)), at = note_line(l, lines, n);
      float done = (now_ms() - n->since) / 42.0f, size = size_of(b) * paper.k;
      struct point q = to_screen(&paper, l[at].end + 0.25f * size_of(b), l[at].y), tip = q;
      int c = 0;
      for (; n->text[c] && c < done; c++) {
        if (c + 1 <= done) letter_draw(frame, q.x, q.y, size, n->text[c], COOL);
        else {
          letter_part(frame, q.x, q.y, size, n->text[c], COOL, 0, letter_way(n->text[c]) * (done - c), &tip);
          glow(frame, area(0, 0, on.w, on.h), tip.x, tip.y, 12 * on.u, RGB(190, 225, 255));
          if (!calm) spark_burst(tip.x, tip.y, 1, 110 * on.u, hue_colour[COOL]);
        }
        q.x += letter_wide(n->text[c]) * size;
      }
      if (!n->text[c] && done > c) n->since = 0, paper_text(&paper);
    }
  }
}

static void draw_offers(void) {
  static struct text_line l[120];
  for (int i = 0; i < offer_count; i++) {
    struct offer *o = &offers[i];
    float size = (on.upright ? 17 : 19) * on.u, x, y;
    struct area a = pill(frame, 0, 0, size, 0, o->text, 0, 1);
    int w = a.x1, h = a.y1;
    if (o->stroke >= 0) {                                // beside the stroke, or below it
      float left = 1e9, right = 0, top = 1e9, low = 0;
      for (int k = 0; k < trail_count; k++) {
        struct point q = to_screen(&paper, trail[k].x, trail[k].y);
        left = minf(left, q.x), right = maxf(right, q.x), top = minf(top, q.y), low = maxf(low, q.y);
      }
      x = right + 24 * on.u, y = (top + low - h) / 2;
      if (x + w > on.w - 12) x = (left + right - w) / 2, y = low + 20 * on.u;
      if (y + h > on.horizon - 50 * on.u) y = top - h - 20 * on.u;
    } else {
      struct block *b = block_by_id(&paper, o->block);
      if (!b) { offer_drop(i--); continue; }
      int n = block_lines(&paper, b, l, COUNT(l)), k = 0;
      while (k < n - 1 && o->at > l[k].to) k++;
      struct point q = to_screen(&paper, l[k].end + 22, l[k].y);
      x = q.x, y = q.y - size_of(b) * paper.k * 0.3f - h / 2;
      for (int m = 0; m < b->notes; m++) if (note_line(l, n, &b->note[m]) == k) x += (text_wide(b->note[m].text, 99, size_of(b)) + 20) * paper.k;
      if (x + w > on.w - 12) x = to_screen(&paper, b->x, 0).x, y = q.y + 16 * on.u;
    }
    x = clampf(x, 8, maxf(8, on.w - w - 8)), y = clampf(y, 64 * on.u, on.horizon - h - 8);
    float in = calm ? 1 : smooth(0, 0.25f, now_s - o->since);
    y += (1 - in) * 10;
    o->place = pill(frame, x, y, size, 0, o->text, i == hovered_offer, 0);
  }
}

static void draw_question(const char *title, const char *text, const char *yes, const char *no, u8 sign) {
  float u = on.u, y = on.h * 0.36f, s = (on.upright ? 20 : 23) * u;
  darken(frame, area(0, 0, on.w, on.h), 2);
  if (sign) {
    float swing = calm ? 0 : sinf(now_s * 9) * 7 * u;
    letter_draw(frame, on.w / 2 - 34 * u + swing, y - 64 * u, 110 * u, sign, COOL);
  }
  centred(frame, y, 30 * u, title, 99, COOL);
  if (*text) centred(frame, y + 46 * u, 24 * u, text, 99, GOLD);
  struct area a = pill(frame, 0, 0, s, 0, yes, 0, 1), b = *no ? pill(frame, 0, 0, s, 0, no, 0, 1) : area(0, 0, 0, 0);
  float gap = *no ? 18 * u : 0, x = (on.w - a.x1 - b.x1 - gap) / 2, py = y + 92 * u;
  yes_at = pill(frame, x, py, s, 0, yes, inside(area(x, py, a.x1, a.y1), pointer_x, pointer_y), 0);
  no_at = *no ? pill(frame, x + a.x1 + gap, py, s, 0, no, inside(area(x + a.x1 + gap, py, b.x1, b.y1), pointer_x, pointer_y), 0) : b;
}

static void draw_pointer(void) {
  struct area all = area(0, 0, on.w, on.h);
  float u = on.u, x = pointer_x, y = pointer_y;
  int pressing = hovered >= 0 || hovered_offer >= 0;
  if (rubbing && scene == WRITING && !pressing && doing != SUN) {
    float r = 23 * paper.k;
    for (int i = 0; i < 24; i++)
      line(frame, (struct point){ x + cosf(i * PI / 12) * r, y + sinf(i * PI / 12) * r }, (struct point){ x + cosf((i + 1) * PI / 12) * r, y + sinf((i + 1) * PI / 12) * r }, 1.1f, DIM);
    return;
  }
  u32 c = scene == WRITING ? hue_colour[hue] : hue_colour[GOLD];
  glow(frame, all, x, y, (pointer_down ? 30 : 23) * u, dim(c, 0.55f));
  glow(frame, all, x, y, 8.5f * u, RGB(255, 250, 235));
  spark(frame, x, y, RGB(255, 255, 255));
}

static void draw(float dt) {
  static float sun_shown = -1;
  static int minute = -1;
  float u = on.u;
  int n = on.w * on.h;
  struct area all = area(0, 0, on.w, on.h);
  if (scene == WRITING && doing != SUN) {
    float to = paper.sheet->steps ? (paper.at + 1.0f) / paper.sheet->steps : 1;
    sun_at += (to - sun_at) * minf(1, dt * 9);
    if (absf(to - sun_at) < 0.001f) sun_at = to;
  }
  if (absf(sun_at - sun_shown) > 0.0008f) sky_light(sun_shown = sun_at, 1);
  if ((int)(now_wall() / 60) != minute) minute = now_wall() / 60, panel_old = 1;

  float z = (now_s - zoom.since) / 0.42f, t = smooth(0, 1, clampf(zoom.out ? 1 - z : z, 0, 1));      // t: 1 is near, 0 is far
  if (calm && z < 1) z = 1, zoom.since = -9;
  if (panel_old && scene != BEGINNING) panel_draw();
  int plain = scene == WRITING && z >= 1;
  if (plain) shine(frame, sky, paper.ink, paper.text, panel);
  else memcpy(frame.px, sky.px, n * 4);
  towns_show(frame, calm ? 0 : now_s);
  if (!calm) dust_show(frame, now_s, pointer_x / on.w, pointer_y / on.h);
  if (scene == BEGINNING) {
    if (calm || !beginning_show(frame, now_s - beginning_since)) {
      scene = WRITING, panel_old = 1, zoom.since = -9, caret_since = now_s;
      beginning_show(frame, 1e6f);
      hint_until = now_s + 0.5f;
    }
    sparks_move(dt), sparks_show(frame);
    return;
  }
  if (scene == FAR_AWAY) far_draw(dt);
  if (z < 1) {
    struct area a = zoom.place, b = { nearest(mixf(a.x0, 0, t)), nearest(mixf(a.y0, 0, t)), nearest(mixf(a.x1, on.w, t)), nearest(mixf(a.y1, on.h, t)) };
    shine_fit(frame, b, zoom.whole, all, zoom.out ? minf(1, t * 2) : minf(1, 0.3f + t));
  } else if (scene == WRITING) draw_fresh();
  if (!plain) shine_part(frame, 0, 0, panel, all, 1);
  sun_marks();
  if (scene == WRITING && z >= 1) {
    draw_offers();
    float blink = now_s - caret_since;
    if (doing == IDLE && !rubbing && blink - down(blink) < 0.6f) {
      struct block *b = caret.block >= 0 ? block_by_id(&paper, caret.block) : NULL;
      struct point q = b ? letter_place(b, caret.at) : (struct point){ caret.x, caret.y };
      float size = (b ? size_of(b) : big ? 44 : 27) * paper.k;
      q = to_screen(&paper, q.x - 3, q.y);
      line(frame, (struct point){ q.x, q.y + size * 0.14f }, (struct point){ q.x, q.y - size * 0.72f }, 1.7f * u, b ? b->hue : hue);
    }
    if (paper.at < paper.sheet->steps - 1) {
      char when[48];
      u32 ago = now_wall() - (paper.at >= 0 ? paper.sheet->step[paper.at].time : paper.sheet->made);
      if (ago < 90) format(when, sizeof when, "%d seconds ago", ago);
      else if (ago < 5400) format(when, sizeof when, "%d minutes ago", ago / 60);
      else if (ago < 130000) format(when, sizeof when, "%d hours ago", ago / 3600);
      else format(when, sizeof when, "%d days ago", ago / 86400);
      struct point p = horizon_at(sun_x(sun_at));
      float w = text_wide(when, 99, 20 * u);
      text_draw(frame, clampf(p.x - w / 2, 8, on.w - w - 8), p.y - 34 * u, 20 * u, when, 99, COOL);
    }
  }
  hint_tick();
  if (hint_text && !help_open && (scene == WRITING || hint_until > now_s)) {
    float size = (on.upright ? 18 : 22) * u, y = on.horizon - (on.upright ? 108 : 40) * u;
    int letters = calm ? 99 : (int)((now_s - hint_since) * 30);
    if (!(scene == WRITING && paper.at < paper.sheet->steps - 1)) centred(frame, y, size, hint_text, letters, COOL);
  }
  if (help_open) help_draw();
  if (far_throw >= 0) draw_question("Throw this page away for good?", "", "Yes, throw it away", "No, keep it", 0);
  if (ringing >= 0) {
    char when[32], title[64];
    time_words(bells[ringing].when, when, sizeof when);
    format(title, sizeof title, now_wall() - bells[ringing].when > 120 ? "This was for %s" : "It's %s", when);
    draw_question(title, bells[ringing].text, "Thank you", "", BELL);
  }
  sparks_move(dt), sparks_show(frame);
  draw_pointer();
}

static void show(void) {
  if (!screen.swap && screen.pitch == on.w) { memcpy(screen.pixels, frame.px, on.w * on.h * 4); return; }
  for (int y = 0; y < on.h; y++) {
    u32 *d = screen.pixels + y * screen.pitch, *s = frame.px + y * on.w;
    if (!screen.swap) memcpy(d, s, on.w * 4);
    else for (int x = 0; x < on.w; x++) d[x] = (s[x] & 0xFF00) | s[x] >> 16 | (s[x] & 255) << 16;
  }
}

int main(void) {
  if (ask(CALL_SCREEN, (u32)&screen, 0, 0, 0)) return 1;
  int quick = 0;
  for (const char *w = screen.words; *w; w++) {
    if (!strncmp(w, "calm=1", 6)) calm = 1;
    if (!strncmp(w, "touch=1", 7)) fingers = 1;
    if (!strncmp(w, "quick=1", 7)) quick = 1;            // without the beginning
  }
  static struct look look;
  ask(CALL_LOOK, (u32)&look, 0, 0, 0);
  int again = quick;                                         // started again after a crash: go straight back to work
  for (int i = 0; i < PROGRAMS; i++) if (!strncmp(look.program[i].name, "canvas", 7)) again |= look.program[i].restarts > 0;
  kept_until = look.disk ? look.kept : ~0u;
  letters_make();
  sky_make(screen.width, screen.height);
  sky_light(1, 1);
  frame = picture(on.w, on.h), panel = picture(on.w, on.h);
  pointer_x = on.w * 0.6f, pointer_y = on.h * 0.5f;
  pages_load();
  for (int i = 0; i < sheet_count; i++) bells_of(sheets[i]);
  struct sheet *s = sheet_count ? sheets[0] : sheet_new(on.w / on.u, on.h / on.u);
  for (int i = 1; i < sheet_count; i++) if (sheets[i]->touched >= s->touched) s = sheets[i];
  paper_open(&paper, s, on.w, on.h);
  caret_home();
  if (!again && !calm) beginning_make();
  u32 start = now_ms(), last = start;
  beginning_since = again ? -100 : 0;
  say("ready: %d pages%s", sheet_count, look.disk ? "" : ", no disk");
  for (;;) {
    u32 spent = now_ms() - last;
    int idle = now_s - last_input > 40 && !sparks_alive() && ringing < 0 ? 70 : 15;
    u32 wait = spent < idle ? idle - spent : 0;
    for (int n = 0; n < 200 && next_message(&box, sizeof box, wait) >= 0; n++) now_s = (now_ms() - start) / 1000.0f, listen(), wait = 0;
    u32 t = now_ms();
    float dt = minf((t - last) / 1000.0f, 0.05f);
    last = t, now_s = (t - start) / 1000.0f;
    drawing_tick(), helpers_tick(), bell_tick();
    draw(dt);
    show();
    if (now_s - last_input > 0.2f) letter_ahead((big ? 44 : 27) * paper.k, hue);
#ifdef MEASURE
    static u32 frames, sum;
    sum += now_ms() - t;
    if (++frames % 100 == 0) say("%u frames, %u/100 ms each", frames, sum), sum = 0;
#endif
  }
}
