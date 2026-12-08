# w16-crt-routing — terminal bounded delivery (2026-10-07)

STATUS: done for opt-in conditional CRT routing; host/build integration remains
with w16-world/w15-build. No default enablement or actual boot.

Read FLEET, fleet README, wave16 and relevant wave10–15 roster missions;
no wave14 roster file was present. Read full w12-crt status/outbox, original
crt-native history, wave11 lifter history and terminal w13-fp80-lifter handoff.
The old unconditional void-symbol proposal is superseded by the predicate
contract in CRT.md. Preserved dirty inherited pcodelift/LIFTER changes. No
CPU, CRT runtime, build-driver, peer files, git writes, agents, installations,
schedules, watchers, external messages or canonical build were performed.
Only authored test code was added; private image and generated C stay ignored.

## READY TO COMMIT

Exact complete files, root alone reviews/stages/commits:

- tools/recomp/pcodelift.py
- tools/recomp/test_pcodelift_crt.py
- docs/reversing/LIFTER.md
- docs/fleet/status/w16-crt-routing.md
- docs/fleet/outbox/w16-crt-routing.md

The first and third include preserved predecessor dirty edits; do not discard
those when integrating this package. No other predecessor files are owned here.

## Implementation and tested interface

`Module.enable_crt_overrides(table_path, image_path, selected=None)` validates
all 34 reviewed rows with the existing CRT validator/source/header/catalogue,
checks the exact image SHA256, preferred base 0x00400000 and module architecture.
It installs only selected normal entries with nonempty original bodies.
Failures leave previous configuration unchanged. Default mapping is empty;
bsearch remains disabled. CLI `--crt-overrides JSON` requires `--image PE`.

Selected f_X wrappers conditionally invoke int try_symbol and call exported
l_X on return zero. Existing direct/native calls, tail calls and target-table
entries reach f_X; interior/alternate entries bypass the native wrapper and
enter the original shared body. No extra guest stack adjustment. All original
bodies remain present. Whole/chunked output and opt-in fp80 coexist.

World must pass the option through its build configuration, bind P-code/image
provenance, revalidate the host-loaded image/base, and link crt_native.c. This
module's input-image gate cannot validate a later host-loaded image.

## Executed verification

All outputs under ignored `build/w16-crt-routing/`; one nice10 compiler at a
time, relevant sources/headers/metadata frozen before compilation. Candidate
passed strict C11 GCC/Clang Wall/Wextra/Werror plus UBSan before promotion.
No broad live-tree sweep/full make gate duplicated peers.

Executed from worktree root:

```sh
nice -n 10 python3 build/w16-crt-routing/run_checks.py
```

This ran the candidate inside
`build/w16-crt-routing/run-1791393449554859196/snapshot`:

```sh
nice -n 10 python3 tools/recomp/test_pcodelift_crt.py
# Then serially for CC=gcc and CC=clang:
nice -n 10 env CC=gcc python3 tools/recomp/test_x87_regressions.py --x87 fp80 --ubsan on --run-label exact-gcc
nice -n 10 env CC=gcc python3 tools/recomp/test_pcodelift_fp80.py
nice -n 10 env CC=gcc python3 tools/recomp/test_x87_regressions.py --ubsan on --run-label default-gcc
```

Actual CRT output:

```text
CRT gates: PASS (identity, base, architecture, ABI, metadata, service, fallback, selection)
gcc whole CRT routing: PASS (16 authored routes; real predicates; cdecl frames; preserved GPRs)
gcc chunk CRT routing: PASS (16 authored routes; real predicates; cdecl frames; preserved GPRs)
clang whole CRT routing: PASS (16 authored routes; real predicates; cdecl frames; preserved GPRs)
clang chunk CRT routing: PASS (16 authored routes; real predicates; cdecl frames; preserved GPRs)
live_dependency_drift: []
```

Both compilers, each O0 and O1/UBSan, printed:

```text
SUMMARY supported=419 failed=0 approximation_probes=0 observed_gaps=0 unexpected_traps=0
SUMMARY supported=62 failed=0 approximation_probes=0 observed_gaps=0 unexpected_traps=0
static contracts: PASS (observable FIST temporary rejected; FSIN traps)
SUMMARY supported=411 failed=0 approximation_probes=8 observed_gaps=8 unexpected_traps=0
PASS: CRT routing and preserved fp80/default/boundary suites for GCC/Clang
```

Counts are bounded predecessor samples, not independent game instructions.
Sixteen CRT routes execute per compiler/output mode, not 64 distinct routes.
Real predicates, authored fallback bodies: unsupported %f returns to the
original fixture; normal %d is native. Direct/indirect call, direct/indirect
tail, dispatch, alternate entries, exported l_X, memset and disabled bsearch
all check return frames; formatting cases check nonvolatile GPRs/arguments.
Positive unit image gates mock identity/parser explicitly; real wrong-image
rejection and CLI missing-image rejection run without those mocks.

Also executed a private frozen exact-image gate with authored module functions:

```text
actual private image gate: {'input_sha256': '0680e266b1fbbc8e7815b0a7c4f67267de38fd9063fceeae2da0306389a52178', 'installed': 33, 'live_image_drift': False}
pre-promotion live drift: []
promoted files equal frozen tested candidate; live_dependency_drift: []
```

Evidence: run directory `checks.json`, `check-0.log` through `check-6.log`,
`input-hashes.json`, `pre-promotion-drift.json`, `private-image-gate.json`,
`final-hashes.json`; CRT nested proof `snapshot/build/w16-crt-routing/proof-gkapulhs/`
contains exact compile commands, build/run logs and self-freezing manifest.
Earlier draft proof `proof-sv0lya98` also passed before CLI coverage was added.
Final LIFTER-only note about the inherited harness error was appended after
candidate comparison; no executable change followed tests.

Scoped `git diff --check -- tools/recomp/pcodelift.py tools/recomp/test_pcodelift_crt.py docs/reversing/LIFTER.md`
ran successfully (exit 0, no output).

Root fresh rerun command (automatically freezes a new unique directory):

```sh
nice -n 10 python3 tools/recomp/test_pcodelift_crt.py
```

## Limits / retained objections

No actual game CRT routing, canonical relift/boot, performance, Apple/device,
gameplay, remote network, x86 hardware or determinism claim. Original CRT ABI,
locale/TLS/fault-order limitations remain. No new equivalence oracle; l_X's
nested calls still route normally, so keep an overrides-disabled archive for
whole-call-tree differential work. SEH and other inherited proposals remain open.

Reproduced inherited independent standalone `--entry` harness bug:
`emit_main_tu(0x1000, None, None, 0x8000, 0x10000)` raises
`NameError: name 'liftd' is not defined`. Retained predecessor code, documented
in LIFTER.md and outbox; tested .c/chunk/build-driver interfaces avoid this path.
No broad gate, all-opcode suite, or original binary equivalence was rerun.

NEXT: world/build owners integrate the tested opt-in API and runtime link,
verify loaded image/base and provenance, then world alone runs a canonical
milestone. Default remains off pending that evidence.

Final reproducible delivery audit, run from worktree root:

```sh
nice -n 10 python3 build/w16-crt-routing/verify_delivery.py
```

```text
delivery: tested source/dependency hashes match; live_dependency_drift=[]
private exact-image gate: 33 predicates; bsearch disabled
inherited --entry harness limitation: name 'liftd' is not defined
```

`delivery-hashes.json` separates the final documentation hash from its tested
draft hash; all executable dependency hashes still match the tested snapshot.
