# W66 Apple primary host owner

2026-10-08 — w66-apple-host-owner

Implemented an explicit opt-in opaque ownership bridge from accepted `119e6cc`
Apple resources to accepted `5e26aa0` primary host. Dependencies, app_main and
CMake gates are unchanged. No git writes, nested agents, schedules, boots, game
activation, aggregate builds or shared archives. Read FLEET.md, fleet/README.md,
W63_RESOURCE_TRANSFER_REVIEW and W65_PRIMARY_ORIGIN_REVIEW. No applicable
AGENTS.md found. The explicit scoped checks supersede the fleet aggregate default.

## Ownership contract

The bridge allocates stable storage before calling the actual checked
`d2r_apple_resources_take_arena`. Allocation or move refusal frees only that
empty storage and leaves source/output unchanged. After successful move, it
publishes the opaque owner before calling host prepare. The accepted host
acquisition contract preserves exactly one destruction authority:

- Before host acquisition, both moved raw handles remain inside the bridge.
  Abort calls real checked arena destruction; failure retains both handles and
  returns -2. Image is attached and never separately destroyed. Success clears
  both handles and records completion without inventing a run snapshot.
- After host acquisition, the raw slots are cleared and the returned host stays
  inside the bridge, including prepare failure. Start/stop/poll/abort/destroy
  delegate to that host and preserve its result and cleanup retry semantics.

Destroy requires completed cleanup and retains the owner on refusal. There is
no automatic cleanup on prepare failure, raw-handle getter, borrowed-owner
construction or reprepare of an occupied owner. Caller must inspect the output
on any prepare failure and abort/retry/destroy it when non-NULL. An empty source
can be destroyed independently. Creator-thread checks and a driving guard reject
wrong-thread or callback reentry, including raw cleanup callbacks.

Caller-established quiescence remains mandatory before move: stop admission,
join users, unbind TEBs and clear CPU/dispatcher/raw borrows. The bridge does not
prove quiescence, serialize competing callers, verify arbitrary closure identity,
or expand the accepted host's authored-only admission. Output/diagnostic/result
storage must satisfy documented disjointness. Context lifetime and exclusion of
external legacy-global mutation remain caller contracts. Started workers require
stop/poll; abort is for unstarted owners. No general launcher/native game claim.

## Verification and coverage

Executed from repository root, serial with nice 10 and outer time bounds:

```sh
nice -n 10 timeout 850 python3 tests/astra_wave66/recipe.py
nice -n 10 timeout 30 python3 build/w66-apple-host-owner/verify-k9bbn1k1/audit.py
nice -n 10 timeout 30 python3 tools/repo_guard.py tree
```

All exited zero. Each GCC/Clang normal and ASan+UBSan configuration printed:

```text
apple resources: PASS (authored assets/PE, identity/size/invalid inputs, mapping, repeated prepare/destroy)
PASS bridge scenario 0 (retries=0)
PASS bridge scenario 1 (retries=0)
PASS bridge scenario 2 (retries=0)
PASS bridge scenario 3 (retries=0)
PASS bridge scenario 4 (retries=0)
PASS bridge scenario 5 (retries=0)
PASS bridge scenario 6 (retries=2)
PASS bridge scenario 7 (retries=0)
PASS bridge scenario 8 (retries=0)
PASS bridge scenario 9 (retries=0)
PASS bridge scenario 10 (retries=2)
PASS bridge scenario 11 (retries=2)
PASS bridge scenario 12 (retries=2)
PASS bridge scenario 13 (retries=2)
PASS 14 Apple move/primary host scenarios; real joins and exactly-once image/arena release
```

Final output:

