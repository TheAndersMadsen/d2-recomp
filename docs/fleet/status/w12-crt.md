# w12-crt — wave12 terminal status (2026-10-07)

STATUS: done for bounded recovery/verification and reviewed metadata package;
partial for game integration, which remains owned by root/lifter/boot.
No jobs or child agents remain. Root alone stages/commits. No global acceptance
or canonical boot is claimed.

## Delivered and preserved history

Read FLEET, fleet README, WAVE10/11/12 and predecessor status/outbox in full;
read lifter's original proposal and wave11 response leaving it unresolved.
Predecessor files are unchanged. Inherited native implementation/header are
unchanged, preserved and included in this recovered package. No missing native
override was demonstrated, so no speculative one was added.

The predecessor message cited 78,574 comparisons; its later private report
already had 99,115 comparisons and 34 entries. A fresh baseline matched that.
Added 13 boundary cases (seven extra lifted comparisons): count-only formatted
output, zero/exact-fill counts, strncpy_s capacity/truncation, exported predicate
fallback preserving CPU/heap/stack, parser range and final mapped byte bounds.
Draft compiled and passed both compilers with strict C11/UBSan before promotion.

Added missing CRT.md with exact conditional wrapper/direct/indirect/tail/alt
entry contract and image gate. Reconciled catalogue 29 -> 34 candidate entries:
four existing secure functions and existing _atol alias. Added machine-readable
review/ABI/guard/service fields and source/header/catalogue consistency checking,
with negative regression coverage. JSON `enabled=true` remains a proposal,
not installed dispatch; bsearch remains disabled. Lifted proof runner accepts
fresh directories under ignored build/ and explicitly applies nice 10; future
runs also freeze its scripts and metadata for provenance.

## Executed verification

All commands below ran from the repository root. Compiler jobs were sequential,
nice 10, with frozen private source/header/archive/image inputs. No canonical
relift/build or actual boot. No full make gate duplicated the steward.

Baseline (before boundary additions):

```sh
nice -n 10 python3 tools/recomp/test_crt_match.py --lifted --cc gcc --out build/w12-crt/baseline-gcc
```

```text
crt_native: 377998 property/ABI cases, 99115 lifted comparisons, 34 proposed overrides PASS
CRT proof: pass; frozen inputs; live_changed=0
```

Final lifted checks:

```sh
nice -n 10 python3 tools/recomp/test_crt_match.py --lifted --cc gcc --out build/w12-crt/final-gcc
nice -n 10 python3 tools/recomp/test_crt_match.py --lifted --cc clang --out build/w12-crt/final-clang
```

Each printed:

```text
crt_native: 378011 property/ABI cases, 99122 lifted comparisons, 34 proposed overrides PASS
CRT proof: pass; frozen inputs; live_changed=0
```

Reports: `build/w12-crt/{baseline-gcc,final-gcc,final-clang}/report.json`,
with exact compiler commands, flags `-std=c11 -O2 -g -Wall -Wextra -Werror`,
input hashes, build.log and run.log. The run-time drift result above is as of
each run; see later snapshot inventory drift below.

Private draft sanitizer commands (same test bytes as published):

```sh
nice -n 10 gcc -std=c11 -O1 -Wall -Wextra -Werror -fsanitize=undefined -fno-sanitize-recover=all -Ibuild/w12-crt/baseline-gcc/snapshot/runtime/include build/w12-crt/candidate/crt_native_test.c build/w12-crt/baseline-gcc/snapshot/runtime/src/crt_native.c build/w12-crt/baseline-gcc/snapshot/runtime/src/address_space.c -o build/w12-crt/candidate/test-gcc
nice -n 10 build/w12-crt/candidate/test-gcc
nice -n 10 clang -std=c11 -O1 -Wall -Wextra -Werror -fsanitize=undefined -fno-sanitize-recover=all -Ibuild/w12-crt/baseline-gcc/snapshot/runtime/include build/w12-crt/candidate/crt_native_test.c build/w12-crt/baseline-gcc/snapshot/runtime/src/crt_native.c build/w12-crt/baseline-gcc/snapshot/runtime/src/address_space.c -o build/w12-crt/candidate/test-clang
nice -n 10 build/w12-crt/candidate/test-clang
```

