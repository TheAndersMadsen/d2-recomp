# Isolated d2s save test verification (w16-save-test-isolation)

Reproducible, isolated GCC/Clang normal/sanitized verification of the d2s
save test suite, replacing the wave12 practice of reusing the shared
`build/d2s_test` path. Runner:
`tests/astra_wave16/save_test_verify.py` (Python stdlib only).

## What was wrong with the prior runner

The wave12 verification (`docs/fleet/status/w12-saves.md`) built into the
common `build/d2s_test` path:

- concurrent fleet agents could clobber each other's binaries (FLEET.md
  rule 6 requires unique per-run output dirs);
- nothing recorded *which* sources produced a passing result;
- nothing proved the two compilers actually produced two different
  binaries — a broken toolchain setup that silently built gcc twice would
  still have printed two green "113 checks" lines.

## What the runner does

One command runs four configs, built **serially** (one compiler at a time,
everything under `nice -n 10`, per fleet rules), each in its own fresh
directory:

| config          | compiler | flags                                                                 |
|-----------------|----------|-----------------------------------------------------------------------|
| `gcc-normal`    | gcc      | `-std=c11 -O2 -g -Wall -Wextra -Werror`                                |
| `gcc-sanitize`  | gcc      | `-std=c11 -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -Wall -Wextra -Werror` |
| `clang-normal`  | clang    | same as `gcc-normal`                                                   |
| `clang-sanitize`| clang    | same as `gcc-sanitize`                                                 |

Builds go through the Makefile's generic `$(BUILD_DIR)/%_test` rule
(`runtime/src/d2s_test.c` + `runtime/src/d2s.c` +
`runtime/src/address_space.c` + `runtime/include/d2r/*.h`), so what the
runner verifies is byte-for-byte what `make` builds. Sanitized runs use
`ASAN_OPTIONS=detect_leaks=1:halt_on_error=1` and
`UBSAN_OPTIONS=halt_on_error=1`, matching `make runtime-sanitize`.

Per config:

1. **Build** — full compiler output captured to `<config>/build.log`.
2. **Suite run** — the bounded 113-check suite. The runner pins
   `d2s_test: 113 checks, 0 failures` (exit 0). 113 is the wave12
   boundary-package count; the pin is deliberate, so a silent check-count
   drift fails the run instead of being waved through.
3. **Real-schema smoke** (when the extracted `ItemStatCost.txt` is
   available, e.g. `build/asset-finisher/data/ItemStatCost.txt`; read-only
   input, hashed into the manifest) — writes a synthetic save into a
   unique per-run output dir and pins `d2s smoke: ... 0 failures`.

Then across configs:

- **Distinct binaries (hard requirement)** — the runner requires
  `gcc-normal != clang-normal` and `gcc-sanitize != clang-sanitize` by
  sha256 (and normal `!=` sanitize per compiler). Identical binaries FAIL
  the run: two toolchains passing "identically" means the second toolchain
  was never actually exercised.
- **Frozen inputs** — every file the generic rule consumes (3 sources +
  every `runtime/include/d2r/*.h`, 44 files) is sha256-hashed before the
  build and re-hashed after; any change underneath the run fails it.
- **Drift manifest** — `<run-dir>/manifest.json` (schema
  `w16-save-test-isolation/manifest-v1`) records run id, UTC times, git
  HEAD, compiler paths/versions, exact command lines, per-config results,
  all binary/input hashes, and a drift report vs the previous run's
  manifest. `latest.json` in the parent dir points at the newest run.

Run dirs are `build/w16-save-test-isolation/<UTC stamp>-<pid>-<token>/` —
unique per run, never reused, gitignored.

## Usage

    python3 tests/astra_wave16/save_test_verify.py
    # -> ... verdict : PASS (exit 0), manifest under
    #    build/w16-save-test-isolation/<run-id>/manifest.json

