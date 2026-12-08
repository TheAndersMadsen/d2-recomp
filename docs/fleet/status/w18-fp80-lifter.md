# w18-fp80-lifter — bounded delivery (2026-10-07)

STATUS: done for image-backed direct-ST0 FISTTP lowering; partial for complete
x87/native integration. Read full w13-fp80-lifter and w16-crt-routing status
and outbox, FLEET, fleet README and WAVE18. Preserved inherited dirt, opt-in
CRT/fp80 defaults and root's emit_main_tu fix. No runtime/CRT-route-test edits,
git writes, delegation, installs, canonical build, boot or aggregate gates.

## FILES / READY TO COMMIT

Exact READY list (root reviews and commits; includes inherited edits):

- tools/recomp/pcodelift.py
- tools/recomp/test_pcodelift_fp80.py
- docs/reversing/LIFTER.md
- docs/fleet/status/w18-fp80-lifter.md
- docs/fleet/outbox/w18-fp80-lifter.md

Ignored evidence: build/w18-fp80-lifter/. No other files edited.

## Implementation

Image-backed DF /1, DB /1, DD /1 memory encodings plus direct ST0 TRUNC with
matching output width use existing d2r_x87_trunc_x and explicitly clear C1.
No guest CW mutation. Destination store and pop/TOP tracking stay in supplied
P-code. Width/source mismatch or ROUND on a recognized FISTTP traps. Missing
or short byte evidence and unrelated opcodes retain raw P-code semantics.
Intel's instruction reference is linked in LIFTER.md. No new runtime symbols.

Authored tests add 160 FISTTP samples: three widths plus 66 prefix, all RC
values and PC24/53/64 settings, signed fractions/zero, range endpoints,
overflow, QNaN/SNaN/infinity/unnormal, guarded memory store, ST rotation/TOP
wrap, C1 clearing, sticky EXC and unchanged CW. One bare TRUNC sample checks
C1 preservation. Previous 62 boundary samples remain. Static rejection tests
also preserve default opt-ins and smoke-test root's standalone main generator.
Runner now allocates a unique output directory for each invocation.

## VERIFY (real outputs)

All C compiled serially at nice10, with frozen dependencies and unique private
outputs. Both O0 and O1/UBSan use C11 -Wall -Wextra -Werror. No C tests added
in shared runtime. No broad duplicated make gates; w18-build owns aggregates.

Pre-fix emitter with new semantic tests (before static rejection additions):

```sh
BASELINE=1 PYTHONDONTWRITEBYTECODE=1 python3 build/w18-fp80-lifter/verify.py
```

Retained proof-ih_uqadp/gcc.log, inputs.json, result.json:

```text
gcc exit 1
SUMMARY supported=223 failed=160 approximation_probes=0 observed_gaps=0 unexpected_traps=0
SUMMARY supported=223 failed=160 approximation_probes=0 observed_gaps=0 unexpected_traps=0
source snapshot: stable (9 SHA-256 hashes)
live_dependency_drift: []
MISMATCH fp80_boundaries/fisttp2_0_positive_fraction_RC0 result expected_le=00 actual_le=01
```

The 160 new cases fail C1 at both modes; 320 mismatch lines total. This is
actual pre-fix dynamic evidence, not just a post-fix mutant. The command now
uses current sources; reproduce pre-fix from its retained frozen snapshot.

Post-fix focused suite:

```sh
PYTHONDONTWRITEBYTECODE=1 python3 build/w18-fp80-lifter/verify.py
```

Retained proof-sg8lgk_1/{gcc,clang}.log, inputs.json, result.json. Each compiler:

```text
static contracts: PASS (FIST/FISTTP rejection; evidence gates; FSIN traps; defaults; main harness)
SUMMARY supported=223 failed=0 approximation_probes=0 observed_gaps=0 unexpected_traps=0
SUMMARY supported=223 failed=0 approximation_probes=0 observed_gaps=0 unexpected_traps=0
source snapshot: stable (9 SHA-256 hashes)
```

Both gcc and clang exit 0; initial live_dependency_drift: []. Full compiler
argv, stdout/stderr and reports are retained beneath snapshot/build/. Static
FSIN rejection remains. Authored cases do not establish real decoder layouts.

Inherited numerical regression suites against that same frozen snapshot:

```sh
PYTHONDONTWRITEBYTECODE=1 python3 build/w18-fp80-lifter/regressions.py
```

For both CC=gcc and CC=clang, at O0 and O1/UBSan:

```text
SUMMARY supported=419 failed=0 approximation_probes=0 observed_gaps=0 unexpected_traps=0
SUMMARY supported=411 failed=0 approximation_probes=8 observed_gaps=8 unexpected_traps=0
source snapshot: stable (8 SHA-256 hashes)
```

All four driver exits 0. Exact has 419 samples; default retains eight known
approximation gaps. These counts include inherited direct helper samples,
not that many distinct decoded instructions. No CRT route suite rerun claimed;
only the new fp80 branches changed from the inherited emitter.

```sh
python3 tools/repo_guard.py tree
git diff --check -- tools/recomp/pcodelift.py tools/recomp/test_pcodelift_fp80.py docs/reversing/LIFTER.md docs/fleet/status/w18-fp80-lifter.md docs/fleet/outbox/w18-fp80-lifter.md
```

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Diff check exit 0, no output.

## Source drift / limits

Final audit in proof-sg8lgk_1/final-audit.json detects peer edits to three
headers copied conservatively with the whole include directory:
runtime/include/d2r/pe_image.h, misc_adapters.h and seh.h. These are not in
this suite's include graph: CPU includes address_space.h, fp80 includes cpu.h;
three compiled runtime sources include only these headers and system headers.
All tested executable inputs and actual included repo headers still match the
frozen snapshot. Do not represent the whole live tree as frozen or drift-free.
Documentation's final hash is recorded separately after testing.

Unsupported: stack/tag faults, pending/unmasked exception delivery, SSE3
feature gating, full state save/restore and memory-fault instruction ordering.
Only direct-ST0 templates are covered; no decoded game FISTTP evidence.
Constants/remainders/transcendentals remain open: fp80.h declarations are not
implemented bridge support in fp80.c. No default enablement, full determinism,
Apple SDK/device, actual boot/world, or current D2.LNG blocker resolution.

PROPOSALS: root/build may include this five-file package. No unowned change
required for the bounded fix. w17-world retains all boot/canonical ownership.

NEXT: obtain a bounded real decoded FISTTP template with original-byte
provenance before expanding instruction acceptance; only world may perform
canonical integration. New source cannot be claimed to advance the current
resource-loading boot blocker from these authored tests.

Root fresh focused replay: run verify.py above (freezes a new unique snapshot),
or serially CC=gcc and CC=clang with nice -n 10 python3
 tools/recomp/test_pcodelift_fp80.py. The latter checks source stability but
uses live inputs; prefer the frozen wrapper when peers are active.
