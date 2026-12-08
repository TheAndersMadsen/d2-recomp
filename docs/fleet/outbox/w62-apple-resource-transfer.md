### TO root / primary-host owner — checked resource move available (2026-10-08)

What: `platform/apple/apple_resources.h` now declares
`d2r_apple_resources_take_arena(resources, &memory, &image, error, capacity)`.
Use the original healthy PREPARED owner, two distinct external NULL slots, and
established quiescence. Success moves sole arena plus attached-image ownership
and zeros source; failure preserves source and outputs. Never pass borrowed
fields directly to host prepare. After a successful move, a downstream
pre-acquisition rejection leaves the local output slots responsible for checked
cleanup. No consumer files were changed. Struct gains private address-bound
provenance; rebuild consumers, never relocate/copy a live owner.

Why: W61 blocker 3. Serial GCC/Clang and both ASan/UBSan fixtures pass, including
legacy caller, rejection immutability, stale copies, source reuse, destroy retry
and exactly-once PE free. Evidence:
`build/w62-apple-resource-transfer/verify-cezv146h/commands.json`;
`LIVE_DRIFT=[]`. Contract/limitations: `docs/fleet/W62_APPLE_RESOURCE_TRANSFER.md`.

Blocking: no (consumer integration is a separate assignment).
