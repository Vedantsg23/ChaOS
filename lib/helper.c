// The part that all helpers have in common: wait for a question, answer it.
#include "helper.h"

static void item(struct answer *a, const void *data, int n) {
  if (a->size + n <= 7000) memcpy(a->data + a->size, data, n), a->size += n;
}

void put_line(struct answer *a, float x0, float y0, float x1, float y1, float thick, int hue) {
  struct { u8 kind, hue; i16 v[5]; } q = { 1, hue, { x0 * 4, y0 * 4, x1 * 4, y1 * 4, thick * 16 } };
  item(a, &q, 12);
}

void put_word(struct answer *a, float x, float y, float size, int hue, const char *text) {
  int n = min(strlen(text), 200);
  struct { u8 kind, hue; i16 v[3]; u8 n, pad; } q = { 2, hue, { x * 4, y * 4, size * 16 }, n, 0 };
  if (a->size + 10 + n > 7000) return;
  item(a, &q, 10), item(a, text, n);
}

static u8 box[MESSAGE_MAX], out[sizeof(struct answer) + 7000];

int main(void) {
  struct message *m = (void *)box;
  for (;;) {
    if (next_message(m, sizeof box, FOREVER) < 0) continue;
    if (m->type == MSG_TOLD) for (volatile int i = 0;; i++) ;      // somebody wants to see what happens if a helper hangs
    struct answer *a = (void *)out;
    memset(a, 0, sizeof *a);
    if (m->type == ASK_LINE) {
      struct asked_line *q = (void *)m->data;
      if (m->size < sizeof *q || sizeof *q + q->size > m->size || q->above > q->size) continue;
      a->ticket = q->ticket;
      if (!helper_line(q, a)) a->kind = NOTHING;
    } else if (m->type == ASK_STROKE) {
      struct asked_stroke *q = (void *)m->data;
      if (m->size < sizeof *q || sizeof *q + q->points * 8 > m->size) continue;
      a->ticket = q->ticket;
      if (!helper_stroke(q, a)) a->kind = NOTHING;
    } else continue;
    send(m->from, ANSWER, a, sizeof *a + (a->kind >= OFFER_DRAWING ? a->size : 0));
  }
}
