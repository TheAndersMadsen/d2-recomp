# W63 independent Apple resource transfer review

2026-10-08 — w63-resource-transfer-review.

**ACCEPT W62's checked ownership-transfer seam at the hashes below. No blocking
finding.** This is not Apple startup integration, runtime activation, quiescence
certification, terminal child/media cleanup acceptance, or a playable-game claim.
All consumers must rebuild because the public struct has an appended field.

Read docs/FLEET.md, docs/fleet/README.md, W61_PRIMARY_HOST_INTEGRATION.md and
W62_APPLE_RESOURCE_TRANSFER.md. No applicable AGENTS.md was found. Production
and authored tests were read-only. Only this report, this lane's status/outbox,
and build/w63-resource-transfer-review/ were written. No git writes, boots,
aggregate builds, nested agents, or schedules ran. The explicit scoped review
supersedes FLEET's aggregate-build default.

## Hash-bound scope

```text
2f5f3806f6641839c06a9f8c94d4bad4f800aaa013d98dc66b759d84cd8ae415  platform/apple/apple_resources.c
89d65555c76dfcb0cddbe9ec6f5b02242f63992c4f3637bc2c7176b168ff3156  platform/apple/apple_resources.h
478d2d916074f38573540583afc689504b333174426d872e6257d15c8a95f087  tests/astra_wave62/resource_transfer_test.c
33cd8911dd6399150578f76209153355ffe2eaf6f1728ba8a0a0bf3dcbe0b138  tests/astra_wave62/resource_transfer_recipe.py
```

Independent evidence root:
`build/w63-resource-transfer-review/review-q1j66nj3/`.
Its `inputs.json` seals 22 files, including callers and guidance; `snapshot/`
contains exact copies. The unmodified W62 recipe ran from that snapshot, so its
own `build/w62-apple-resource-transfer/verify-stgy1yz5/` is nested inside this
lane's snapshot, not the shared W62 build lane. That inner evidence contains
13 frozen compilation inputs, command arguments/stdout/stderr, executable/output
hashes and drift results. The recipe-input manifest hash exactly reproduces
W62's reported `18cd2cecc5a40320a0969f6e297ed44b9e91672cd2b6162ae75c944fd56080c5`.
Acceptance is tied to these bytes, not to unrelated concurrent worktree changes.

## Independent findings

1. **Unique arena and attached image authority:** `take_arena` checks the
   original owner's self-pointer, PREPARED state, both handles and arena health
   before writing either output. Success moves both handles then zeroes the
   complete source, including provenance and asset report. No allocation,
   detachment, destruction or fallible operation follows the first assignment.
   `pe_image.c:605-606` attaches the loader record; `address_space.c:163-180`
   retains attached records on destruction refusal and releases them only after
   arena storage release succeeds. The recipient owns checked arena destruction;
   the attached image must never be destroyed separately and becomes invalid
   when arena destruction succeeds. A downstream prepare refusal before
   acquisition leaves that authority in the output slots for checked cleanup.
2. **Rejections and alias checks:** NULL arguments, source/output range overlap,
   output/output range overlap, occupied slots, provenance/state/handle failure
   and terminal arena all reject before source/output mutation. The integer
   subtraction overlap test avoids endpoint overflow and unrelated-pointer
   ordering. Alias rejection precedes typed slot dereference. Diagnostics are
   deliberately changed and must be disjoint from source and outputs as required
   by the API; the unchanged guarantee does not cover callers violating this
   precondition. Missing-handle and arbitrary partial-overlap branches were
   inspected, not claimed as separately exercised fixture cases.
3. **Copies, borrows and relocation:** prepare records `owner_identity = r`
   immediately after arena acquisition, before any loader failure. Move and
   destroy reject a copied owner or one populated only with borrowed public
   handles. They reject stale copies without consulting the former arena,
   including after recipient destruction. Copying or relocating a live owner
   (including reallocating an enclosing object) is forbidden; it does not
   transfer authority. A pointer to a stable owner can be passed normally.
   This is trusted C bookkeeping, not protection against intentional field
   forgery, concurrent access or resource-object lifetime violations.
4. **Failure retention and retry:** failed load cleanup retains valid original
   provenance and CLEANUP_REQUIRED state, even if no public image was returned.
   Failed destroy retains handles and provenance, disables move/reprepare, and
   supports retry on the same owner. Successful destroy zeros it. Recipient
   destruction refusal likewise leaves both moved handles with the recipient.
   The authored tests exercise refusal then success in these paths; they do not
   inject an arbitrary number of consecutive failures. Inspection shows no retry
   counter or one-shot consumption in the wrapper API.