```text
PASS GCC/Clang and both ASan+UBSan lanes
INPUTS_SHA256=bb63aeba1091ab8ed31292fbee55025486d206fade3557284ae3fa9a99d023ac
OUTPUTS_SHA256=5f55418b2570e29afc2a5424800a1af6453966f54cf0765a8bdfeb61fb765924
FROZEN_INPUT_HASHES=OK
LIVE_DRIFT=[]
PASS manifest/output/generated audit; 14 scenarios x 4; LIVE_DRIFT=[]
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Scenarios cover natural return/EAX, cooperative guest ExitProcess, polling body
with explicit stop, prepared abort, bad admission, host allocation refusal after
move, input creation failure after acquisition, session creation failure,
runtime identity refusal, bridge allocation refusal before move and successful
retry, two raw release failures, two running arena release failures, two running
runtime-destroy failures and two abort runtime-destroy failures. Every scenario
also exercises empty/copied move rejection, occupied-output refusal, wrong-thread
controls, premature destroy refusal, empty-source destroy, callback reentry and
idempotent empty destroy. Tests count attached image free and a separate attached
arena marker exactly once; running scenarios require successful real pthread_join
before marker release. Final destroy results exactly match completion results.

The recipe imports only the reusable source list and authored PE builder from
the hash-pinned W62/W64 host recipe. It reuses the existing resource check and
its authored empty MPQ bytes; generated assets are private. The actual resource
prepare, checked move, host prepare and lifecycle operations run unmodified.
Link wrappers inject refusal only (calloc, input creation, munmap and runtime
destroy); normal joins, releases and frees call the real implementations.
No successful cleanup is stubbed. These are injected refusal tests, not actual
kernel failures. Terminal-arena and stop-origin race proofs remain the accepted
W63/W65 dependency coverage, not new claims from this integration test.

C11, -Wall -Wextra -Werror, serial 180-second compilation bounds, 35-second
execution bounds and alarm(25); sanitizers enable leak detection and fatal UB.
No sanitizer diagnostics. Source/header closure is frozen before compilation;
commands/stdout/stderr, compiler versions, generated asset hashes, executable
hashes and drift are retained in the unique private run. System headers/libraries
are not frozen. A first attempt (`verify-c1vw_x5_`) stopped before compilation
because the recipe's asset-table regex expected a trailing comma instead of a
closing brace. The corrected recipe produced the complete passing run above.
The supplemental audit verifies inputs, generated files, outputs, successful
commands, scenario counts and live drift; it is not an independent agent review.

## Exact implementation and accepted dependency hashes

```text
165a1807dacc09dbbcda73a3bbeb1480b35bbe2c34da72382da42531062d9dde  platform/apple/apple_primary_host.c
60e2a1a43aa9971557b37bffae9edc41a545d7e8bf480494646ea87b14f71a0e  platform/apple/apple_primary_host.h
a055550ee7dac95e3cb7e8c15b856027c72731a358fdf7ac7b5d6849e8067865  tests/astra_wave66/apple_primary_host_test.c
4dfdb34748eca2ec812d8cfdcd916bfefe2ddfcbaae0fc952fa35e7803d0ea69  tests/astra_wave66/recipe.py
2f5f3806f6641839c06a9f8c94d4bad4f800aaa013d98dc66b759d84cd8ae415  platform/apple/apple_resources.c
89d65555c76dfcb0cddbe9ec6f5b02242f63992c4f3637bc2c7176b168ff3156  platform/apple/apple_resources.h
adc1084c6eafd33da1ea30c7ac6704d2abfc6e4133e6c96667826955e51fc713  platform/host/game_primary_host.c
0f4fe92cb102a15b600d5f1121885d4a92cd1a8f95e0a26bb4289a14e02f0048  platform/host/game_primary_host.h
```

Read-only `git show 119e6cc:platform/apple/apple_resources.c | sha256sum` and
`git show 5e26aa0:platform/host/game_primary_host.c | sha256sum` confirmed the
accepted implementation identities. The recipe rejects drift of these four
accepted production files and the reused host recipe before building. The
manifest also seals unchanged app_main/CMake inputs and all compiled headers.

STATUS: done within authored-only ownership integration scope.
PROPOSALS: none; existing APIs were sufficient.
NEXT: independent review of bridge ownership branches and retained-failure tests;
keep application activation and real-closure acceptance separate.
