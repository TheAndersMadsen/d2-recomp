/* w95: the host gives Game.exe the patcher's last-write time only when the
 * file's own content is the expected build. Uses a stand-in payload and its
 * digest; no game bytes are involved. argv[1], when given, is a scratch
 * directory (the Makefile passes its build directory). */
#define _POSIX_C_SOURCE 200809L
#include "apple_retail_time.h"
#include "d2r/sha256.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); ++failures; } } while (0)

/* The patcher's FILETIME for the 1.14d Lord of Destruction Game.exe. */
static const uint64_t k_filetime = UINT64_C(0x01D1BB6EF7C416A0);
#define EXPECTED_NS ((int64_t)(k_filetime - UINT64_C(116444736000000000)) * 100)

static int64_t mtime_ns(const char *path) {
    struct stat st;
    if (stat(path, &st) != 0) return -1;
    return (int64_t)st.st_mtim.tv_sec * 1000000000LL + st.st_mtim.tv_nsec;
}

static int set_mtime_ns(const char *path, int64_t ns) {
    struct timeval times[2];
    times[0].tv_sec = times[1].tv_sec = (time_t)(ns / 1000000000LL);
    times[0].tv_usec = times[1].tv_usec = (suseconds_t)(ns % 1000000000LL / 1000);
    return utimes(path, times);
}

static int write_all(const char *path, const void *data, size_t n) {
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    int bad = fwrite(data, 1, n, f) != n;
    return fclose(f) != 0 || bad ? -1 : 0;
}

