# W68 independent Apple primary host bridge review

2026-10-08 — w68-apple-host-review

**ACCEPT W66 at the exact hashes below, within the existing authored-only host
and serialized creator-thread contracts. No blocking finding.** This does not
activate Apple application gates or establish general game execution.

Read docs/FLEET.md, docs/fleet/README.md, W66_APPLE_HOST_OWNER.md,
W63_RESOURCE_TRANSFER_REVIEW.md and W65_PRIMARY_ORIGIN_REVIEW.md. Reviewed the
bridge C/header, complete fixture/recipe and actual resource, arena, PE, primary,
host, runtime/session composition and native/Apple session dependencies. No
applicable AGENTS.md was found. Only this report, own status/outbox and
build/w68-apple-host-review/ were written. No git commands, production edits,
nested agents, schedules, boots, aggregate builds or shared archives. The explicit
no-aggregate review scope supersedes FLEET's generic aggregate check instruction.

## Hash-bound acceptance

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

All eight match W66's report. The recipe enforces the accepted resource/host
hashes and reusable W62/W64 recipe hash before compilation. The full compilation
closure is sealed in the independent manifests below. Relative to W66's retained
input manifest, the only added path is runtime/include/d2r/excel_schema_input.h,
collected by the recipe's recursive header scan; no common input changed. This
explains the different manifest digest. No dependency semantics were replaced.

## Independent findings

1. **Allocation and move refusal retain source authority.** The bridge allocates
   zeroed stable storage before calling the real checked resource move. Allocation
   refusal touches neither source nor output. Move refusal frees only that empty
   bridge. The move checks original-owner provenance, prepared state, both handles
   and arena health before assignment, then moves both handles and zeros source
   without another fallible step. Empty/copied-source and bridge-allocation
   rejection/retry are exercised. Occupied output rejects before allocation/move;
   the original fixture exercises this with the emptied source, despite its
   comment about a new source. A second live source is not separately exercised;
   the early return establishes that branch by inspection. Documented disjointness
   of output, source and diagnostic/result storage remains a caller precondition.
2. **No authority gap between move and host acquisition.** After move, the bridge
   publishes *out before calling the host. Bad admission or host allocation
   refusal leaves host NULL and both raw slots intact. Host acquisition copies
   both handles, clears both slots and publishes its host before input/session/
   runtime setup can fail. Thus post-acquisition failures retain that host inside
   the bridge; cleanup delegates to its actual abort path. The bridge never
   reconstructs an owner from borrowed resource fields or separately destroys the
   image. Input, session and runtime refusal cases exercise acquired failure.
3. **Raw cleanup retries retain both attached handles.** Raw abort calls actual
   d2r_mem_destroy. Its arena munmap refusal returns before attached-owner release;
   the bridge retains both slots, reports -2 and leaves complete false. On success
   attached metadata is released once, both slots are cleared and complete is set.
   Raw results never invent prepared/run/stop/EAX snapshots. Repeated successful
   abort is harmless. Destroy cannot free an incomplete bridge. Two consecutive
   refusals then success are exercised, including reentry from the real attached
   marker callback. The marker and image free counters independently finish at one.
4. **Creator affinity and reentry protection compose correctly.** Controls first
   require creator pthread identity and an idle driving guard. Every delegated
   operation and raw destruction runs under that guard. During prepare the owner
   is already published and guarded before host callbacks can occur. Wrong-thread
   controls reject in all original scenarios. The added probe calls start, stop,
   poll, abort and destroy from the input-creation wrapper and real resource-release
   callback; all reject, retain the pointer and preserve sentinel result storage.
   Poll/abort diagnostics may change as specified. This is external serialization,
   not a lock or a lifetime guarantee against racing callers or stale aliases.
5. **Real joins precede snapshots and destructive cleanup.** Native session
   try_join waits for done and requires successful pthread_join before setting its
   joined flag. Apple completion then fences runtime/producers and detaches input;
   composition retires runtime before the host resource hook reads primary results
   and transfers arena authority into the primary ledger. The original bridge
   fixture counts successful real joins before marker release. The added probe
   also intercepts result reads and input destruction to require that join. One
   injected join refusal in scenario 11 returns -1 with no join, result read,
   snapshot, input destruction or image/marker release and retains the bridge.
   A later real successful join permits two arena refusals and final cleanup.
   No wrapper fabricates successful join or successful destruction.
6. **Results survive retained cleanup and final destruction.** The bridge forwards
   the same result object and return codes to the acquired host. The host snapshots
   once before releasing its primary, latches arena transfer, and retains runtime/
   composition authority on failure. A runtime-destroy retry skips completed
   resource release, avoiding stale primary/image reads and double destruction.
   The strengthened fixture compares the entire snapshot payload across retries
   and final completion, excluding only complete/cleanup_status, then compares
   complete results on repeated poll/abort and final destroy. It requires one
   primary result read per running scenario and none for unstarted scenarios.
   Natural EAX, guest stop 73 and explicit owner stop 19 remain preserved. W65's
   accepted stop-origin proof is unchanged; its gated origin race is not rerun here.

