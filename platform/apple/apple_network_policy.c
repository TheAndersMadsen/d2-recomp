#include "apple_network_policy.h"

#include "d2r/winsock_adapters.h"

#include <stdio.h>
#include <sys/stat.h>

/* Where the retail game keeps its CD keys: Game.exe 1.14d builds these
 * names at run time and reads them from its working directory (the host
 * maps that onto the game folder). Listed in lookup order. */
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

/**
 * Which CD keys the game will find in `root`. Sets *classic and *expansion
 * to 1 when at least one file of that kind is readable. Returns 1 only when
 * both are present, which is what a Lord of Destruction logon needs.
 * Reads nothing: only whether the files are there.
 */
int d2r_apple_battlenet_keys_present(const char *root, int *classic, int *expansion) {
    int c = 0, e = 0;
    if (root && root[0]) {
        c = first_present(root, k_classic_files);
        e = first_present(root, k_expansion_files);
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
