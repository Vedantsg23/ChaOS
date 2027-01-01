// The bell. Finds a time in a line, "5:30 call Anil" or "in 10 minutes tea",
// and offers to ring.
#include "../../lib/helper.h"

static int count_of(const char *w) {
  int v = 0;
  if (*w < '0' || *w > '9') return -1;
  for (; *w >= '0' && *w <= '9'; w++) v = min(v * 10 + *w - '0', 100000);
  return v;
}

int helper_line(const struct asked_line *q, struct answer *a) {
  struct words w = { q->text + q->above, q->text + q->size };
  char word[24], last[24] = "";
  u32 day = q->now / 86400 * 86400, when = 0;
  int tomorrow = 0, hour = -1, minute = 0, half = 0, sure = 0, soon = 0;       // half: 1 for am, 2 for pm
  while (word_next(&w, word, sizeof word)) {
    int n = count_of(word);
    if (!strcmp(word, "tomorrow")) tomorrow = 1;
    if (n >= 0 && hour < 0 && !soon) {
      struct words ahead = w;
      char next[24] = "";
      if (ahead.at < ahead.end && *ahead.at == ':') {
        struct words m = { ahead.at + 1, ahead.end };
        char mm[24];
        if (word_next(&m, mm, sizeof mm) == 2 && count_of(mm) >= 0 && count_of(mm) < 60 && n < 24) {
          hour = n, minute = count_of(mm), sure = 1, w = m, ahead = m;
        }
      }
      word_next(&ahead, next, sizeof next);
      if (!strcmp(next, "am") || !strcmp(next, "pm")) {
        if (n < 1 || n > 12) return 0;
        hour = n, half = next[0] == 'a' ? 1 : 2, sure = 1, w = ahead;
      } else if (hour < 0 && !strcmp(last, "at") && n >= 1 && n < 24) hour = n, sure = 1;
      else if (!strcmp(last, "in") && n > 0) {
        int unit = !strncmp(next, "min", 3) ? 60 : !strncmp(next, "hour", 4) ? 3600 : !strncmp(next, "sec", 3) ? 1 : 0;
        if (unit) soon = 1, when = q->now + n * unit;
      }
    }
    memcpy(last, word, sizeof last);
  }
  if (!soon) {
    if (!sure || hour < 0) return 0;
    if (half) hour = hour % 12 + (half == 2 ? 12 : 0);
    when = day + tomorrow * 86400 + hour * 3600 + minute * 60;
    if (!half && hour <= 12 && !tomorrow) while (when <= q->now) when += 43200;       // the next time a clock shows this
    if (when <= q->now) when += 86400;
  }
  struct date d = date_of(when), today = date_of(q->now);
  int h = when % 86400 / 3600, m = when % 3600 / 60;
  const char *which = d.day == today.day ? "" : days_to(d.year, d.month, d.day) == days_to(today.year, today.month, today.day) + 1 ? "tomorrow " : weekdays[d.weekday];
  a->kind = OFFER_BELL, a->when = when;
  format(a->text, sizeof a->text, "Ring a bell %s%sat %d:%02d %s", which, *which && which[0] != 't' ? " " : "", h % 12 ? h % 12 : 12, m, h < 12 ? "am" : "pm");
  return 1;
}

int helper_stroke(const struct asked_stroke *q, struct answer *a) { return 0; }
