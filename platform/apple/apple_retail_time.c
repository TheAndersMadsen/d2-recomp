#define _POSIX_C_SOURCE 200809L
#define _DEFAULT_SOURCE 1
#ifdef __APPLE__
#ifndef _DARWIN_C_SOURCE
#define _DARWIN_C_SOURCE 1
#endif
#endif
#include "apple_retail_time.h"

#include "d2r/sha256.h"

#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#define FILETIME_UNIX_EPOCH UINT64_C(116444736000000000) /* 1970-01-01T00:00:00Z */
#define FILE_LIMIT (64u * 1024u * 1024u)

/* The nanosecond half of a file's modification time (the field is named
 * differently on Apple hosts). */
#if defined(__APPLE__)
#define D2R_MTIME_NSEC(st) ((st).st_mtimespec.tv_nsec)
#else
#define D2R_MTIME_NSEC(st) ((st).st_mtim.tv_nsec)
#endif

static void notef(char *note, size_t note_size, const char *fmt, ...) {
    if (!note || !note_size) return;
    va_list ap;
    va_start(ap, fmt);
    (void)vsnprintf(note, note_size, fmt, ap);
    va_end(ap);
}

static int is_hex_digest(const char *s) {
    if (!s || strlen(s) != 64) return 0;
    for (size_t i = 0; i < 64; ++i) {
        char c = s[i];
        int ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
        if (!ok) return 0;
    }
    return 1;
}

/* ns since the Unix epoch of a FILETIME, or -1 when it cannot be
 * represented. */
static int64_t filetime_to_ns(uint64_t filetime) {
    uint64_t ticks = filetime - FILETIME_UNIX_EPOCH;
    if (filetime < FILETIME_UNIX_EPOCH || ticks > (uint64_t)(INT64_MAX / 100)) return -1;
    return (int64_t)ticks * 100;
}

/* The file's last-write time, ns since the Unix epoch; -1 when unknown. */
static int64_t file_mtime_ns(int fd) {
    struct stat st;
    if (fstat(fd, &st) != 0) return -1;
    return (int64_t)st.st_mtime * 1000000000LL + (int64_t)D2R_MTIME_NSEC(st);
}

/* The game reads the date to the second. A file "carries" the time when its
 * last-write second is the expected one, so a file system that keeps only
 * whole seconds (or microseconds) does not make every launch write again. */
static int same_second(int64_t a, int64_t b) {
    return a >= 0 && b >= 0 && a / 1000000000LL == b / 1000000000LL;
}

static int set_file_mtime_ns(const char *path, int64_t ns) {
    struct timespec times[2];
    times[0].tv_sec = times[1].tv_sec = (time_t)(ns / 1000000000LL);
    times[0].tv_nsec = times[1].tv_nsec = (long)(ns % 1000000000LL);
    return utimensat(AT_FDCWD, path, times, 0);
}

/* 1 when the open regular file's whole content has the digest `want`; 0 when
 * it has not or cannot be read. */
static int file_has_digest(int fd, const char *want) {
    struct stat st;
    if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size <= 0 ||
        (uint64_t)st.st_size > FILE_LIMIT)
        return 0;
    size_t size = (size_t)st.st_size;
    unsigned char *bytes = malloc(size);
    if (!bytes) return 0;
    size_t got = 0;
    while (got < size) {
        ssize_t r = read(fd, bytes + got, size - got);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) break;
        got += (size_t)r;
    }
    int same = 0;
    if (got == size) {
        char have[65];
        d2r_sha256_hex(bytes, size, have);
        same = strcmp(want, have) == 0;
    }
    free(bytes);
    return same;
}

d2r_retail_time_result d2r_apple_stamp_file_time(const char *path, const char *expected_sha256_hex,
                                                 uint64_t filetime, char *note, size_t note_size) {
    if (note && note_size) note[0] = 0;
    int64_t ns = filetime_to_ns(filetime);
    if (!path || !path[0] || !is_hex_digest(expected_sha256_hex) || ns < 0)
        return D2R_RETAIL_TIME_BAD_ARGS;
    char want[65];
    snprintf(want, sizeof want, "%s", expected_sha256_hex);
    for (char *p = want; *p; ++p) if (*p >= 'A' && *p <= 'F') *p += 'a' - 'A';

    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        notef(note, note_size, "%s: the expected build, but it cannot be opened (errno %d).",
              path, errno);
        return D2R_RETAIL_TIME_FAILED;
    }
    if (!file_has_digest(fd, want)) {
        close(fd);
        notef(note, note_size, "%s: not the expected build; its last-write time is left alone.", path);
        return D2R_RETAIL_TIME_OTHER;
    }
    if (same_second(file_mtime_ns(fd), ns)) {
        close(fd);
        notef(note, note_size, "%s: already carries the expected last-write time.", path);
        return D2R_RETAIL_TIME_ALREADY;
    }
    close(fd);
    if (set_file_mtime_ns(path, ns) != 0) {
        notef(note, note_size, "%s: the expected build, but its last-write time could not be "
                               "set (errno %d).", path, errno);
        return D2R_RETAIL_TIME_FAILED;
    }
    notef(note, note_size, "%s: the expected build; its last-write time was set.", path);
    return D2R_RETAIL_TIME_SET;
}

d2r_retail_time_result d2r_apple_stamp_retail_game_exe(const char *path, char *note, size_t note_size) {
    char inner[512];
    d2r_retail_time_result r = d2r_apple_stamp_file_time(
        path, D2R_RETAIL_114D_GAME_EXE_SHA256, D2R_RETAIL_114D_GAME_EXE_FILETIME, inner, sizeof inner);
    if (!note || !note_size) return r;
    if (r == D2R_RETAIL_TIME_SET)
        snprintf(note, note_size, "Game.exe had lost the time the patcher stamped on it; set it "
                                  "back to 2016-05-31 19:02:24 UTC, the date the game tells "
                                  "Battle.net at logon (%s)", path);
    else if (r == D2R_RETAIL_TIME_FAILED || r == D2R_RETAIL_TIME_OTHER)
        snprintf(note, note_size, "Battle.net is told Game.exe's date at logon. %s", inner);
    else
        snprintf(note, note_size, "%s", inner);
    return r;
}
