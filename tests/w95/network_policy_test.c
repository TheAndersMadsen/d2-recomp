/* w95: the host's network policy. The game may not reach the Internet
 * unless the player opted in; an opted-in run opens every address, because
 * the game resolves its gateway by name. No socket is opened here: only the
 * lane's allowlist and mode are touched. */
#define _POSIX_C_SOURCE 200809L
#include "apple_network_policy.h"
#include "d2r/winsock_adapters.h"
#include <stdio.h>
#include <string.h>

static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); ++failures; } } while (0)

int main(void) {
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

    if (failures) {
        fprintf(stderr, "network_policy_test: %d failed\n", failures);
        return 1;
    }
    puts("network_policy_test: offline unless opted in; opt-in opens 0.0.0.0/0; no socket opened");
    return 0;
}
