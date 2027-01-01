// Memory and text helpers, used by the kernel and by the programs.
#pragma once
#include "types.h"

void *memcpy(void *to, const void *from, u32 n);
void *memmove(void *to, const void *from, u32 n);
void *memset(void *to, int value, u32 n);
int memcmp(const void *a, const void *b, u32 n);
u32 strlen(const char *s);
int strcmp(const char *a, const char *b);
int strncmp(const char *a, const char *b, u32 n);
int format(char *out, int size, const char *pattern, ...);      // %d %u %x %s %c %% and widths
int vformat(char *out, int size, const char *pattern, va_list args);
