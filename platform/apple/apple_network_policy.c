#include "apple_network_policy.h"

#include "d2r/mpq.h"
#include "d2r/winsock_adapters.h"

#include <stdio.h>
#include <sys/stat.h>

/* Where the retail game keeps its CD keys. The retail installer writes
 * them into the game's own archives, and the game's loader (Game.exe 1.14d,
 * 0x5234d0) looks there first (docs/reversing/CDKEY_FILES.md); the loose
 * files are its later candidates, read only with the game's DIRECT setting
 * on. Relative to the folder the game sees as its working directory. */
typedef struct archive_member { const char *archive, *member; } archive_member;
static const archive_member k_classic_in_archives[] = {
    {"d2sfx.mpq", "data\\global\\sfx\\cursor\\wavindx.wav"}, {NULL, NULL}};
static const archive_member k_expansion_in_archives[] = {
    {"d2char.mpq", "data\\global\\chars\\am\\cof\\amblxbow.cof"}, {NULL, NULL}};
static const char *const k_classic_files[] = {
    "font/font.gid", "data/global/sfx/cursor/wavindx.wav", NULL};
static const char *const k_expansion_files[] = {
    "data/global/chars/am/cof/amblxbow.cof", NULL};

static int first_present(const char *root, const char *const *names) {
    for (; *names; ++names) {
        char path[2048];
        int n = snprintf(path, sizeof path, "%s/%s", root, *names);
        struct stat st;
        if (n > 0 && (size_t)n < sizeof path && stat(path, &st) == 0 && S_ISREG(st.st_mode))
            return 1;
    }
    return 0;
}

/* 1 when `<root>/<archive>` is an archive that holds `member`. Opens the
 * archive read-only and reads only its tables. */
static int archive_holds(const char *root, const char *archive, const char *member) {
    char path[2048];
    int n = snprintf(path, sizeof path, "%s/%s", root, archive);
    if (n <= 0 || (size_t)n >= sizeof path) return 0;
    d2r_mpq_archive *a = NULL;
    if (d2r_mpq_open(&a, path) != 0) return 0;
    int holds = d2r_mpq_has_file(a, member) == 1;
    d2r_mpq_close(a);
    return holds;
}

static int first_held(const char *root, const archive_member *entries) {
    for (; entries->archive; ++entries)
        if (archive_holds(root, entries->archive, entries->member)) return 1;
    return 0;
}

/**
 * Which CD keys the game will find in the game folder `root` (the folder it
 * sees as its working directory): sets *classic and *expansion to 1 when a
 * Diablo II (16-character) respectively Lord of Destruction (26-character)
 * key is there — first where the retail installer puts them (inside
 * `d2sfx.mpq` and `d2char.mpq`), then as a loose file. Returns 1 only when
 * both are present. Reads no key material: it only asks whether the
 * archives hold the names and whether the files exist.
 */
int d2r_apple_battlenet_keys_present(const char *root, int *classic, int *expansion) {
    int c = 0, e = 0;
    if (root && root[0]) {
        c = first_held(root, k_classic_in_archives) || first_present(root, k_classic_files);
        e = first_held(root, k_expansion_in_archives) || first_present(root, k_expansion_files);
    }
    if (classic) *classic = c;
    if (expansion) *expansion = e;
    return c && e;
}

d2r_apple_network_policy d2r_apple_network_policy_decide(int battlenet) {
    d2r_apple_network_policy policy;
    policy.real = battlenet != 0;
    policy.allowlist = policy.real ? "0.0.0.0/0" : NULL;
    return policy;
}

int d2r_apple_network_policy_apply(const d2r_apple_network_policy *policy) {
    if (!policy || !policy->real) return policy ? 0 : -1;
    /* The list first: an invalid one must leave the mode where it was. */
    if (d2r_winsock_set_allowlist(policy->allowlist) != 0) return -1;
    if (d2r_winsock_set_mode(D2R_WINSOCK_REAL) != 0) return -1;
    return 0;
}
