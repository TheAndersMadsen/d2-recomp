#define _POSIX_C_SOURCE 200809L
#include "apple_assets.h"
#include "d2r/mpq.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

const d2r_apple_asset d2r_apple_assets[] = {
    {"d2data.mpq", 1}, {"d2char.mpq", 1}, {"d2exp.mpq", 1},
    {"d2sfx.mpq", 1}, {"d2speech.mpq", 1}, {"d2music.mpq", 1},
    {"d2xmusic.mpq", 1}, {"d2xtalk.mpq", 1}, {"patch_d2.mpq", 1},
    {"D2.LNG", 1},
    {"d2video.mpq", 0}, {"d2xvideo.mpq", 0}, {"Game.exe", 1}
};
const size_t d2r_apple_asset_count = sizeof d2r_apple_assets / sizeof *d2r_apple_assets;

static int fail(char *error, size_t n, const char *message) {
    if (error && n) snprintf(error, n, "%s", message);
    return 0;
}
static unsigned ascii_lower(unsigned c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
int d2r_apple_asset_index(const char *name) {
    if (!name) return -1;
    for (size_t i = 0; i < d2r_apple_asset_count; ++i) {
        const unsigned char *a = (const unsigned char *)name;
        const unsigned char *b = (const unsigned char *)d2r_apple_assets[i].name;
        while (*a && ascii_lower(*a) == ascii_lower(*b)) { ++a; ++b; }
        if (!*a && !*b) return (int)i;
    }
    return -1;
}
static char *join(const char *root, const char *name) {
    size_t a = strlen(root), b = strlen(name);
    if (a > SIZE_MAX - b - 2) return NULL;
    char *path = malloc(a + b + 2);
    if (path) snprintf(path, a + b + 2, "%s/%s", root, name);
    return path;
}
static uint32_t le32(const unsigned char *b) {
    return b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24;
}
int d2r_apple_asset_validate(const char *path, const char *name, char *error, size_t n) {
    int index = d2r_apple_asset_index(name);
    struct stat st;
    if (!path || index < 0) return fail(error, n, "Unrecognized game file");
    if (lstat(path, &st) || !S_ISREG(st.st_mode) || st.st_size <= 0)
        return fail(error, n, "Expected a nonempty regular game file");
    /* Both entries are Windows x86 PE32 datafiles: Game.exe is the
     * identity-gated loader image, D2.LNG is the resource module the guest
     * loads via LoadLibraryExA(LOAD_LIBRARY_AS_DATAFILE) during boot
     * (docs/reversing/BOOT_PROGRESS.md wave 17). Locale variants of D2.LNG
     * pass structurally; smoke.sh pins the exact tracked identity. */
    if (!strcmp(d2r_apple_assets[index].name, "Game.exe") ||
        !strcmp(d2r_apple_assets[index].name, "D2.LNG")) {
        unsigned char dos[64], pe[26];
        int fd = open(path, O_RDONLY | O_NOFOLLOW);
        if (fd < 0) return fail(error, n, "Cannot read the game file");
        int ok = pread(fd, dos, sizeof dos, 0) == sizeof dos &&
                 dos[0] == 'M' && dos[1] == 'Z';
        uint32_t off = ok ? le32(dos + 60) : 0;
        ok = ok && off >= 64 && (uint64_t)off + sizeof pe <= (uint64_t)st.st_size &&
             pread(fd, pe, sizeof pe, (off_t)off) == sizeof pe &&
             !memcmp(pe, "PE\0\0", 4) && pe[4] == 0x4c && pe[5] == 0x01 &&
             pe[24] == 0x0b && pe[25] == 0x01;
        close(fd);
        return ok ? 1 : fail(error, n, "File must be a Windows x86 PE32 image");
    }
    d2r_mpq_archive *archive = NULL;
    int rc = d2r_mpq_open(&archive, path);
    if (rc != D2R_MPQ_OK) return fail(error, n, d2r_mpq_errstr(rc));
    /* Classic patch_d2.mpq ships 1-direction stub sprites for Assassin/Druid
     * that override d2exp.mpq's 16-direction sprites and crash LoD in town. */
    if (!strcmp(d2r_apple_assets[index].name, "patch_d2.mpq")) {
        uint8_t *stub = NULL;
        uint64_t stub_len = 0;
        if (d2r_mpq_read_file(archive, "data\\global\\chars\\AI\\HD\\AIHDBHMNUHTH.dcc",
                              &stub, &stub_len) == D2R_MPQ_OK) {
            int classic_stub = stub && stub_len >= 3 && stub[0] == 0x74 && stub[2] < 8;
            free(stub);
            if (classic_stub) {
                d2r_mpq_close(archive);
                return fail(error, n,
                            "Classic patch_d2.mpq overwrites Lord of Destruction "
                            "sprites; use LoD patch_d2.mpq");
            }
        }
    }
    d2r_mpq_close(archive);
    return 1;
}
int d2r_apple_assets_scan(const char *root, d2r_apple_asset_report *report,
                         char *error, size_t n) {
    if (!root || !report) return fail(error, n, "Missing game folder");
    memset(report, 0, sizeof *report);
    if (error && n) error[0] = 0;
    for (size_t i = 0; i < d2r_apple_asset_count; ++i) {
        uint32_t bit = 1u << i;
        char *path = join(root, d2r_apple_assets[i].name);
        if (!path) return fail(error, n, "Out of memory");
        struct stat st;
        if (lstat(path, &st)) {
            if (errno != ENOENT) report->invalid |= bit;
            if (d2r_apple_assets[i].required) report->missing |= bit;
        } else if (d2r_apple_asset_validate(path, d2r_apple_assets[i].name, NULL, 0)) {
            report->present |= bit;
        } else report->invalid |= bit;
        free(path);
        if ((report->missing | report->invalid) & bit && error && n && !error[0])
            snprintf(error, n, "%s: %s", d2r_apple_assets[i].name,
                     report->invalid & bit ? "invalid or unreadable" : "missing");
    }
    return !(report->missing | report->invalid);
}
int d2r_apple_asset_import(const char *source, const char *root,
                          d2r_apple_asset_verify_fn verify, void *user,
                          char *error, size_t n) {
    if (!source || !root) return fail(error, n, "Missing import path");
    const char *base = strrchr(source, '/');
    base = base ? base + 1 : source;
    int index = d2r_apple_asset_index(base);
    if (index < 0) return fail(error, n, "Select an MPQ, D2.LNG or Game.exe from your installation");
    struct stat src, dst;
    if (lstat(root, &dst) || !S_ISDIR(dst.st_mode))
        return fail(error, n, "Game folder is not a directory");
    int in = open(source, O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
    if (in < 0) return fail(error, n, "Cannot open selected file");
    if (fstat(in, &src) || !S_ISREG(src.st_mode) || src.st_size <= 0) {
        close(in); return fail(error, n, "Select a nonempty regular file");
    }
    char *target = join(root, d2r_apple_assets[index].name);
    char *stage = join(root, ".import-XXXXXX");
    if (!target || !stage) {
        close(in); free(target); free(stage); return fail(error, n, "Out of memory");
    }
    int out = mkstemp(stage);
    int ok = out >= 0;
    if (!ok) fail(error, n, "Cannot create import staging file");
    const size_t buffer_size = 65536;
    unsigned char *buffer = malloc(buffer_size);
    if (!buffer && ok) ok = fail(error, n, "Out of memory for import copy");
    off_t copied = 0;
    while (ok) {
        ssize_t got = read(in, buffer, buffer_size);
        if (got < 0 && errno == EINTR) continue;
        if (got < 0) { ok = fail(error, n, "Import read failed"); break; }
        if (!got) break;
        if (got > src.st_size - copied) { ok = fail(error, n, "Selected file changed during import"); break; }
        copied += got;
        for (ssize_t offset = 0; offset < got;) {
            ssize_t wrote = write(out, buffer + offset, (size_t)(got - offset));
            if (wrote < 0 && errno == EINTR) continue;
            if (wrote <= 0) { ok = fail(error, n, "Import write failed (check free space)"); break; }
            offset += wrote;
        }
    }
    free(buffer);
    struct stat end;
    if (ok && (fstat(in, &end) || copied != src.st_size || end.st_size != src.st_size ||
               end.st_mtime != src.st_mtime)) ok = fail(error, n, "Selected file changed during import");
    close(in);
    if (out >= 0) {
        if (ok && fsync(out)) ok = fail(error, n, "Cannot flush import");
        if (close(out) && ok) ok = fail(error, n, "Cannot close import");
    }
    if (ok) ok = d2r_apple_asset_validate(stage, d2r_apple_assets[index].name, error, n);
    if (ok && verify) ok = verify(stage, d2r_apple_assets[index].name, user, error, n);
    if (ok && !lstat(target, &dst) && !S_ISREG(dst.st_mode))
        ok = fail(error, n, "Import destination is not a regular file");
    if (ok && rename(stage, target)) ok = fail(error, n, "Cannot install imported file");
    /* Best-effort directory durability; some Apple filesystems reject fsync
     * on directories. The already successful rename must not be rolled back. */
    if (ok) { int dir = open(root, O_RDONLY); if (dir >= 0) { (void)fsync(dir); close(dir); } }
    else if (out >= 0) unlink(stage);
    free(target); free(stage);
    return ok;
}
