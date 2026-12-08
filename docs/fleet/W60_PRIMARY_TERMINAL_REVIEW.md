# W60 independent primary terminal repair review

2026-10-08 — w60-primary-terminal-review

**ACCEPT W57's terminal cleanup repair for the exact source closure below. No
blocking finding remains in this reviewed adapter cleanup slice.** W56's original
borrowed-mode dead end is reproduced; explicit exclusive ownership transfer now
provides checked, retryable whole-arena destruction and normal-return discharge.
This is not approval of native gameplay activation, production start wiring,
arbitrary guest certification, native playback or nonlocal unwind.

Read FLEET.md, fleet/README.md, W55_PRIMARY_ADAPTER.md,
W56_PRIMARY_REVIEW.md and W57_PRIMARY_TERMINAL_REPAIR.md; reviewed both adapter
files, the complete fixture/recipe and relevant address-space, PE metadata,
runtime/runtime-session, Apple/session and child-group lifetime code read-only.
Observed HEAD: `20ffe9a3e9896e2aa11234e6de3f86d8dbffcb6a`. Acceptance binds source
hashes, not an assumption that concurrent worktree changes belong to HEAD.
Only this report, own status/outbox and build/w60-primary-terminal-review were
written. No production edits, git writes, boots, aggregate builds, schedules or
nested agents. Explicit task scope overrides the generic aggregate-check rule;
root retains aggregate/build-registration obligations.

## Findings and ownership boundary

- `game_primary.c:82–93`: take_arena requires the adapter owner thread, matching
  nonempty arena handle, no existing transfer, an unreleased/nonrunning adapter,
  RETIRED runtime and empty dispatch memory. Success consumes the caller handle;
  rejection leaves it unchanged. It transfers arena destruction authority only.
  Header requirements are essential: pointer identity cannot distinguish a
  forged borrowed alias from the unique owner, and neither RETIRED nor finished
  establishes actual joins. The aggregate owner must consolidate authority and
  retire every arena user before transfer. This is an explicit C ownership
  contract, not a checked capability or reference-counted alias registry.
- `game_primary.c:95–122`: borrowed healthy release preserves the original region
  ledger behavior. Borrowed terminal release refuses without attempting arena
  destruction. Transfer supplies the missing legal completion path. A terminal
  arena skips all region operations; a region failure that creates terminal
  state returns FAILED, then the next retry uses checked whole-arena destruction.
  Failed destruction retains the pointer, ownership flag, remaining ledger and
  runtime/session dependencies. Successful destruction alone clears those
  borrows/ledger and latches READY. No arena access follows successful destroy;
  repeated READY returns before consulting the cleared pointer.
- `address_space.c:163–179`: failed arena munmap returns before freeing tracking
  arrays or attached metadata. Success unmaps, frees those arrays, releases
  attached owners, then frees the arena. PE image_release frees metadata only,
  without reading guest pages. The fixture's attached owner counter supplements
  sanitizer coverage of the real PE allocation. Runtime retirement clears its
  memory/image aliases before transfer. Invalid image aliases must be nulled,
  never separately destroyed after successful transferred cleanup.
- Runtime-session cleanup orders media release, Apple session destruction,
  runtime retirement, resources READY, then runtime destruction. Actual primary
  pthread_join precedes the Apple fence. The child barrier performs real joins;
  producer/output fixture joins call the real pthread_join too. Primary/child
  injected join failures retain earlier stages. Setup tests also join actual
  workers. The API cannot establish these external joins on behalf of callers.
- Runtime destruction, not arena READY, destroys an owned guest session and
  clears the process token. Borrowed guest sessions survive until their external
  owner frees them. The independent extra probe specifically tests token busy
  and unchanged guest lifetime after arena READY and before runtime destruction,
  then successful preparation against a separate healthy arena afterward.

No production changes are requested. Persistent OS destroy failure remains a
retryable retained handle; recovery is destructive cleanup, never guest resume.
Terminal failure in an earlier child/media/service cleanup stage is outside this
slice: this review does not claim those independent owners can all retire a
terminal arena. Cancel/pthread_exit/longjmp/escaping traps and exhaustive races
remain outside the ordinary-return contract. ASan/UBSan is not TSan.

## Independent execution evidence

All builds were serial nice 10, C11, -Wall -Wextra -Werror, with 180-second compile
and 25-second execution bounds plus fixture alarm(20). Repaired runs use ASan
leak detection and halt-on-error UBSan, returning normally. Original W56 defect
probe deliberately uses _Exit with retained ownership, so its sanitizer run is
not a leak-free cleanup claim. System headers, compiler binaries, pkg-config
and external SDL bytes are not pinned.

Own evidence directories:

- `build/w60-primary-terminal-review/verify-0w8b85c2/`: unchanged 34-scenario
  fixture against a private frozen current source closure. The private recipe
  differs only in its output parent. Four ordinary compositions, 18 ordinary
  setup/cleanup cases, two terminal compositions (owned/borrowed guest sessions),
  two healthy transfer abort/create-refusal cases, eight terminal setup/release
  cases (stack/TEB/PEB setup plus post-return release, each session ownership).
  This verifies borrowed refusal, real mprotect operation/rollback failure,
  authority rejection cases, actual joins, two destroy retries, metadata once,
  no repeated region unmaps, session lifetime and token reacquisition.