The raw pointer fields are private and expose no second destruction capability.
Caller-established quiescence before resource move, context lifetime, verified
PE/closure identity and exclusion of external legacy-global mutation remain
necessary. The bridge does not certify these properties. The host's fixed
compiled body/certificate, arguments 0–2, sole ExitProcess contract and absence
of external guest/input/registry publishers remain the admission boundary.

## Independent verification

Evidence root: `build/w68-apple-host-review/review-cplb_0bc/`.
The driver copies the full source/header closure and requested review documents
before running the **unmodified** W66 recipe from snapshot/. Its W66 output lane
is therefore nested inside this owned private directory. The second private
closure changes only the fixture; all production/dependency bytes remain exact.
Its generated PE/header are the same authored artifacts as the baseline. The
closure digest in that reused header is provenance, not arbitrary-code admission;
the production host still requires its built-in body and certificate identity.

Commands executed from repository root, each exited zero:

```sh
nice -n 10 timeout 890 python3 build/w68-apple-host-review/verify.py > build/w68-apple-host-review/verify.log 2>&1
nice -n 10 timeout 850 python3 build/w68-apple-host-review/probe.py > build/w68-apple-host-review/probe.log 2>&1
nice -n 10 timeout 30 python3 build/w68-apple-host-review/audit.py > build/w68-apple-host-review/audit.log 2>&1
nice -n 10 timeout 30 python3 tools/repo_guard.py tree > build/w68-apple-host-review/repo-guard.log 2>&1
```

Baseline output in each of GCC, GCC ASan+UBSan, Clang and Clang ASan+UBSan:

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

Additional probe driver output:

```text
PROBE_CHANGED=["tests/astra_wave66/apple_primary_host_test.c"]
gcc: PASS 14 strengthened scenarios; prepare/cleanup reentry, snapshot retry identity, actual-join refusal/retention, idempotent completion
gcc-asan-ubsan: PASS 14 strengthened scenarios; prepare/cleanup reentry, snapshot retry identity, actual-join refusal/retention, idempotent completion
clang: PASS 14 strengthened scenarios; prepare/cleanup reentry, snapshot retry identity, actual-join refusal/retention, idempotent completion
clang-asan-ubsan: PASS 14 strengthened scenarios; prepare/cleanup reentry, snapshot retry identity, actual-join refusal/retention, idempotent completion
PASS independent strengthened probe; original production/dependency bytes unchanged
```

Independent audit output excerpts:

```text
INPUTS_SHA256=0e0519b23f58ed0654410a31b54b55ad81cf202483bd723a7458388944edb833
OUTPUTS_SHA256=9fd1e46e52a5cdf6bf18c24619fc807872ac96119798aca9646a40ab1c5c1eeb
SCENARIOS={"clang": 14, "clang-asan-ubsan": 14, "gcc": 14, "gcc-asan-ubsan": 14}
FROZEN_INPUTS/GENERATED/OUTPUTS/COMMANDS=OK
INPUTS_SHA256=2f1de3fcc547a229536d985f7ec5755821c1007a039814240f11571960fcbeef
OUTPUTS_SHA256=c6803d96d773cc6357354871499f4d331a528e0dbadfe138a19e2b8f4bb623c9
SCENARIOS={"clang": 14, "clang-asan-ubsan": 14, "gcc": 14, "gcc-asan-ubsan": 14}
FROZEN_INPUTS/GENERATED/OUTPUTS/COMMANDS=OK
REVIEW_INPUTS_SHA256=415b7dd5e5f1775119ba96f6d0c0a50f45e82fcd28d53b28e22c6059524b8e27
LIVE_DRIFT=[]
PASS W68 independent evidence integrity; 14 scenarios x 4 baseline and x 4 strengthened
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

All builds/runs were serial, nice 10, C11 -Wall -Wextra -Werror, with
180-second compile and 35-second execution bounds plus alarm(25). ASan+UBSan
used leak detection and fatal UB. Every captured stderr is empty. Frozen sources,
generated asset hashes, commands, compiler versions, stdout/stderr and executable
hashes are retained. System headers/libraries/compiler binaries are not frozen.
Injected refusals exercise retention branches; these are not actual kernel
failures, TSan, exhaustive interleaving tests or Apple-platform builds. Terminal
arena behavior remains dependency acceptance. General game closure, child/media
settlement and application activation remain separate work.

FILES: this report, docs/fleet/status/w68-apple-host-review.md,
docs/fleet/outbox/w68-apple-host-review.md and private build evidence.
VERIFY: commands and actual excerpts above; audit.py can recheck retained evidence.
STATUS: done; exact W66 candidate accepted within authored-only scope.
PROPOSALS: no production change required. Optional fixture improvement: replace
its misleading occupied-output “new source” comment or supply a second live owner.
NEXT: root can accept the exact reviewed bytes after hash verification; keep
Apple app activation and any wider guest closure behind separate acceptance.
