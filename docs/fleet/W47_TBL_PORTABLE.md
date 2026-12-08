# W47 TBL portable — asset-free focused invocation of the wave-45
# authored TBL suite

Lane: wave 47 `w47-tbl-portable` (flash, implementation). Deliverable:
`tests/glm_wave47/tbl_portable_test.py` — a portable, asset-free,
focused invocation of the AUTHORED portions of
`tests/glm_wave45/tbl_real_test.py` (the accepted `runtime/src/tbl.c`
oracle, `docs/fleet/W45_TBL_VERIFY.md`), using existing suite
interfaces only.

## Design

- `tests/glm_wave45/tbl_real_test.py` is imported READ-ONLY through
  `importlib` (bytecode writing disabled). No line of that file,
  `runtime/src/tbl.c`, `runtime/include/d2r/tbl.h` or the Makefile is
  edited by this lane.
- The single redirection: the wave-45 module-global `RUN` attribute is
  re-pointed in-process to `build/w47-tbl-portable/run-<utc>-<pid>/`
  so every artifact of a portable run lands in THIS lane's private
  build dir and nothing is ever written to `build/w45-tbl_verify/`.
- Default (portable) suite, one `unittest` run:
  - `AuthoredCompilerProofTest` (this lane): focused proof that the
    authored collision / probe-budget / index corpora EXECUTE through
    gcc AND clang builds of `runtime/src/tbl.c` + the wave-45 authored
    harness, every lookup byte-checked against the independent Python
    reference (`w45.ref_lookup`). 9 focused corpora, 153 harness
    commands per compiler: `collision` (true hash-collision pair),
    `chain0..chain4`, `chain16` (probe budgets 0,1,2,3,4,full with
    wrap-around), `index_mismatch` (at()/#N report n vs named lookup
    reports node.Index), `broken_indices` (inactive/0xFFFF Indices[]).
  - `w45.AuthoredSemanticsTest` + `w45.CHarnessCorpusTest` verbatim —
    the full authored half of the wave-45 suite, unmodified.
  - `PortableContractTest` (this lane): outputs confined to the private
    lane, no extraction in portable mode, explicit corpus status, and
    the compiled `harness.c` is byte-identical to the wave-45 authored
    `HARNESS_C` (no forked C source).
- Compilation reuses `w45.compile_harness()`: gcc AND clang, serial,
  `nice -n 10`, `-std=c11 -Wall -Wextra -Werror -pedantic`. A missing
  compiler is a loud `DEPENDENCY_MISSING` failure — never a skip.

## Honesty contract (the point of the lane)

- Portable mode never touches the private corpus: no `tools/mpq.py`
  call, no frozen-table read, no extraction. Its verdict is
  authored-only and says so: `REAL COVERAGE: NONE`.
- Real coverage exists ONLY when `--real` is passed AND the wave-45
  suite's frozen six-table sample exists AND `w45.RealLanguageTablesTest`
  actually ran green. `--real` without the corpus exits 3 with
  `REAL COVERAGE: UNAVAILABLE` — never green.
- This lane never extracts anything in any mode (the wave-45 suite
  itself now reuses its frozen sha256-pinned sample; the 6-file
  extract is never repeated).
- `D2R_TBL_PORTABLE_FORCE_CORPUS_ABSENT=1` exercises the explicit-
  absent verdict path without touching any MPQ; it can only make a run
  LESS green, never fake one.
- Exit codes: 0 green (authored; plus real iff requested and green),
  1 failures/errors/incomplete, 3 real requested but corpus absent.
- Drift discipline: `portable-manifest.json` pins sha256 of
  `runtime/src/tbl.c`, `runtime/include/d2r/tbl.h`,
  `tests/glm_wave45/tbl_real_test.py` and this file per run; the
  wave-45 `tearDownModule` additionally asserts no input drift during
  a run.

## Results (2026-10-08, gcc 16.1.1 / clang 22.1.8, aarch64)

Portable default, two consecutive green runs (run-20261008-094330-404153
and run-20261008-094334-404264 in `build/w47-tbl-portable/`):

    nice -n 10 python3 tests/glm_wave47/tbl_portable_test.py
      -> Ran 26 tests ... OK
      authored suite : PASS — ran 26, failures 0, errors 0, skipped 0
        gcc:   9/9 focused corpora, 153 harness commands
        clang: 9/9 focused corpora, 153 harness commands
      real corpus    : PRESENT (6/6 frozen wave-45 tables)
      REAL COVERAGE  : NONE (portable mode: real suite not loaded)
      EXIT 0 (green: authored-only)

Opt-in real mode (frozen sample present, read in place):

    nice -n 10 python3 tests/glm_wave47/tbl_portable_test.py --real
      -> authored 26/26 OK; real suite 7/7 OK
      6 files, 25,491 records, sha256 identity vs run-001: 6/6
      REAL COVERAGE  : PASS   EXIT 0 (green: authored + real)

Real requested but corpus absent (forced, for the verdict-path proof):

    D2R_TBL_PORTABLE_FORCE_CORPUS_ABSENT=1 \
      nice -n 10 python3 tests/glm_wave47/tbl_portable_test.py --real
      -> authored 26/26 OK; real suite NOT loaded
      REAL COVERAGE  : UNAVAILABLE (private corpus missing: <6 paths>)
      EXIT 3 (real coverage requested but unavailable — never green)

Tree hygiene:

    python3 tools/repo_guard.py tree
      -> repo_guard: clean — no Blizzard binaries/assets tracked
         (0 violations)

## Wave-47 context note (drift observed, handled)

While this lane was being authored, `tests/glm_wave45/tbl_real_test.py`
was updated in place by the concurrent TBL-hash recovery work
(`docs/fleet/W47_TBL_HASH.md`, file mtime 09:37): `sdbm` was refuted
long ago and the suite now uses the recovered signed-byte ELF
`tbl_hash`, a pinned aq/ba collision pair, expanded malformed-input
cases and frozen-file reuse on the real side. This lane's first run
failed against the mid-edit file (`keys_in_home_bucket` referenced
`tbl_hash` before it existed); every result reported above is against
the stable post-edit file (sha256 fc8ab4ed…). The per-run hash pins in
`portable-manifest.json` exist exactly so evidence stays attributable
under this kind of drift.

## Files

- `tests/glm_wave47/tbl_portable_test.py` (new, owned)
- `docs/fleet/W47_TBL_PORTABLE.md` (this file, owned)
- `docs/fleet/status/w47-tbl-portable.md`, `docs/fleet/outbox/w47-tbl-portable.md` (owned)
- `build/w47-tbl-portable/run-*/` (gitignored evidence: harness.c,
  gcc/clang binaries, authored .tbl fixtures, `manifest.json`,
  `portable-manifest.json`)
