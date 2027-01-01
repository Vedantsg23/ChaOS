// Dates, and reading a line word by word.
#include "helper.h"

const char *const months[12] = { "January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December" };
const char *const weekdays[7] = { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" };

int days_to(int y, int m, int d) {
  y -= m <= 2;
  int era = y / 400, yoe = y % 400, doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  return era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
}

int days_in(int y, int m) { return m == 2 ? 28 + ((y % 4 == 0 && y % 100) || y % 400 == 0) : 30 + ((m + (m > 7)) & 1); }

struct date date_of(u32 seconds) {
  int z = seconds / 86400 + 719468, era = z / 146097, doe = z % 146097;
  int yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365, doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
  int m = mp < 10 ? mp + 3 : mp - 9;
  return (struct date){ yoe + era * 400 + (m <= 2), m, doy - (153 * mp + 2) / 5 + 1, (seconds / 86400 + 4) % 7 };
}

static char small(char c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

int word_next(struct words *w, char *out, int size) {
  while (w->at < w->end && (*w->at == ' ' || *w->at == '\n')) w->at++;
  if (w->at >= w->end) return 0;
  int n = 0;
  char c = small(*w->at);
  int letters = c >= 'a' && c <= 'z', digits = c >= '0' && c <= '9';
  do {
    if (n < size - 1) out[n++] = small(*w->at);
    w->at++;
    c = w->at < w->end ? small(*w->at) : 0;
  } while ((letters && c >= 'a' && c <= 'z') || (digits && c >= '0' && c <= '9'));
  out[n] = 0;
  return n;
}

int month_named(const char *word) {
  int n = strlen(word);
  if (n < 3) return 0;
  for (int m = 0; m < 12; m++) {
    int k = 0;
    while (k < n && small(months[m][k]) == word[k]) k++;
    if (k == n && (n == 3 || !months[m][n] || (n == 4 && m == 8))) return m + 1;
  }
  return 0;
}
