#include "apple_network_policy.h"

#include "d2r/winsock_adapters.h"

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