int main(int argc, char **argv) {
    static const char payload[] = "a stand-in for Game.exe in this test; not game bytes";
    static const char other[] = "some other program";
    const size_t n = sizeof payload - 1;
    const char *scratch = argc > 1 ? argv[1]
        : (getenv("TMPDIR") && getenv("TMPDIR")[0] ? getenv("TMPDIR") : "/tmp");
    char tmpl[1024], path[2048], missing[2048], folder[2048], digest[65], upper[65], note[640];
    snprintf(tmpl, sizeof tmpl, "%s/retail-time-XXXXXX", scratch);
    char *dir = mkdtemp(tmpl);
    CHECK(dir != NULL);
    if (!dir) return 1;
    snprintf(path, sizeof path, "%s/Game.exe", dir);
    snprintf(missing, sizeof missing, "%s/no-such-folder/Game.exe", dir);
    snprintf(folder, sizeof folder, "%s/IsAFolder", dir);
    d2r_sha256_hex(payload, n, digest);
    memcpy(upper, digest, sizeof upper);
    for (char *p = upper; *p; ++p) if (*p >= 'a' && *p <= 'f') *p -= 'a' - 'A';

    /* Bad arguments change nothing and say nothing misleading. */
    CHECK(d2r_apple_stamp_file_time(NULL, digest, k_filetime, note, sizeof note) ==
          D2R_RETAIL_TIME_BAD_ARGS);
    CHECK(d2r_apple_stamp_file_time("", digest, k_filetime, note, sizeof note) ==
          D2R_RETAIL_TIME_BAD_ARGS);
    CHECK(d2r_apple_stamp_file_time(path, "zz", k_filetime, note, sizeof note) ==
          D2R_RETAIL_TIME_BAD_ARGS);
    CHECK(d2r_apple_stamp_file_time(path, digest, 0, note, sizeof note) ==
          D2R_RETAIL_TIME_BAD_ARGS);
    CHECK(note[0] == 0);

    /* A file that is not there cannot be stamped, whatever it would hold. */
    CHECK(d2r_apple_stamp_file_time(path, digest, k_filetime, note, sizeof note) ==
          D2R_RETAIL_TIME_FAILED);
    CHECK(strstr(note, "cannot be opened") != NULL);

    /* Other content: the file is left alone, time and all. */
    CHECK(write_all(path, other, strlen(other)) == 0);
    CHECK(set_mtime_ns(path, EXPECTED_NS - 1000000000LL) == 0);
    CHECK(d2r_apple_stamp_file_time(path, digest, k_filetime, note, sizeof note) ==
          D2R_RETAIL_TIME_OTHER);
    CHECK(strstr(note, "not the expected build") != NULL);
    CHECK(mtime_ns(path) >= EXPECTED_NS - 1000000000LL - 1000 &&
          mtime_ns(path) < EXPECTED_NS - 1000000000LL + 1000);
    /* An empty file, a directory: never "the expected build". */
    CHECK(write_all(path, "", 0) == 0);
    CHECK(d2r_apple_stamp_file_time(path, digest, k_filetime, note, sizeof note) ==
          D2R_RETAIL_TIME_OTHER);
    CHECK(mkdir(folder, 0700) == 0);
    CHECK(d2r_apple_stamp_file_time(folder, digest, k_filetime, note, sizeof note) ==
          D2R_RETAIL_TIME_OTHER);

    /* The matching content: set once, already right the next time. The
     * game reads the date to the second, so that is what is checked. */
    CHECK(write_all(path, payload, n) == 0);
    CHECK(d2r_apple_stamp_file_time(path, digest, k_filetime, note, sizeof note) ==
          D2R_RETAIL_TIME_SET);
    CHECK(strstr(note, "was set") != NULL);
    CHECK(mtime_ns(path) / 1000000000LL == EXPECTED_NS / 1000000000LL);
    CHECK(mtime_ns(path) >= EXPECTED_NS - 999999999LL && mtime_ns(path) <= EXPECTED_NS);
    CHECK(d2r_apple_stamp_file_time(path, digest, k_filetime, note, sizeof note) ==
          D2R_RETAIL_TIME_ALREADY);
    /* Upper-case hex is the same digest. */
    CHECK(d2r_apple_stamp_file_time(path, upper, k_filetime, note, sizeof note) ==
          D2R_RETAIL_TIME_ALREADY);
    /* The note may be omitted. */
    CHECK(d2r_apple_stamp_file_time(path, digest, k_filetime, NULL, 0) ==
          D2R_RETAIL_TIME_ALREADY);
    /* A copy dated one second off is stamped again. */
    CHECK(set_mtime_ns(path, EXPECTED_NS - 1000000000LL) == 0);
    CHECK(d2r_apple_stamp_file_time(path, digest, k_filetime, note, sizeof note) ==
          D2R_RETAIL_TIME_SET);
    CHECK(mtime_ns(path) / 1000000000LL == EXPECTED_NS / 1000000000LL);
    /* One changed byte is another build. */
    char changed[sizeof payload];
    memcpy(changed, payload, sizeof payload);
    changed[10] ^= 1;
    CHECK(write_all(path, changed, n) == 0);
    CHECK(d2r_apple_stamp_file_time(path, digest, k_filetime, note, sizeof note) ==
          D2R_RETAIL_TIME_OTHER);

    /* The retail wrapper: the stand-in is not the retail build. */
    CHECK(write_all(path, payload, n) == 0);
    CHECK(d2r_apple_stamp_retail_game_exe(path, note, sizeof note) == D2R_RETAIL_TIME_OTHER);
    CHECK(strstr(note, "Battle.net") != NULL && strstr(note, "not the expected build") != NULL);
    CHECK(d2r_apple_stamp_retail_game_exe(missing, note, sizeof note) == D2R_RETAIL_TIME_FAILED);
    CHECK(strstr(note, "Battle.net") != NULL);
    CHECK(d2r_apple_stamp_retail_game_exe(NULL, NULL, 0) == D2R_RETAIL_TIME_BAD_ARGS);
    /* The pinned retail digest is the one the install tool pins. */
    CHECK(strlen(D2R_RETAIL_114D_GAME_EXE_SHA256) == 64);
    CHECK(D2R_RETAIL_114D_GAME_EXE_FILETIME == k_filetime);

    (void)rmdir(folder);
    (void)unlink(path);
    (void)rmdir(dir);
    if (failures) {
        fprintf(stderr, "retail_time_test: %d failed\n", failures);
        return 1;
    }
    puts("retail_time_test: the time is set only for a file whose own content is the expected "
         "build, once; other content, empty files, folders and missing files are refused; "
         "no game bytes used");
    return 0;
}
