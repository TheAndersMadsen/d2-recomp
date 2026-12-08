# Apple resource preparation prerequisite

`platform/apple/apple_resources.{c,h}` is an optional portable coordinator for
asset scanning, bounded Game.exe reading, exact-byte identity verification,
production arena reservation and existing PE mapping. It is not an Apple game
initializer. The current asset, arena-check and session APIs did not own this
combined lifetime: the arena check releases its test reservation immediately,
asset scanning closes its archives, and session startup borrows an already
prepared runtime. This module uses those existing asset and arena/PE primitives
without duplicating parsing or introducing a second arena abstraction.

Zero-initialize a `d2r_apple_resources` once. `prepare` requires an explicit
verifier callback that accepts the exact in-memory bytes passed to `d2r_pe_load`.
Production integration must compare these bytes against the generated native
library's expected PE identity. The module supplies no hashing implementation
and does not certify the callback. Tests deliberately use only authored bytes.
Game.exe must be a regular non-symlink file, 1..64 MiB; its read buffer is freed
before return. Canonical asset names and required/optional policy come directly
from apple_assets. MPQs are validated but not retained or mounted; absence of
optional movies passes, an invalid present optional archive fails.

The owner exposes these states:

- EMPTY: no owned arena/image; prepare permitted. A failed scan can retain its
  report for diagnostics.
- PREPARED: owns a production 4-GiB arena and an attached PE image at its preferred
  base. Callers may borrow them but must never separately destroy either.
- CLEANUP_REQUIRED: only destroy retry is permitted. A failed arena destruction
  retains pointers, including loader records; successful destruction invalidates
  all image handles and zeros the owner. Reprepare cannot overwrite this owner.

Destroy releases the arena directly, which already owns all attached PE records,
including records retained by a failed loader rollback. There is no double PE
unload and no resetting of process-global thunk allocation. Prepare on a live
owner is rejected unchanged; destroy on empty/NULL succeeds. Return values are
1 success, 0 failure. Diagnostics accept NULL/zero capacity.

Caller obligations: externally serialize resource and PE operations, freeze the
install folder during preparation, keep the owner alive, and before destruction
join all guest children, unbind arena TEBs, clear dispatcher/CPU/raw references,
and complete session/audio cleanup. Verification covers bytes loaded into the
PE, but asset scanning does not pin archive descriptors or establish a filesystem
snapshot. No hostile concurrent folder mutation guarantee is provided. The
underlying PE loader's global thunk lifetime remains its existing contract;
repeated real imported-image loads can consume that global allocation.

Prepared is not runnable: no runtime adapters, CPU, stack, heap, TLS execution,
module registry, USER32 host, MPQ mount ordering, D2.LNG preload, guest-wide
safepoints or save/audio policy are added. The existing w17 datafile loader still
owns LoadLibraryExA flag2 raw PE mapping during guest execution; it must not be
replaced by an eagerly mapped executable image. The Apple CMake fatal launch
gate and app_main's unstarted-session path remain unchanged.

## Evidence

`platform/apple/checks/resources_test.c` creates unique fixtures below its single
argument (an ignored build directory). The PE and tiny MPQ are authored; the MPQ
is tools/mpq.py's empty archive with only its empty listfile. Tests validate
missing/invalid assets, invalid optional movie, symlink rejection, oversized PE,
exact-byte verifier rejection, malformed section and import metadata, mapping,
live-owner prepare rejection and three prepare/destroy cycles. Optional Linux
linker wrappers inject reserve/release failure without replacing real successful
mapping or cleanup. They exercise retained pointers after failed successful-load
teardown and failed-load cleanup, plus retry. This does not inject every malloc,
read, mmap or loader-internal rollback failure.

Frozen scripts, hashes and logs: `build/w21-apple-resources/run-u_6rtbdo/`.
`sh build/w21-apple-resources/run-u_6rtbdo/verify.sh` passes GCC, Clang, unwrapped
GCC and Clang ASan/UBSan with leak detection. All compilers run sequentially at
nice10 with C11 -Wall -Wextra -Werror; each run gets a unique output directory.
`python3 build/w21-apple-resources/run-u_6rtbdo/check_hashes.py` checks publication
and frozen-input hashes and reports later live dependency drift separately.

No Apple SDK, Objective-C, Metal, signing, device, Apple launch, game world frame
or multiplayer evidence. No real game bytes were read or boot performed. Per the
current task brief, native boot has menu/hero/initial-save evidence, D2.LNG and the
first missing branch are fixed, and 00464e42 -> 00464e58 belongs to w20-world.
Historical w17/w19 blockers do not supersede that newer status.

CMake registration and future host handoff are proposed in the explicitly owned
`outbox/w21-apple-resources.md`; no existing Apple/runtime/build file was edited.
