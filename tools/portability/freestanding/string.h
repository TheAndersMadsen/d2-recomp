/* Syntax-only declarations. Not an Apple SDK and never a production include. */
#ifndef D2R_PORTABILITY_STRING_H
#define D2R_PORTABILITY_STRING_H
#include <stddef.h>
void *memcpy(void *restrict, const void *restrict, size_t);
void *memmove(void *, const void *, size_t);
void *memset(void *, int, size_t);
int memcmp(const void *, const void *, size_t);
size_t strlen(const char *);
int strcmp(const char *, const char *);
#endif
