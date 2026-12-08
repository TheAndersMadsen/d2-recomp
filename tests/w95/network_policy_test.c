/* w95: the host's network policy. The game may not reach the Internet
 * unless the player opted in; an opted-in run opens every address, because
 * the game resolves its gateway by name. And: which CD-key files the game
 * will find. No socket is opened here: only the lane's allowlist and mode
 * are touched. argv[1], when given, is a scratch directory for the key-file
 * test (the Makefile passes its build directory). */
#define _POSIX_C_SOURCE 200809L
#include "apple_network_policy.h"
#include "d2r/winsock_adapters.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); ++failures; } } while (0)

/* mkdir -p for `rel` under `dir`. */
static int put_dir(const char *dir, const char *rel) {
    char path[2048];
    int n = snprintf(path, sizeof path, "%s/%s", dir, rel);
    if (n <= 0 || (size_t)n >= sizeof path) return -1;
    for (char *p = path + strlen(dir) + 1; *p; ++p) {
        if (*p != '/') continue;
        *p = 0;
        if (mkdir(path, 0700) != 0 && errno != EEXIST) return -1;
        *p = '/';
    }
    return (mkdir(path, 0700) == 0 || errno == EEXIST) ? 0 : -1;
}

/* A one-byte regular file at `rel` under `dir`; its folders are made. */
static int put_file(const char *dir, const char *rel) {
    char parent[1024];
    snprintf(parent, sizeof parent, "%s", rel);
    char *slash = strrchr(parent, '/');
    if (slash) {
        *slash = 0;
        if (put_dir(dir, parent) != 0) return -1;
    }
    char path[2048];
    int n = snprintf(path, sizeof path, "%s/%s", dir, rel);
    if (n <= 0 || (size_t)n >= sizeof path) return -1;
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    fputs("x", f);
    return fclose(f) == 0 ? 0 : -1;
}

static int remove_tree(const char *path) {
    /* The test's own small tree: regular files and empty directories. */
    return unlink(path) == 0 ? 0 : (rmdir(path) == 0 ? 0 : -1);
}

static void key_files_test(const char *scratch) {
    char tmpl[1024];
    int n = snprintf(tmpl, sizeof tmpl, "%s/network-policy-XXXXXX", scratch);
    CHECK(n > 0 && (size_t)n < sizeof tmpl);
    char *dir = mkdtemp(tmpl);
    CHECK(dir != NULL);
    if (!dir) return;
    int classic = 1, expansion = 1;
    /* Nothing there: neither key. NULLs are tolerated and change nothing. */
    CHECK(d2r_apple_battlenet_keys_present(dir, &classic, &expansion) == 0);
    CHECK(!classic && !expansion);
    CHECK(d2r_apple_battlenet_keys_present(NULL, &classic, &expansion) == 0);
    CHECK(d2r_apple_battlenet_keys_present("", NULL, NULL) == 0);
    /* The classic key alone is not a Lord of Destruction logon. */
    CHECK(put_file(dir, "font/font.gid") == 0);
    CHECK(d2r_apple_battlenet_keys_present(dir, &classic, &expansion) == 0);
    CHECK(classic == 1 && expansion == 0);
    /* A directory of the right name is not a key file. */
    CHECK(put_dir(dir, "data/global/chars/am/cof/amblxbow.cof") == 0);
    CHECK(d2r_apple_battlenet_keys_present(dir, &classic, &expansion) == 0);
    CHECK(expansion == 0);
    /* With both files the game finds both keys. */
    char cof[2048];
    snprintf(cof, sizeof cof, "%s/data/global/chars/am/cof/amblxbow.cof", dir);
    CHECK(rmdir(cof) == 0);
    CHECK(put_file(dir, "data/global/chars/am/cof/amblxbow.cof") == 0);
    CHECK(d2r_apple_battlenet_keys_present(dir, &classic, &expansion) == 1);
    CHECK(classic == 1 && expansion == 1);
    /* The game's second place for the classic key counts too. */
    char gid[2048];
    snprintf(gid, sizeof gid, "%s/font/font.gid", dir);
    CHECK(unlink(gid) == 0);
    CHECK(d2r_apple_battlenet_keys_present(dir, &classic, &expansion) == 0);
    CHECK(classic == 0);
    CHECK(put_file(dir, "data/global/sfx/cursor/wavindx.wav") == 0);
    CHECK(d2r_apple_battlenet_keys_present(dir, &classic, &expansion) == 1);
    CHECK(classic == 1);
    /* Tidy the test's own tree. */
    const char *leaves[] = {"data/global/sfx/cursor/wavindx.wav", "data/global/sfx/cursor",
        "data/global/sfx", "data/global/chars/am/cof/amblxbow.cof", "data/global/chars/am/cof",
        "data/global/chars/am", "data/global/chars", "data/global", "data", "font", NULL};
    for (int i = 0; leaves[i]; ++i) {
        char p[2048];
        snprintf(p, sizeof p, "%s/%s", dir, leaves[i]);
        (void)remove_tree(p);
    }
    (void)rmdir(dir);
}

/* The retail place first: the keys inside d2sfx.mpq and d2char.mpq (built
 * by tests/w95/mpq_fixture.py). */