5. **Source reuse/destruction:** move empties the source; repeated empty destroy
   cannot touch transferred aliases. Reprepare owns a different arena while the
   recipient remains live; destroying the re-prepared source does not release
   the transferred image. The fixture observes exactly one release of that
   image and checks retained readability until recipient release succeeds.
6. **Quiescence:** caller must stop admission, actually join users, unbind TEBs,
   clear CPU/dispatcher/raw borrows and externally serialize operations. The API
   does none of these. Pointer identity proves neither joins nor safe execution.
   The transfer leaves global thunk allocation unchanged and does not start any
   guest. W61's other lifecycle, closure and product blockers remain separate.

## Actual caller compatibility audit

Repository-wide `rg` for `apple_resources` and inspection of each executable
caller found no existing live-owner relocation or manual borrowed-owner
construction outside W62's deliberate refusal tests:

- `platform/apple/checks/resources_test.c:60` uses a zero-initialized automatic
  owner, always preparing and destroying its original address. This entire
  existing fixture is included unchanged and executed by W62 in all four runs.
- `tests/astra_wave26/resource_cycle_test.c:132` uses the same stable automatic
  owner pattern across repeated prepare/destroy cycles. Its local memory/image
  variables are borrows; they do not manufacture another resource owner.
- `tests/astra_wave25/session_completion_test.c:159` zero-initializes the embedded
  resource member through a designated initializer of automatic `fixture f`.
  Prepare at line 161 and destruction at lines 224-225 use `&f.resources` at the
  same address; callbacks borrow `&f`, with no enclosing-object copy/relocation.
- `tests/astra_wave21/public_header_verify.py` references types/signatures and a
  NULL destroy probe; its uninitialized declaration is not passed to prepare.
- `platform/apple/app_main.c` contains no resource owner or calls to this API.
  Import completion only changes readiness; its `retained_arena` belongs to the
  separate arena capability check. No preparation-to-runtime path is activated.
  CMake's optional `d2rapple_resources` target and preparation check consume the
  public header normally. No app changes are required by this seam.

Existing prepare/destroy signatures and zero-initialization patterns are source
compatible. Appending `owner_identity` changes sizeof/layout: rebuild **all**
consumers and the library together, including enclosing structs, tests and any
external users. Old object files are not binary compatible. W25/W26 and Apple
app compatibility here is source inspection, not a claim that their full tests
or an Apple target build were executed.

## Executed verification

From the repository root:

```sh
nice -n 10 timeout 510 python3 build/w63-resource-transfer-review/verify.py > build/w63-resource-transfer-review/verify.log 2>&1
nice -n 10 timeout 30 python3 tools/repo_guard.py tree
```

Both exited 0. Actual output excerpts:

```text
REVIEW=build/w63-resource-transfer-review/review-q1j66nj3
EVIDENCE=build/w62-apple-resource-transfer/verify-stgy1yz5
VERIFIED=gcc
VERIFIED=gcc-asan-ubsan
VERIFIED=clang
VERIFIED=clang-asan-ubsan
PASS: GCC/Clang, both ASan+UBSan, legacy and transfer fixtures
INPUTS_SHA256=18cd2cecc5a40320a0969f6e297ed44b9e91672cd2b6162ae75c944fd56080c5
LIVE_DRIFT=[]
REVIEW_INPUTS_SHA256=1b7e9e16340b3f5db25722a851a63f6d30e3e589488c5b78e9f182a0f368cc86
REVIEW_LIVE_DRIFT=[]
PASS: independent frozen W62 reproduction
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Each configuration printed:

```text
apple resources: PASS (injected reserve/release failure, retained ownership/retry)
apple resources: PASS (authored assets/PE, identity/size/invalid inputs, mapping, repeated prepare/destroy)
resource transfer: PASS (rejections unchanged; unique move; source reuse; retained retry; attached image freed once)
```

Serial nice 10; GCC 16.1.1 and Clang 22.1.8 on aarch64 Linux; C11
`-Wall -Wextra -Werror`; ASan+UBSan with leak detection and halt-on-error.
Original recipe limits compile commands to 90 seconds, fixture runs to 40
seconds, and the fixture has a 30-second alarm. Outer execution is bounded too.
No sanitizer diagnostics occurred. System compiler/libraries are external,
not frozen. Terminal status and reserve/destroy failure are linker-wrapper
injections; these runs do not reproduce an actual kernel release failure or
rollback-terminal transition. The real arena/PE implementations perform normal
loading and final cleanup.

No production change is requested. Next: the integrating host owner can consume
this explicit move under its own checked acquisition/cleanup contract, after
all required users are quiescent and every consumer is rebuilt.
