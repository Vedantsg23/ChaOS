// The calendar. Says which day a date is, and draws a month.
#include "../../lib/helper.h"

static int count_of(const char *w) {
  int v = 0;
  if (*w < '0' || *w > '9') return 0;
  for (; *w >= '0' && *w <= '9'; w++) v = min(v * 10 + *w - '0', 100000);
  return v;
}

int helper_line(const struct asked_line *q, struct answer *a) {
  struct words w = { q->text + q->above, q->text + q->size };
  struct date today = date_of(q->now);
  char word[24];
  int day = 0, month = 0, year = 0, wanted = 0, others = 0, n, numbers[3] = { 0 }, count = 0, slashes = 0, now = 0;
  while ((n = word_next(&w, word, sizeof word))) {
    int v = count_of(word), m = month_named(word);
    if (!strcmp(word, "calendar")) wanted = 1;
    else if (!strcmp(word, "today")) now = 1;
    else if (m && !month) month = m;
    else if (v && count < 3) numbers[count++] = v;
    else if (*word == '/' || *word == '-') slashes++;
    else if (strcmp(word, "st") && strcmp(word, "nd") && strcmp(word, "rd") && strcmp(word, "th") && strcmp(word, "of") && *word != ',') others++;
  }
  for (int i = 0; i < count; i++) {
    if (numbers[i] >= 1900 && numbers[i] < 2200) year = numbers[i];
    else if (!day) day = numbers[i];
    else if (slashes == 2 && !month) month = numbers[i];
    else return 0;
  }
  if (now && !others && !count && !month) {
    a->kind = NOTE;
    format(a->text, sizeof a->text, "is %s, %d %s", weekdays[today.weekday], today.day, months[today.month - 1]);
    return 1;
  }
  if (month > 12 || (!month && !wanted)) return 0;
  if (day && month) {
    if (others > 4) return 0;
    int year_given = year;
    if (!year) year = today.year + (days_to(today.year, month, day) < days_to(today.year, today.month, today.day));
    if (day > days_in(year, month)) return 0;
    int d = days_to(year, month, day), ahead = d - days_to(today.year, today.month, today.day);
    const char *name = weekdays[(d + 4) % 7];
    a->kind = NOTE;
    if (!ahead) format(a->text, sizeof a->text, "%s, that's today", name);
    else if (ahead == 1) format(a->text, sizeof a->text, "%s, tomorrow", name);
    else if (ahead > 0) format(a->text, sizeof a->text, "%s, in %d days", name, ahead);
    else if (year_given && today.year - year > 1) {
      int years = today.year - year - (today.month * 32 + today.day < month * 32 + day);
      format(a->text, sizeof a->text, "%s, %d years ago", name, years);
    } else format(a->text, sizeof a->text, "%s, %d days ago", name, -ahead);
    return 1;
  }
  if (others || day) return 0;
  if (!month) month = today.month;
  if (!year) year = wanted || month >= today.month ? today.year : today.year + 1;
  a->kind = OFFER_DRAWING;
  format(a->text, sizeof a->text, "Draw the calendar of %s %d", months[month - 1], year);
  char text[16];
  const float cell = 52, row = 42, left = 0, top = 84;
  for (int i = 0; i < 7; i++) {
    text[0] = weekdays[(i + 1) % 7][0], text[1] = weekdays[(i + 1) % 7][1], text[2] = 0;
    put_word(a, left + i * cell, top, 19, i == 6 ? 1 : 5, text);
  }
  put_line(a, left - 4, top + 14, left + 7 * cell - 12, top + 14, 1.5f, 5);
  int first = (days_to(year, month, 1) + 3) % 7;           // Monday is 0
  for (int d = 1; d <= days_in(year, month); d++) {
    int c = (first + d - 1) % 7, r = (first + d - 1) / 7;
    float x = left + c * cell, y = top + 50 + r * row;
    format(text, sizeof text, "%d", d);
    int is_today = year == today.year && month == today.month && d == today.day;
    put_word(a, x + (d < 10 ? 5 : 0), y, 24, is_today ? 0 : c == 6 ? 1 : 4, text);
    if (is_today) {
      const float cx = x + 12, cy = y - 8, r0 = 19;
      for (int k = 0; k < 16; k++)
        put_line(a, cx + cosf(k * PI / 8) * r0, cy + sinf(k * PI / 8) * r0, cx + cosf((k + 1) * PI / 8) * r0, cy + sinf((k + 1) * PI / 8) * r0, 1.8f, 0);
    }
  }
  return 1;
}

int helper_stroke(const struct asked_stroke *q, struct answer *a) { return 0; }
