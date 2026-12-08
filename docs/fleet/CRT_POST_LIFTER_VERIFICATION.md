# CRT routing after the w18 FISTTP lifter additions — w19-crt-regression

Question: does the w16 opt-in conditional CRT route regression (direct call,
indirect call, tail calls, service dispatch, fallback and gate contracts)
remain intact on top of the emitter that now also contains the w18-fp80-lifter
FISTTP lowering?

Answer: **yes, on frozen bounded evidence.** The focused authored-fixture suite
`tools/recomp/test_pcodelift_crt.py` passes for both GCC and Clang, in both
whole and chunked emission, with zero live dependency drift. No lifter or
runtime source was changed by this verification, no broad suite was run, and
no default-enablement, canonical-build, boot or game-execution claim is made.

- Date: 2026-10-07
- Runner (owned): `tests/astra_wave19/crt_verify.py`
- Evidence run: `build/w19-crt-regression/run-20261007T175205Z-332613/`
  (gitignored; `manifest.json` holds the full evidence sha256 map, 80 files)
- Verdict: PASS — `checks` all true, `live_dependency_drift: []`

## Frozen dependencies (verified before and after the run)

The runner copies the suite's complete 13-file INPUTS closure into the run's
`snapshot/` and executes only those copies (the frozen child resolves every
repo path against the snapshot root). SHA-256 at freeze time, re-checked after
the run:

| input | sha256 |
|---|---|
| tools/recomp/pcodelift.py | `eea5e06e366608facfaefdfb8bb1030ad7022bb206d02c879411a68ee06ad629` |
| tools/recomp/crt_match.py | `ff0092a7be7dd611ffcadfbb63465179f898ddcfa382bba857c77dc6c89ba85e` |
| tools/recomp/pe.py | `de49c7d801172149c7de6c55b92624ef59cf9982dbdf458ebb6ee1ec9d4809b1` |
| tools/recomp/test_pcodelift_crt.py | `dda5b9fa915b5b1ee429c4290ff76d951d94bb391a75cc1ace6305908d417475` |
| runtime/src/cpu.c | `8aa09967358bbd92bc8d55dcc82edfb0645bd7ce9f81287db729d89cd6cde13c` |
| runtime/src/address_space.c | `dd64685959b4d1781be34631ec596908498c003fc5a1bebd51966a6503e3656d` |
| runtime/src/crt_native.c | `c86d89edeabd28293bbc0b8995bd1f7cfd4f580c075446e00288696cc0834085` |
| runtime/include/d2r/cpu.h | `87f24396beaf40462facd2fbacf6bf39477725228a2e8ba8050b5350c952478c` |
| runtime/include/d2r/address_space.h | `48aebf399bb462e5fe060a06cea9d3d7c7e18e7f4769a81a88c9268b256b5e1c` |
| runtime/include/d2r/crt_native.h | `471a4eb25b883cf8db8d47911a3b211615366b2a93c01ccba03e86ecbd9cbe25` |
| runtime/include/d2r/fp80.h | `3a400dcd57acaed4bec0c59e731df1838e3727d89f421cac3b5b3b5d64898b60` |
| metadata/crt/overrides.json | `54357d5412b4af93c8736bee122424e2e0902fb6c827179e81ba7bf45b48a19d` |
| metadata/crt/crt_functions.toml | `18ebc62bba5e6dd0c8dbf7f77ab46d689b49e2321f47a9192912b276ba4393b5` |

The frozen `pcodelift.py` was confirmed to already contain the w18 FISTTP
additions (`x87_fisttp_width`, image-backed direct-ST0 lowering and the
`fp80-unrecognized-FISTTP-dataflow` traps), so this verification exercised the
post-lifter emitter, not a stale tree. The live `pcodelift.py` still matched
the frozen hash after the run; if w19-fisttp-decoded rewrites the emitter,
the runner reports `live_dependency_drift` and must be re-run for fresh
evidence. The runner also refuses (exit 2) if the suite's INPUTS closure list
itself changes, so the freeze contract cannot silently rot.

## Method

```sh
nice -n 10 python3 tests/astra_wave19/crt_verify.py
```

- Unique per-run directory `build/w19-crt-regression/run-<UTC>-<pid>/`; the
  default `build/w16-crt-routing/` evidence parent is never touched.
- Serial compilation — one compiler at a time — `nice -n 10`, strict
  `-std=c11 -O1 -Wall -Wextra -Werror -fsanitize=undefined
  -fno-sanitize-recover=all`.
- Separate GCC and Clang outputs: `whole-gcc`, `whole-clang`, `chunk-gcc`,
  `chunk-clang` executables plus `{mode}-{cc}-{build,run}.log`; the runner
  hard-fails unless the gcc-built and clang-built binaries have different
  sha256 (two identical binaries would mean the second toolchain was never
  actually exercised).
