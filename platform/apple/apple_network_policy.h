/* The one place a host decides whether the game may reach the Internet.
 *
 * The game's Battle.net code is its own, unmodified; whether it is allowed
 * to open sockets at all is the host's decision, and the player's. By
 * default nothing leaves the machine: the Winsock lane is offline, and in
 * real mode its egress allowlist holds only 127.0.0.0/8. A run opts in with
 * the launch config's `battlenet` (the host's --battlenet option), and then
 * the game's own code talks to Blizzard's classic Battle.net gateways the
 * way the retail client does. Nothing here inspects, edits or fakes traffic.
 */
#ifndef D2R_APPLE_NETWORK_POLICY_H
#define D2R_APPLE_NETWORK_POLICY_H

#ifdef __cplusplus
extern "C" {
#endif

typedef struct d2r_apple_network_policy {
    /* 1: real Winsock over host sockets with the allowlist below.
     * 0: the lane is left to its defaults (offline unless the player set
     *    D2R_WINSOCK_MODE for a private TCP/IP session). */
    int real;
    /* Egress allowlist for a real run. */
    const char *allowlist;
} d2r_apple_network_policy;

/* Pure. An opted-in run needs every address: the game resolves its gateway
 * by name, and the lane's resolver answers outside names only under an
 * all-address list. Blizzard's gateways and realm servers have no fixed,
 * published range a shorter list could hold. */
d2r_apple_network_policy d2r_apple_network_policy_decide(int battlenet);

/* Applies a policy while no guest thread runs and before any lane
 * registers: sets the explicit allowlist, then the Winsock mode. Returns 0.
 * Returns -1 (and the mode unchanged) if the lane refuses the list or is
 * not quiescent. A policy without `real` changes nothing. */
int d2r_apple_network_policy_apply(const d2r_apple_network_policy *policy);

/**
 * Which CD keys the game will find in the game folder `root` (the folder it
 * sees as its working directory): sets *classic and *expansion to 1 when a
 * Diablo II (16-character) respectively Lord of Destruction (26-character)
 * key is there — first where the retail installer keeps them, inside
 * `d2sfx.mpq` (`data\global\sfx\cursor\wavindx.wav`) and `d2char.mpq`
 * (`data\global\chars\am\cof\amblxbow.cof`), then as a loose file under the
 * game's later candidate names. Returns 1 only when both are present.
 * Reads no key material: it only asks the archives whether they hold the
 * names, and whether the files exist.
 */
int d2r_apple_battlenet_keys_present(const char *root, int *classic, int *expansion);

#ifdef __cplusplus
}
#endif

#endif /* D2R_APPLE_NETWORK_POLICY_H */
