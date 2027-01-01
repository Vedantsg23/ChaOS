// Sums. Reads a line like "450 + 380 =" and says what it makes. Also "total",
// which adds up the numbers in the lines above, and "table of 7".
#include "../../lib/helper.h"

static const char *at, *end;
static int wrong, operators, commas, decimals;          // decimals: money is written with two

static void spaces(void) { while (at < end && *at == ' ') at++; }
static int is(const char *word) {                        // the next word, if it's this one
  spaces();
  int n = strlen(word);
  if (end - at < n) return 0;
  for (int i = 0; i < n; i++) if ((at[i] | 32) != word[i]) return 0;
  if (at + n < end && (at[n] | 32) >= 'a' && (at[n] | 32) <= 'z') return 0;
  return at += n, 1;
}
static int sign(u8 c) { return spaces(), at < end && (u8)*at == c ? at++, 1 : 0; }

static int number(double *v) {
  spaces();
  while (at < end && ((u8)*at == 131 || *at == '$')) at++, spaces();      // money is a number too
  const char *from = at;
  double n = 0, part = 1;
  int digits = 0, point = 0, behind = 0;
  for (; at < end; at++) {
    if (*at >= '0' && *at <= '9') {
      digits++;
      if (point) part /= 10, n += (*at - '0') * part, behind++;
      else n = n * 10 + *at - '0';
    } else if (*at == '.' && !point && at + 1 < end && at[1] >= '0' && at[1] <= '9') point = 1;
    else if (*at == ',' && !point && digits && at + 1 < end && at[1] >= '0' && at[1] <= '9') commas = 1;
    else break;
  }
  if (!digits) return at = from, 0;
  decimals = max(decimals, behind);
  return *v = n, 1;
}

static double sum(void);
static double atom(void) {
  double v = 0;
  if (sign('-')) return -atom();
  if (sign('+')) return atom();
  if (sign('(')) {
    v = sum();
    if (!sign(')')) wrong = 1;
  } else if (!number(&v)) wrong = 1;
  if (sign('^')) {
    double by = atom(), r = 1;
    operators++;
    if (by < 0 || by > 64 || by != (int)by) wrong = 1;
    else for (int i = 0; i < (int)by; i++) r *= v;
    v = r;
  }
  if (sign('%')) {
    operators++;
    v /= 100;
    if (is("of")) v *= atom();
  }
  return v;
}

static double product(void) {
  double v = atom();
  for (;;) {
    spaces();
    if (sign('*') || sign(128) || is("x") || is("times")) v *= atom();
    else if (sign('/') || sign(129) || is("divided by")) {
      double by = atom();
      if (by == 0) wrong = 2;
      v /= by;
    } else return v;
    operators++;
  }
}

static double sum(void) {
  double v = product();
  for (;;) {
    double part;
    int minus;
    if (sign('+') || is("plus") || is("and")) minus = 0;
    else if (sign('-') || is("minus")) minus = 1;
    else return v;
    operators++;
    // "500 + 18%" means 18 percent of the 500, as everybody expects
    const char *back = at;
    double n;
    if (number(&n) && sign('%') && !is("of")) part = v * n / 100;
    else at = back, part = product();
    v = minus ? v - part : v + part;
  }
}

static void show(double v, char *out, int size) {
  char digits[32];
  int n = 0, o = 0;
  if (v < 0) out[o++] = '-', v = -v;
  if (v >= 1e15) { format(out, size, "more than I can count"); return; }
  // At most twelve digits that matter: the noise of binary fractions stays hidden.
  int places = 10;
  for (double t = v; t >= 10 && places > 0; t /= 10) places--;
  double unit = 1;
  for (int i = 0; i < places; i++) unit /= 10;
  v += unit / 2;
  i64 whole = (i64)v;
  double rest = v - whole;
  do digits[n++] = '0' + (int)(whole % 10); while (whole /= 10);
  int group = commas || n > 4;
  for (int i = n - 1; i >= 0; i--) {
    out[o++] = digits[i];
    if (group && i && i % 3 == 0) out[o++] = ',';
  }
  int point = o;
  out[o++] = '.';
  for (int i = 0; i < places; i++) {
    rest *= 10;
    int d = clamp((int)rest, 0, 9);
    out[o++] = '0' + d, rest -= d;
  }
  int least = decimals == 2 && v >= 0.01 && places >= 2 ? point + 3 : point;
  while (o > least && out[o - 1] == '0') o--;
  if (o == point + 1) o = point;
  out[o] = 0;
}

int helper_line(const struct asked_line *q, struct answer *a) {
  at = q->text + q->above, end = q->text + q->size;
  wrong = operators = commas = decimals = 0;
  a->kind = NOTE;

  if (is("table of") || is("times table of")) {
    double n;
    if (!number(&n) || n != (int)n || n > 9999) return 0;
    a->kind = OFFER_DRAWING;
    format(a->text, sizeof a->text, "Write the %d times table", (int)n);
    for (int i = 1; i <= 10; i++) {
      char line[40];
      format(line, sizeof line, "%d \x80 %d = %d", (int)n, i, (int)n * i);
      put_word(a, 0, 46 + i * 36, 25, 4, line);
    }
    return 1;
  }

  if (is("total") || is("sum") || is("in all")) {
    spaces();
    if (at < end && *at != ':' && *at != '=') return 0;
    // the last number of every line above, up to the first line without one
    double all = 0;
    int lines = 0;
    for (const char *stop = q->text + q->above; stop > q->text;) {
      const char *from = stop - 1;
      while (from > q->text && from[-1] != '\n') from--;
      double last = 0, v;
      int found = 0;
      for (const char *c = from; c < stop; c++) if (*c == '=') from = NULL, c = stop;
      if (!from) break;                                   // a sum by itself isn't a part of the list
      for (at = from, end = stop - 1; at < end;) {
        int minus = at > from && at[-1] == '-';
        if (number(&v)) last = minus ? -v : v, found = 1;
        else at++;
      }
      if (!found) break;
      all += last, lines++;
      stop = from;
    }
    if (!lines) return 0;
    show(all, a->text, sizeof a->text);
    return 1;
  }

  const char *tail = end;
  while (tail > at && tail[-1] == ' ') tail--;
  if (tail == at || tail[-1] != '=') return 0;
  end = tail - 1;
  // There may be words in front: "rent 9500 + 700 =". Start at the first thing that can be counted.
  while (at < end && !((*at >= '0' && *at <= '9') || *at == '(' || *at == '-' || (u8)*at == 131)) at++;
  double v = sum();
  spaces();
  if (wrong == 2) return format(a->text, sizeof a->text, "can't divide by 0"), 1;
  if (wrong || at < end || !operators) return 0;
  show(v, a->text, sizeof a->text);
  return 1;
}

int helper_stroke(const struct asked_stroke *q, struct answer *a) { return 0; }
