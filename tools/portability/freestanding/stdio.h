#ifndef D2R_PORTABILITY_STDIO_H
#define D2R_PORTABILITY_STDIO_H
#include <stddef.h>
typedef struct d2r_syntax_only_FILE FILE;
extern FILE *stderr;
int fprintf(FILE *restrict, const char *restrict, ...);
int snprintf(char *restrict, size_t, const char *restrict, ...);
#endif
