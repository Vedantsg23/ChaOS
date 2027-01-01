// Builds one helper for this computer, so that it can be asked many questions
// quickly. Every line on the input is one question.
#include "../lib/helper.h"
#include HELPER

int puts(const char *);
int getchar(void);

void put_line(struct answer *a, float x0, float y0, float x1, float y1, float thick, int hue) { a->size++; }
void put_word(struct answer *a, float x, float y, float size, int hue, const char *text) { a->size++; }

int main(void) {
  static unsigned char room[sizeof(struct asked_line) + 5000];
  static struct { struct answer a; unsigned char more[8000]; } out;
  struct asked_line *q = (void *)room;
  for (int c = 0; c >= 0;) {
    int n = 0, above = 0;
    while ((c = getchar()) >= 0 && c != '\n') {
      if (c == '|') c = '\n', above = n + 1;              // | separates the lines of one question
      if (n < 4900) q->text[n++] = c;
    }
    if (c < 0 && !n) break;
    memset(&out, 0, sizeof out);
    q->size = n, q->above = above, q->now = NOW;
    int ok = helper_line(q, &out.a);
    char line[200];
    format(line, sizeof line, "%d %u %s", ok ? out.a.kind : 0, out.a.when, ok ? out.a.text : "");
    puts(line);
  }
  return 0;
}