- `build/w60-primary-terminal-review/private-2qi4yg3p/`: W57 private verifier and
  repaired W56 witness copied without modifying the reference. Executes the 22
  original ordinary cases, three borrowed FAILED/destroy-refused terminal retries,
  ownership transfer, two failed destroys and checked normal-return cleanup.
- `build/w60-primary-terminal-review/extra-geul6f13/`: independent verifier copies
  and hash-checks W55's historical frozen closure and original W56 defect probe,
  reproducing its original dead end in all lanes. Separately derives a private
  current fixture with nonempty duplicate transfer refusal and token/session
  retention checks immediately after arena READY; all 34 cases pass again.
  Historical inputs intentionally differ from current live inputs.

Manifests pin repository sources/headers and recipe inputs. Exact compiler/run
commands, complete logs, input/output hashes and drift results are retained.
The audit independently verifies frozen bytes and output hashes and recounts
34 scenarios in each focused compiler lane. Current repository closure drift
is empty. The W57 report and exact review driver hashes are recorded separately
in `review-inputs.json`.

Exact commands run (all exit 0):

```sh
nice -n 10 python3 build/w60-primary-terminal-review/verify.py > build/w60-primary-terminal-review/latest.log 2>&1
nice -n 10 python3 build/w60-primary-terminal-review/verify_private.py > build/w60-primary-terminal-review/private-latest.log 2>&1
nice -n 10 python3 build/w60-primary-terminal-review/verify_extra.py > build/w60-primary-terminal-review/extra-latest.log 2>&1
nice -n 10 python3 build/w60-primary-terminal-review/audit.py > build/w60-primary-terminal-review/audit.log
nice -n 10 python3 tools/repo_guard.py tree
```

Actual focused manifest and audit output:

```text
INPUTS_SHA256=366ac9868ff3a53d7ce39836a856f63b76c6638e42e740af665dea2abe141e4a
SCENARIOS={"gcc": 34, "clang": 34, "san": 34}
focused: FROZEN_INPUT_HASHES=OK OUTPUT_HASHES=OK LIVE_DRIFT=[]
private: FROZEN_INPUT_HASHES=OK OUTPUT_HASHES=OK LIVE_DRIFT=[]
extra: FROZEN_INPUT_HASHES=OK OUTPUT_HASHES=OK CURRENT_CLOSURE_DRIFT=[] (original is historical)
PASS W60 evidence integrity
```

Actual private repaired witness output:

```text
RUN=/srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w60-primary-terminal-review/private-2qi4yg3p
INPUTS_SHA256=196586caa4786c3ff227926d4e3d3b981ba129dc4ba9babd8fdaef2d51cf2e03
gcc: PASS repaired private witness: actual join/retire; failed destroy retains; checked cleanup frees owned session
clang: PASS repaired private witness: actual join/retire; failed destroy retains; checked cleanup frees owned session
san: PASS repaired private witness: actual join/retire; failed destroy retains; checked cleanup frees owned session
LIVE_DRIFT=[]
PASS private terminal cleanup witness (normal return; leak detection enabled)
```

Actual independent original/ordering output:

```text
RUN=/srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w60-primary-terminal-review/extra-geul6f13
original_INPUTS_SHA256=25124f3a3e90ff3b0665ef355cf96fb683fe5a80da4057b67020665b1bf203a2
gcc: CONFIRMED terminal rollback: actual join/retire; repeated release FAILED; adapter destroy refused; no ordinary retry progress
clang: CONFIRMED terminal rollback: actual join/retire; repeated release FAILED; adapter destroy refused; no ordinary retry progress
san: CONFIRMED terminal rollback: actual join/retire; repeated release FAILED; adapter destroy refused; no ordinary retry progress
ordering_INPUTS_SHA256=2e8ef89ccdef654695c9cf5dbf2b8a800c8fdc532da9747171b49454ab630c2b
gcc: PASS 34 scenarios with nonempty duplicate refusal and token retained after arena READY
clang: PASS 34 scenarios with nonempty duplicate refusal and token retained after arena READY
san: PASS 34 scenarios with nonempty duplicate refusal and token retained after arena READY
LIVE_DRIFT=[]
PASS original defect reproduction and independent discharge-order checks
```

Repository guard output:

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

## Exact accepted implementation and dependency hashes

```text
acd3d817b592b9e88f412ce20aaa2a3bfc864c6a96fd889a77b7fd311074982e  platform/host/game_primary.c
940f14499c565836e67285b97374b11a6f08b5c8f28a1268192ccf15ad3cc473  platform/host/game_primary.h
304c129739b32648bdb964965381acc5e8cf26f89b0235a2aca8ecd21584aca1  tests/astra_wave55/primary_adapter_test.c
89de8898124bfafd60a6e4222043d0c8de0e6ffec9627ef17ac5f8f4804f5cca  tests/astra_wave55/recipe.py
839d0efd7b72aa5624ae922d5733f96c8a9f8168815ac5f5689b8727b06fdfb8  runtime/src/address_space.c
257a96a3526ca9f03e223b4d3fcccc5593020015c48fd878d60dad56e5df846d  platform/host/game_runtime.c
a8e19967f663e7f244c7b4d5ddd297df1d631d7e20aa21dc4f0b4260a9a16250  platform/host/game_runtime_session.c
```

Status: done, hash-bound acceptance of the W57 terminal adapter cleanup repair.
Next: integration owner may consider the existing callback/resource hook only
after independently establishing exclusive arena authority, actual native joins,
service wake/completion policy and exact reachable guest/import/callback closure.
No native gameplay activation claim.