static void archive_key_test(const char *fixture) {
    char dir[2048];
    int classic = 0, expansion = 0;
    snprintf(dir, sizeof dir, "%s/with-keys", fixture);
    CHECK(d2r_apple_battlenet_keys_present(dir, &classic, &expansion) == 1);
    CHECK(classic == 1 && expansion == 1);
    snprintf(dir, sizeof dir, "%s/classic-only", fixture);
    CHECK(d2r_apple_battlenet_keys_present(dir, &classic, &expansion) == 0);
    CHECK(classic == 1 && expansion == 0);
    snprintf(dir, sizeof dir, "%s/no-keys", fixture);
    CHECK(d2r_apple_battlenet_keys_present(dir, &classic, &expansion) == 0);
    CHECK(classic == 0 && expansion == 0);
    snprintf(dir, sizeof dir, "%s/not-an-archive", fixture);
    CHECK(d2r_apple_battlenet_keys_present(dir, &classic, &expansion) == 0);
    CHECK(classic == 0 && expansion == 0);
    /* A loose expansion file completes the classic-only folder. */
    CHECK(put_file(dir, "data/global/chars/am/cof/amblxbow.cof") == 0);
    CHECK(d2r_apple_battlenet_keys_present(dir, &classic, &expansion) == 0);
    CHECK(classic == 0 && expansion == 1);
    snprintf(dir, sizeof dir, "%s/classic-only", fixture);
    CHECK(put_file(dir, "data/global/chars/am/cof/amblxbow.cof") == 0);
    CHECK(d2r_apple_battlenet_keys_present(dir, &classic, &expansion) == 1);
    /* Tidy the two files this made (the fixtures themselves stay). */
    static const char *const leaves[] = {
        "data/global/chars/am/cof/amblxbow.cof", "data/global/chars/am/cof",
        "data/global/chars/am", "data/global/chars", "data/global", "data", NULL};
    static const char *const folders[] = {"classic-only", "not-an-archive", NULL};
    for (int f = 0; folders[f]; ++f) {
        int n = snprintf(dir, sizeof dir, "%s/%s", fixture, folders[f]);
        if (n <= 0 || (size_t)n >= sizeof dir) continue;
        for (int i = 0; leaves[i]; ++i) {
            char p[sizeof dir + 128];
            snprintf(p, sizeof p, "%s/%s", dir, leaves[i]);
            (void)remove_tree(p);
        }
    }
}

int main(int argc, char **argv) {
    static const unsigned char loopback[4] = {127, 0, 0, 1};
    static const unsigned char outside[4] = {1, 2, 3, 4};
    static const unsigned char anywhere[4] = {0, 0, 0, 0};
    char text[512], before[512];

    /* The lane on its own: loopback only. */
    d2r_winsock_allowlist_text(text, sizeof text);
    CHECK(!strcmp(text, "127.0.0.0/8"));
    CHECK(d2r_winsock_address_allowed(loopback));
    CHECK(!d2r_winsock_address_allowed(outside));

    /* No opt-in: the decision is empty and applying it changes nothing. */
    d2r_apple_network_policy off = d2r_apple_network_policy_decide(0);
    CHECK(off.real == 0);
    CHECK(off.allowlist == NULL);
    d2r_winsock_allowlist_text(before, sizeof before);
    CHECK(d2r_apple_network_policy_apply(&off) == 0);
    d2r_winsock_allowlist_text(text, sizeof text);
    CHECK(!strcmp(text, before));
    CHECK(!d2r_winsock_address_allowed(outside));

    /* Any non-zero flag is an opt-in; the list is every address. */
    d2r_apple_network_policy on = d2r_apple_network_policy_decide(1);
    CHECK(on.real == 1);
    CHECK(on.allowlist && !strcmp(on.allowlist, "0.0.0.0/0"));
    CHECK(d2r_apple_network_policy_decide(7).real == 1);

    /* Opt-in: the list is set, and the lane accepted the quiescent switch. */
    CHECK(d2r_apple_network_policy_apply(&on) == 0);
    d2r_winsock_allowlist_text(text, sizeof text);
    CHECK(!strcmp(text, "0.0.0.0/0"));
    CHECK(d2r_winsock_address_allowed(outside));
    CHECK(d2r_winsock_address_allowed(loopback));
    CHECK(d2r_winsock_address_allowed(anywhere));

    /* Applying it again is harmless. */
    CHECK(d2r_apple_network_policy_apply(&on) == 0);

    /* A bad list is refused and leaves the active list as it was. */
    d2r_apple_network_policy broken = {1, "not a list"};
    CHECK(d2r_apple_network_policy_apply(&broken) == -1);
    d2r_winsock_allowlist_text(text, sizeof text);
    CHECK(!strcmp(text, "0.0.0.0/0"));
    CHECK(d2r_apple_network_policy_apply(NULL) == -1);

    /* The key files the game looks for. */
    key_files_test(argc > 1 ? argv[1] : (getenv("TMPDIR") && getenv("TMPDIR")[0]
                                         ? getenv("TMPDIR") : "/tmp"));
    /* The same through the archives the retail installer writes into
     * (argv[2]: the folder tests/w95/mpq_fixture.py built). */
    if (argc > 2) archive_key_test(argv[2]);

    if (failures) {
        fprintf(stderr, "network_policy_test: %d failed\n", failures);
        return 1;
    }
    puts("network_policy_test: offline unless opted in; opt-in opens 0.0.0.0/0; "
         "CD-key files found inside d2sfx.mpq/d2char.mpq and in both loose places "
         "the game looks; no socket opened");
    return 0;
}