Each printed:

```text
crt_native: 378011 property/ABI cases, 0 lifted comparisons, 34 proposed overrides PASS
```

Final Python/tool checks ran against `build/w12-crt/review-snapshot` through:

```sh
nice -n 10 python3 build/w12-crt/freeze_review.py
```

This freezes the package, runs the following two commands inside it, then
checks compiler dependency hashes against the live tree:

```sh
python3 tools/recomp/test_crt_match.py
python3 tools/recomp/crt_match.py --check metadata/crt/crt_functions.toml --check-overrides metadata/crt/overrides.json
```

```text
Ran 16 tests
OK
crt overrides: 34 reviewed candidates; 33 predicate selections; dispatch integration unverified
crt_match: 909 entries; 568 identified; 341 unresolved; keep-lifted=851, replace-native=34, startup-only=24
complete_identification=false (unresolved entries and inlined STL remain)
compiled dependency drift: {"baseline-gcc": ["runtime/src/crt_native_test.c"], "final-gcc": [], "final-clang": []}
review snapshot: pass; final compiled dependencies unchanged; UBSan draft equals published test
```

`python3 tools/repo_guard.py tree` printed:

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

## Hash drift and limits

The first final-review script conservatively asserted zero drift across ALL
copied headers and exited 1. Peers had changed dsound_adapters.h, fp80.h and
winshim.h after final GCC, and winshim.h after final Clang. No CRT runtime test
failed. The review script now records those actual differences and uses
`nice -n 10 gcc -MM -DD2R_CRT_LIFTED_TEST -Iruntime/include` on each frozen
source set to distinguish included dependencies. None of the three headers
is used by these tests. Final compiled dependencies, native archive and image
are unchanged. The baseline's test-source drift is the intended 13 new cases.
Full inventory and package hashes: `build/w12-crt/review-snapshot/report.json`;
preprocessor dependency output is beside it. No hash drift was concealed.

99,122 comparisons cover the current bounded synthetic inputs against a
pre-existing, overrides-disabled native lifted archive. No fresh relift or
x86-oracle execution. Comparison covers EAX, return/ESP, nonvolatile GPRs,
scratch/fake-TLS memory and comparator ordering, not every volatile flag,
production TLS setup, arbitrary memory-fault ordering or arbitrary callback
side effects. The invalid-parameter caller catalogue and historic boot diagnosis
are inherited facts, not a new boot investigation. No timing, Apple SDK/device,
network, world-gameplay or determinism claims. Global make gate and actual
hero-selection/next-milestone boot remain the respective owners' work.

## READY TO COMMIT

Exact complete package (including recovered, previously untracked files):

- tools/recomp/crt_match.py
- tools/recomp/test_crt_match.py
- metadata/crt/crt_functions.toml
- metadata/crt/invalid_parameter.toml
- metadata/crt/overrides.json
- runtime/include/d2r/crt_native.h
- runtime/src/crt_native.c
- runtime/src/crt_native_test.c
- docs/reversing/CRT.md
- docs/fleet/status/w12-crt.md
- docs/fleet/outbox/w12-crt.md

No ignored build artifacts or predecessor status/outbox files belong in staging.
Root fresh rerun commands (choose unused output names; one compiler at a time):

```sh
nice -n 10 python3 tools/recomp/test_crt_match.py
nice -n 10 python3 tools/recomp/crt_match.py --check metadata/crt/crt_functions.toml --check-overrides metadata/crt/overrides.json
nice -n 10 python3 tools/recomp/test_crt_match.py --lifted --cc gcc --out build/w12-crt/root-review-gcc
nice -n 10 python3 tools/recomp/test_crt_match.py --lifted --cc clang --out build/w12-crt/root-review-clang
python3 tools/repo_guard.py tree
```

PROPOSALS / NEXT: root/lifter implement the documented opt-in `try_symbol`
wrappers and routing with synthetic direct/indirect/tail/fallback/alt tests;
boot/build owner adds image gate/link plumbing before canonical boot. Keep
bsearch and unreviewed functions lifted. Package verification is finished;
dispatch integration remains explicitly unresolved.