- Pinned published PASS lines: the run only passes when the exact gate line
  and all four routing lines below appear verbatim; an upstream suite change
  cannot silently pass against stale documentation.
- Python 3.14.7, gcc 16.1.1, clang 22.1.8 (aarch64 Linux).

## Routing contracts verified (16 authored route executions per compiler/mode)

The authored fixture routes calls to the `sprintf` service row (`0x684f6a`,
predicate `d2r_crtn_sprintf`) and `memset` (`0x684ef0`):

- Direct call — `f_00001000` CALLs the entry; the installed `f_00684f6a`
  wrapper runs `if (!d2r_crtn_sprintf(c)) l_00684f6a(c);` (confirmed verbatim
  in the emitted `whole-0.c`), no extra stack adjustment, cdecl frame
  preserved (`0x8000` return address, callee-saved GPRs intact).
- Indirect call — `f_00001100` CALLs through a register (`CALLIND`); same
  predicate, same fallback.
- Tail calls — `f_00001200` (BRANCH) and `f_00001400` (BRANCHIND) reach the
  entry; control transfers and returns to the harness caller (`0xabcdef`).
- Service dispatch — `d2r_dispatch` on `0x684f6a`, on `0x684f72`, and on the
  disabled `0x68a788` (bsearch stays disabled by contract: no routing, caller
  byte unchanged).
- Fallback — with an unsupported `%f` format the predicate returns zero and
  the original `l_00684f6a` body runs (`0xdead` result); with supported `%d`
  the native path returns 1 and formats (`0x55550037`); the memset row's
  unsupported-format case still falls back while `%A`-fill stays native
  (`0x55414141`).
- Alternate entry bypass — `f_00001300` branches to interior entry
  `sprintf+8`; the wrapper is bypassed and the original shared body runs.
- Exported originals — `l_00684f6a` and `l_00684ef0` remain directly callable.
- Gate suite — identity/base/architecture/ABI/metadata/service/fallback/
  selection rejections (wrong image sha256, wrong base, wrong architecture,
  bad ABI/`try_symbol`/`services`/`enabled`/`review_status`, incomplete and
  duplicated rows, bsearch enabled, empty original body), memset-only subset
  selection, all-disabled load, and the CLI paths (`--crt-overrides` with and
  without `--image`, whole and `--chunk 8` output).

## Executed output (verbatim)

```text
CRT gates: PASS (identity, base, architecture, ABI, metadata, service, fallback, selection)
gcc whole CRT routing: PASS (16 authored routes; real predicates; cdecl frames; preserved GPRs)
gcc chunk CRT routing: PASS (16 authored routes; real predicates; cdecl frames; preserved GPRs)
clang whole CRT routing: PASS (16 authored routes; real predicates; cdecl frames; preserved GPRs)
clang chunk CRT routing: PASS (16 authored routes; real predicates; cdecl frames; preserved GPRs)
checks: {"child_exit_zero": true, "live_dependency_drift_empty": true, "pinned_pass_lines": true, "four_executables_built": true, "gcc_clang_binaries_differ": true}
live_dependency_drift: []
verdict: PASS
```

Executable evidence hashes (from `manifest.json`):

```text
whole-gcc  ebd16031bbf12e49190fad4eb4bc391c32a34c019fb3a82d1e6a7ced1a026404
whole-clang a0b8e92e93ce54277a79fa97ed5c0a7a654505f064d617bf83b3d26b8aea1204
chunk-gcc  b06bd6de888ef84a8646d85f3100517cbf980730fbaf733baedec3b3e759a157
chunk-clang a53a99abcba0861f0b5d219a5c5ff05b36adf387c54b7ec9b572c05532443f24
```

`python3 tools/repo_guard.py tree` → `repo_guard: clean — no Blizzard
binaries/assets tracked (0 violations)`. The evidence run retains
`verify.log`, `commands.json` (exact argv), per-compiler build/run logs,
`input-hashes.json`, `manifest.json` and the frozen snapshot.

## Limits

- Bounded authored fixtures: 16 route executions per compiler/mode (48
  compilable configurations stem from the same 16 routes; they are not 48
  distinct behaviours). No real game CRT site, canonical relift, or original
  binary equivalence is exercised.
- The FP80/x87 numeric suites (419/223/411 samples) are w18-fp80-lifter's
  evidence; they were not re-run here. This document covers CRT routing only.
- The inherited standalone `--entry` `emit_main_tu` harness limitation is
  irrelevant to this suite (its tested paths do not invoke it); the w16 status
  remains the reference.
- If the emitter, CRT runtime sources/headers, or the metadata tables change
  after 2026-10-07 (in particular by w19-fisttp-decoded), this evidence no
  longer applies; re-run the runner for fresh frozen proof.
- No runtime edits, no default enablement, no aggregate `make` gate, no boot,
  Apple/device, gameplay, multiplayer or D2.LNG blocker claims.
