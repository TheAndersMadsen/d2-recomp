# W62 checked Apple resource transfer

2026-10-08 — w62-apple-resource-transfer. Implements W61 blocker 3's resource
ownership seam only. No Apple startup integration, guest execution, native
playability, or game activation is established.

## Ownership inspected and API

`d2r_pe_load` attaches loader records to the arena. `d2r_mem_destroy` releases
those records only after successful arena destruction; failure retains them.
The prior resource API exposed memory/image as borrows and had no move operation.
Copying either pointer did not transfer destruction authority.

The new operation is:

```c
int d2r_apple_resources_take_arena(d2r_apple_resources *resources,
    d2r_memory **memory, d2r_pe_image **image, char *error, size_t capacity);
```

Pass the **original**, healthy PREPARED resource object and two distinct NULL
output slots outside that object. Success returns 1, transfers sole arena
ownership and its attached-image handle, then zeros the entire source. The
recipient owns checked arena destruction and must retain both handles on failed
destruction. Image metadata remains attached; do not independently destroy the
image. Successful arena destruction invalidates the image handle, which must
then be cleared without dereferencing it. A consumer may explicitly move this
same authority onward using its own checked ownership API.

Rejection returns 0 without changing the source or output slots. Checked cases:
NULL arguments, output/source or output/output overlap, occupied output slots,
nonoriginal owner, non-PREPARED state, missing handles, and terminal arena.
Diagnostic storage must be disjoint from source/outputs. A CLEANUP_REQUIRED
owner must retry its existing destroy API; moving is not a cleanup bypass.

Preparation records an address-bound `owner_identity` after arena acquisition,
including failed-load cleanup paths. This appended private field rejects both a
struct copy and a struct populated only with borrowed public handles. Destroy
also rejects a nonoriginal owner before touching memory, so stale copied aliases
cannot release or consult the moved/freed arena. All public fields are read-only
to callers. This is trusted C ownership bookkeeping, not protection against
intentional field forgery, use-after-free of the resource object, or races.
Never relocate/copy a live resource owner. Existing zero-initialized callers and
prepare/destroy signatures remain source-compatible; consumers must rebuild for
the changed struct size. Existing callers already prohibit live-owner copying.

The caller must stop admission, join every user, unbind TEBs and clear
CPU/dispatcher/raw borrows before moving, and externally serialize all resource
and arena operations. The API cannot infer those facts from pointer equality.
It neither allocates nor destroys anything, detaches PE records, resets global
thunks, or starts execution. Its success does not certify a guest closure.

An emptied source can be destroyed repeatedly or prepared again without touching
the transferred arena. A fresh preparation grants ownership only over its new
arena. The transfer has no fallible operation after it starts assigning outputs.

## Executed checks

Exact commands from repository root:

```sh
nice -n 10 timeout 480 python3 tests/astra_wave62/resource_transfer_recipe.py > build/w62-apple-resource-transfer/final-run.log 2>&1
nice -n 10 timeout 30 python3 tools/repo_guard.py tree
```

Both exited 0. Selected actual output (compiler version banners omitted):

```text
EVIDENCE=build/w62-apple-resource-transfer/verify-cezv146h
VERIFIED=gcc
VERIFIED=gcc-asan-ubsan
VERIFIED=clang
VERIFIED=clang-asan-ubsan
PASS: GCC/Clang, both ASan+UBSan, legacy and transfer fixtures
INPUTS_SHA256=18cd2cecc5a40320a0969f6e297ed44b9e91672cd2b6162ae75c944fd56080c5
LIVE_DRIFT=[]
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Each configuration printed:

```text
apple resources: PASS (injected reserve/release failure, retained ownership/retry)
apple resources: PASS (authored assets/PE, identity/size/invalid inputs, mapping, repeated prepare/destroy)
resource transfer: PASS (rejections unchanged; unique move; source reuse; retained retry; attached image freed once)
```

The recipe snapshots 13 local inputs and compiles exclusively from that snapshot,
serially at nice 10. All builds use C11 `-Wall -Wextra -Werror`; both sanitizer
runs use ASan/UBSan with leak detection and halt-on-error. Individual commands
are bounded at 90 seconds, fixture runs at 40 seconds with a 30-second alarm.
`commands.json` stores exact arguments/output; `inputs.json` and `outputs.json`
seal source and output hashes; `drift.json` reports live/frozen drift. Compiler
banners identify GCC 16.1.1 and Clang 22.1.8 on aarch64 Linux. System compiler,
libc, zlib and bzip2 bytes are external dependencies, not frozen source inputs.
Baseline resource source/header copies precede editing in
`build/w62-apple-resource-transfer/baseline-m0x_k6cw/`.

The fixture reuses the authored PE and empty MPQ conventions and executes the
original resources test unchanged before its own checks. Link wrappers inject
reserve/destruction refusal and a terminal-status predicate; the latter checks
the transfer gate, not a real rollback-terminal transition. Destruction uses the
real arena/PE implementations after injection is disabled. A wrapped `free`
counts exactly one release of the transferred PE metadata; ASan/leak checks
cover accidental double release or leaks. Byte comparisons verify unchanged
rejections; moved payload/entry remain readable; source reprepare/destroy,
recipient failure/retry and stale-copy destruction cannot touch moved aliases.
No game bytes are needed. No shared archives, aggregate builds, boots, exports,
Apple app changes, git writes, schedules, or nested agents were used. The scoped
serial checks supersede the fleet aggregate-build default for this assignment.

## Handoff

The host owner can consume the two output slots through its proposed checked
prepare API after this move succeeds. Do not pass addresses of resource fields
as outputs or feed borrowed resource fields directly to the host. If downstream
prepare refuses before acquisition, these local output slots still own the
arena and attached image and need checked cleanup or a later ownership move.
This lane has not modified any consumer. W61's child/media terminal cleanup,
cooperative closure and product control blockers remain separate work.