Options: `--out DIR` (parent dir), `--run-id ID`, `--cc EXE`, `--clang EXE`,
`--smoke-isc PATH`, `--no-smoke`, `--timeout SECS` (default 900 per
command). Exit codes: 0 PASS, 1 FAIL, 2 environment error.

## Verified (2026-10-07, git 80c922e556af, gcc 16.1.1, clang 22.1.8, aarch64)

`python3 tests/astra_wave16/save_test_verify.py` →

    [gcc-normal]   suite OK: 113 checks, 0 failures   smoke OK: 7 checks, 0 failures
    [gcc-sanitize] suite OK: 113 checks, 0 failures   smoke OK: 7 checks, 0 failures
    [clang-normal] suite OK: 113 checks, 0 failures   smoke OK: 7 checks, 0 failures
    [clang-sanitize] suite OK: 113 checks, 0 failures smoke OK: 7 checks, 0 failures
    distinct gcc-normal != clang-normal: ok
    distinct gcc-sanitize != clang-sanitize: ok
    distinct gcc-normal != gcc-sanitize: ok
    distinct clang-normal != clang-sanitize: ok
    inputs frozen through run: True
    verdict : PASS

Run dir with full logs + manifest:
`build/w16-save-test-isolation/20261007T172847Z-313993-74f5e9/`.

The checks are load-bearing, demonstrated two ways:

- **Concurrency** — two simultaneous full runs both finished PASS in
  separate unique dirs (`20261007T172934Z-314571-45301a`,
  `20261007T172934Z-314572-ad14b6`), no shared-path races.
- **Negative control** — `--cc gcc --clang gcc` (same toolchain twice)
  correctly FAILs, exit 1:
  `distinctness: gcc-normal and clang-normal produced IDENTICAL binaries
  (sha256 05e7b885...) — the two-toolchain claim would be false`.
  Manifest kept under `build/w16-save-verify-negative/`.

## Known smoke-path defect found by this runner (not fixed here)

`run_smoke` in `runtime/src/d2s_test.c` (not owned by this task; no save
runtime source was edited):

- `d2r_d2s_doc doc, back;` — `back` is **uninitialized**.
- If the smoke output dir does not exist (or is unwritable), `fopen` fails,
  `read_file` returns NULL, parse is skipped — and `d2r_d2s_free(&back)`
  then frees indeterminate pointers:
  - gcc normal build: `free(): invalid pointer` → SIGABRT;
  - clang normal build: SIGSEGV;
  - sanitized builds: stack garbage happened to be NULL-ish, so no
    sanitizer hit — just 3 app-level check failures, exit 1
    (evidence: `build/w16-save-test-isolation/20261007T172241Z-309574-3e2907/*/smoke.log`).
- That is undefined behaviour regardless of how the stack happens to be
  laid out; it only surfaced because this runner gives every run a fresh,
  initially-absent output dir while the wave12 invocations reused
  pre-existing dirs.
- The runner pre-creates its unique smoke output dir (mirroring the
  verified wave12 usage), so verification is green; the one-line fix
  (`d2r_d2s_doc back = {0};`, or free only after a successful parse) is
  proposed in `docs/fleet/outbox/w16-save-test-isolation.md`.

## Limitations (no overclaiming)

- No save runtime source was modified; the runner verifies inherited code
  as-is (d2s.h/d2s.c/d2s_test.c are untracked inherited files — stage them
  with any commit that depends on this verification).
- Binary sha256 values are recorded but **cross-run binary reproducibility
  is not claimed** (debug info embeds build paths). Cross-compiler
  *distinctness* within a run is the enforced property.
- No boot, canonical-build, gameplay, Apple or real-user-save claims —
  none exercised. The smoke input is synthetic save data against
  read-only extracted text under gitignored `build/`.
- If the save owners legitimately change the check count (e.g. a future
  save-db module), the pinned 113 will fail by design; update
  `EXPECTED_CHECKS` in the runner plus this doc together.
