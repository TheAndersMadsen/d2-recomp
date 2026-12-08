/* Deliberately minimal syntax model: does not validate Darwin libc ABI. */
#ifndef D2R_PORTABILITY_TIME_H
#define D2R_PORTABILITY_TIME_H
typedef long time_t;
struct timespec { long tv_sec; long tv_nsec; };
#define CLOCK_MONOTONIC 1
int clock_gettime(int, struct timespec *);
#endif
