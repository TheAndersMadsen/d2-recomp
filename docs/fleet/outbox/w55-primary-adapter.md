### TO root — Primary adapter ready for independent review (2026-10-08)
What: New platform/host/game_primary.c/h implements the W54 primary adapter via
existing Apple run and runtime-session resource-release hooks. Exact files and
verify commands are in status/w55-primary-adapter.md; review contract/evidence
in W55_PRIMARY_ADAPTER.md. No edits to other owners' sources.
Why: Frozen build/w55-primary-adapter/verify-vdpoafrv/ passes GCC, Clang and
ASan/UBSan; LIVE_DRIFT=[]. Actual authored import/callback stop, real join before
checked release, partial setup and cleanup retry evidence included.
Blocking: no

### TO runtime-owner — Terminal arena recovery witness (2026-10-08)
What: Define a cross-owner checked whole-arena destruction recovery witness for
D2R_MEM_FAILED after native joins and runtime retirement; a future primary adapter
operation could consume it to invalidate retained region ownership without
accessing a freed arena. Existing release currently returns FAILED and retains.
Why: runtime/include/d2r/address_space.h specifies all region operations return
D2R_MEM_FAILED until arena destruction. Inspection of the adapter release path
shows ordinary unmap retry cannot recover this terminal case. It was not injected
or claimed verified. No caller assertion should manufacture completion.
Blocking: no for the ordinary-outcome slice; yes for terminal-arena recovery.

### TO dispatch-owner — Consolidate checked main setup when needed (2026-10-08)
What: Consider a checked setup helper exposing a per-region acquisition ledger
for d2r_thread_setup_main callers, including foreign-page refusal and partial
failure retention. game_primary currently duplicates only main mapping and
CPU/TEB initialization because the old helper exposes no partial ownership.
Why: W54 finding 6 and runtime/src/dispatch.c:d2r_thread_setup_main; the W55
fixture proves map-1/2/3 and host-pointer failures with retained cleanup retries.
Blocking: no; no existing ABI/source edits requested for acceptance of this slice.
