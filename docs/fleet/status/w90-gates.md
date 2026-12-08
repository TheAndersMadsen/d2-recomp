# w90-gates — what is green on the re-created worktree with today's toolchain

Status: DONE (2026-10-28). HEAD f47d5be7 (branch t3/configure-recurring-scheduler-tick).

## Method
- Every gate ran against a pinned `git archive f47d5be7` snapshot at
  `build/w90-gates/src-f47d5be7/`, not against the live worktree. This keeps
  three things out of the measurement:
  - other lanes' in-flight edits (w90-kit's `tools/first_run/restore_game_data*.py`);
  - any `priv/` that w90-pe restores mid-run, so the snapshot is a consistent "no game bytes" baseline;
  - the Python helpers that hard-code `<repo>/build/...`. Those now resolve inside my round dir.
- `repo_guard` is the exception. It needs git's index, so it ran in the real worktree.
- I tested proposed fixes in separate scratch copies:
  - `src-probe-lng/`: the D2.LNG fixture fix;
  - `src-probe-fixes/`: everything else;
  - `src-with-fib/`: the snapshot plus regenerated fib fixtures.
- Logs are in `build/w90-gates/logs/`. Wall times are in `build/w90-gates/results.tsv`.
- The aggregate run is in `build/w90-gates/check_all/20261028T100726Z-r3h0pnmq/`
  (`summary.tsv`, `results.json`, and per-target logs).
- Toolchain: gcc 16.1.1 20260430, clang 22.1.8, cmake/ctest 4.4.4 (`~/.local/bin/cmake`,
  the uv-tool build), GNU Make 4.4.1, Python 3.14.7, SDL3 3.4.16, SDL2 2.32.72,
  zlib 1.3.2, bzip2 1.0.8, FFmpeg libavcodec 63.1.102. Host is aarch64 with 10 cores.
- No `ninja` and no Unicorn are installed. `build/venv` is lost.

## Headline
1. The canonical gates are GREEN on gcc 16 / clang 22 / Python 3.14 / cmake 4.4:
   - `make poc test runtime`;
   - 36 PASS runtime/, exit 0, under both gcc and clang (the RECOMP_STATE.md "aggregate gate");
   - `runtime-sanitize`: 36/36 on both compilers;
   - `repo_guard.py tree`, `repo_guard_test.py`;
   - every Linux-side Apple ctest graph that needs no game bytes.
2. **TOOLCHAIN-DRIFT: none found.** I grepped every log, including nested recipe logs, for
   `warning:`, Python Deprecation/Syntax/FutureWarning and CMake Warning/Deprecation.
   - Every scan returned zero matches.
   - The lifter's "no compiler warnings" checks pass under gcc 16.
   - C++17 header probes pass under g++ 16 and clang++ 22.
   - I made no edits to `runtime/**` or `tests/**`; none were needed.
3. Full `tools/check_all.sh` sweep: **140 PASS / 47 non-PASS of 187 rows** in 1498.5 s.
   - gcc: 70/95. clang: 69/91 (single-pass targets run only on the gcc pass).
   - Every red row is either a lost artifact (NEEDS-BUILD / NEEDS-PRIV) or a
     REAL-REGRESSION that was already red at f47d5be7.
   - The regressions are source-level drift from Oct 7-15 commits: API renames,
     new link dependencies, and stale fault-injection wraps and pins.
   - gcc and clang fail with identical signatures on every shared target (checked
     per target), which also excludes compiler drift.
4. For 15 of the regression rows I wrote minimal patches and verified them in scratch copies.
   They are in PROPOSALS below, and the combined diff is `build/w90-gates/debug/probe-fixes.diff`.

## Gate table
| gate | command (cwd = snapshot unless noted) | result | class | wall | evidence |
|---|---|---|---|---|---|
| make poc | `make BUILD_DIR=build poc` | PASS | - | 0.1 s | logs/make_poc.log |
| make test | `make BUILD_DIR=build test` | PASS (3 skips) | skips = NEEDS-BUILD (`build/glm-wave1/abi_contracts/verified_contracts.json` lost) | 106.0 s | logs/make_test.log |
| make runtime (gcc) | `make -j6 BUILD_DIR=build runtime` | PASS, 36 PASS runtime/, exit 0 | in-suite SKIPs = NEEDS-PRIV/NEEDS-BUILD (pe_image Game.exe, D2.LNG, txt/tbl census, dt1 sweep) | 9.1 s | logs/make_runtime.log |
| make runtime (clang) | `make -j3 CC=clang BUILD_DIR=build/clang runtime` | PASS, 36 PASS runtime/ | - | 11.1 s | logs/make_runtime_clang.log |
| repo_guard tree | `python3 tools/repo_guard.py tree` (worktree) | PASS, 0 violations | - | 0.1 s | logs/repo_guard_tree.log |
| repo_guard_test | `python3 tools/repo_guard_test.py` (worktree) | PASS, 11 tests | - | 1.2 s | logs/repo_guard_test.log |
| check_all full sweep | `bash tools/check_all.sh --out-parent build/w90-gates/check_all --jobs 3` | FAIL: 140/187 (rows below) | mixed, no drift | 1498.5 s | logs/check_all_full.log + check_all/…/summary.tsv |
| apple core gcc/clang | cmake `-DD2R_APPLE_CORE_ONLY=ON -DCMAKE_C_FLAGS=-Wall -Wextra -Werror` + ctest | PASS 6/6, 6/6 | - | 1.9 / 12.2 s | logs/apple_core_{gcc,clang}.log |
| apple shell check gcc/clang | `-DD2R_APPLE_BUILD_SHELL_CHECK=ON -DD2R_SDL3_PROVIDER=find_package -DD2R_APPLE_FFMPEG=ON` | PASS 15/15, 15/15 | - | 21.1 / 3.3 s | logs/apple_shell_{gcc,clang}.log |
| apple resources gcc/clang | core + `-DD2R_APPLE_BUILD_RESOURCES=ON` | PASS 7/7, 7/7 | - | 2.5 / 2.2 s | logs/apple_resources_{gcc,clang}.log |
| apple primary host gcc/clang | shell + FFmpeg + resources + `-DD2R_APPLE_BUILD_PRIMARY_HOST=ON` | PASS 16/16, 16/16 | - | 5.9 / 4.7 s | logs/apple_primary_{gcc,clang}.log |
| apple source validator | `python3 -I platform/apple/checks/validate.py` | PASS | - | 0.0 s | logs/apple_validate.log |
| check_all apple-core (gcc, clang) | inside the sweep | PASS, PASS | - | 3.0 s | check_all/…/{gcc,clang}-apple-core.log |
| opt-in test-apple-primary-library-build | `make test-apple-primary-library-build` | FAIL | REAL-REGRESSION R1 (D2.LNG) | 12.4 s | logs/apple_primary_library_build.log |
| opt-in test-kernel32-sync-tsan gcc/clang | `make CC=… test-kernel32-sync-tsan` | PASS, PASS | - | 4.0 / 3.4 s | logs/ext_test-kernel32-sync-tsan_{gcc,clang}.log |
| opt-in test-shift | needs `build/venv/bin/python` + Unicorn | SKIP | NEEDS-BUILD (venv lost; no network) | - | - |
| opt-in test-integer-flags(-unicorn) | needs `$(BUILD_DIR)/integer-instruction-fixtures` Ghidra export (+Unicorn) | SKIP | NEEDS-BUILD | - | - |
| opt-in test-cine-real-sanitize | needs `CINE_MPQ_DIR` video MPQs | SKIP | NEEDS-PRIV (installer tomes) | - | - |
| make game / game-proof, check_all --probe | need priv Game.exe + Ghidra export + libgame | SKIP | NEEDS-PRIV + NEEDS-BUILD (w90-pe/w90-lift's lanes) | - | - |

### check_all non-PASS rows (both compilers unless marked)
| target | result | class | root cause (introducing commit) | fix verified? |
|---|---|---|---|---|
| test | INCOMPLETE | NEEDS-BUILD | 3 abi handoff skips, `build/glm-wave1/...verified_contracts.json` lost | - |
| test-d2s-bundle | INCOMPLETE | NEEDS-PRIV | "real bundle not accessible" (priv/ d2s bundle) | - |
| test-save-header | INCOMPLETE | NEEDS-BUILD | FleetHero.d2s run evidence under `build/w12-boot` lost | - |
| test-recomp | FAIL | NEEDS-BUILD (+ masks R6, R8) | `build/fib.exe`, `build/fib_pcode.json` lost | yes, partly (fixtures regenerated, see below) |
| test-xcheck | FAIL | NEEDS-BUILD | `reference/prior-art/abyss/AbyssEngine` clone lost (gitignored; re-clone needs network) | - |
| test-audio-cleanup-retry(+san), test-audio-runtime-integration(+san), test-owned-adapters, test-primary-adapter, test-primary-host (gcc only), test-game-media-session | FAIL | REAL-REGRESSION R2 | link error: `undefined reference to d2r_rsrc_set_module`. misc_adapters.c gained a kernel32_rsrc dependency (79502929, Oct 10); frozen SOURCES lists not updated | yes |
| test-game-media-session (second layer) | FAIL | REAL-REGRESSION R3 | wraps `d2r_register_shim_ordinal` only; a871b4d2 (Oct 14) moved every lane to the `_ex` registrars | yes |
| test-game-runtime-prepare(+san), test-cine-install | FAIL | REAL-REGRESSION R3 | same a871b4d2 `_ex` move: the `--wrap=d2r_register_shim[_ordinal]` fault injection never fires | yes |
| test-cine-rate(+san) | FAIL | REAL-REGRESSION R4 | link error `d2r_register_shim_ex/_ordinal_ex`. bink_lifecycle_test.c stubs only the plain registrars (a871b4d2) | yes |
| test-apple-resource-transfer (gcc only) | FAIL | REAL-REGRESSION R1 | 3c20cb59 (Oct 15, gap A6) made D2.LNG a PE32 check; the fixture still writes MPQ bytes to D2.LNG (`D2.LNG: invalid or unreadable`) | yes |
| test-excel-linkers(+san), test-excel-preflight (gcc only), test-public-headers | FAIL | REAL-REGRESSION R5 | compile errors `unknown type name d2r_excel_*`. 587aace6 (Oct 8 checkpoint) replaced `excel_compile.h` with the `d2r_xc_*` API; the a6d5c22e-era lanes are orphaned | no (non-minimal) |
| test-adapter-contracts | FAIL (4) | REAL-REGRESSION R7 | a29ae850 (Oct 7) upgraded DSOUND #1 to stdcall/12; the catalogue now has 0 `unknown` rows, so the tests' self-declared precondition fails | no (tools/recomp owner) |
| test-build-registration | FAIL | REAL-REGRESSION R9 (harness) | check_all.sh's snapshot omits the tracked `.github/`; the test reads `.github/workflows/ci.yml`. Direct run PASSes (logs/direct_test-build-registration.log) | yes |

Masked under test-recomp, found by running each member separately:
- PASS: test_pcodelift (except the fib leg), test_pcodelift_regressions (32 results, 1496 samples),
  test_build_game, difftest/repros, test_x87_regressions (411 supported, 0 failed, 8 known gaps).
- FAIL, NEEDS-BUILD: difftest/test_difftest needs Unicorn in build/venv.
- FAIL, REAL-REGRESSION R6: test_shift_flags fails at "different opcode". The
  362733db/e1dd5e3f detector widening (Oct 9-10, SHL + five-flag record) left the
  test stale in at least four places:
  - guard "different opcode" (D3 E0 is now an accepted SHL);
  - guard "unrelated operand sign";
  - the "standalone loader" count (2 detections, not 1);
  - the recognition matrix row `('recognition','shr',8,'register','cl',False,4)`.
  This needs the lifter owner to decide whether the test or the detector is right.
- R8 = R6's family. Nothing else is masked.

Regenerated fixtures (NEEDS-BUILD made reproducible, with no game bytes):
- `python3 tools/recomp/make_fib_pe.py --out build/w90-gates/fixtures/fib.exe`
  wrote 1536 bytes, sha256 b9283e5d….
- `sh tools/ghidra/run_headless.sh fib.exe tools/ghidra/export_pcode.py fib_pcode.json`
  (TMPDIR under /tmp/opencode/w90-gates-ghidra, MAXMEM=4G, 8 s) wrote 2 functions and
  81 ops, matching PIPELINE.md's table.
- With both fixtures in place, `test_pcodelift.py` fully PASSes, including fib
  end-to-end with result = 55 (logs/fixtures_test_pcodelift.log).

Flake observed once: in one `test-apple-primary-library-build` probe, CMake's FindZLIB
failed with `missing: ZLIB_LIBRARY` even though /usr/lib/libz.so exists. The immediate
rerun passed, and so did every other ZLIB configure that day
(logs/apple_primary_library_build_PROBE_LNG{,_r2}.log). The cause is unknown, possibly
host contention.

Vacuous row: check_all's `repo-guard` row runs in a git-less snapshot, so it checks 0
files. The real evidence is the worktree run above.

## FILES
- `docs/fleet/status/w90-gates.md` (this file; the only tracked file touched).
- Untracked, under `build/w90-gates/` only:
  - snapshots `src-f47d5be7/`, `src-probe-lng/`, `src-probe-fixes/`, `src-with-fib/`;
  - `check_all/`, `check_all_probe/`, `apple/`, `logs/`, `results.tsv`, `fixtures/`, `bin/`, `debug/`.
- `/tmp/opencode/w90-gates-ghidra` was deleted.
- No edits to `runtime/**` or `tests/**`, because no toolchain drift needed fixing.

## VERIFY (re-run from the repo root; S=build/w90-gates/src-f47d5be7)
- `git archive f47d5be7 | tar -x -C $S`, then `make -C $S BUILD_DIR=build poc test` and
  `make -C $S -j6 BUILD_DIR=build runtime | grep -c '^PASS runtime/'`. Observed: exit 0, exit 0, `36`.
- `make -C $S -j3 CC=clang BUILD_DIR=build/clang runtime | grep -c '^PASS runtime/'`. Observed: `36`.
- `python3 tools/repo_guard.py tree`. Observed: `repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`.
- `python3 tools/repo_guard_test.py`. Observed: `Ran 11 tests … OK`.
- `bash $S/tools/check_all.sh --out-parent $PWD/build/w90-gates/check_all --jobs 3`. Observed:
  `RESULT 140 passed, 47 failed/incomplete` with exit 1 (the rows above).
- `build/w90-gates/bin/apple.sh {core,shell,resources,primary} {gcc,clang}`. Observed:
  `100% tests passed` 6/15/7/16 for each compiler.
- `grep -rl 'warning:' build/w90-gates/check_all build/w90-gates/logs build/w90-gates/apple`.
  Observed: no output.

## STATUS
done. The canonical gates are green on today's toolchain with zero drift. The
check_all red rows are fully classified and none of them is drift. 15 of the
REAL-REGRESSION rows have verified minimal patches waiting for root.

## PROPOSALS (I own none of these files; root decides)
The combined verified diff is `build/w90-gates/debug/probe-fixes.diff` (14 files,
sha256 43aa96d4…). I re-ran the 15 affected targets through check_all on both compilers
from the patched copy: `RESULT 29 passed, 0 failed/incomplete`, exit 0, 577 s. The run is
`build/w90-gates/check_all_probe/20261028T103550Z-6k7g3506/summary.tsv` and the log is
logs/PROBE_check_all_patched_targets.log.

- **P1 (R1, D2.LNG fixtures):**
  - `tests/astra_wave62/resource_transfer_test.c`: skip D2.LNG in the archive loop and
    write `pe` to D2.LNG. This mirrors `platform/apple/checks/resources_test.c` after A6.
  - `tests/astra_wave71/apple_library_build_test.py:144`:
    `pe if name in ('Game.exe', 'D2.LNG') else archive`.
  - Both verified PASS.
- **P2 (R2, rsrc link):** add `runtime/src/kernel32_rsrc_adapters.c` after
  `misc_adapters.c` in these SOURCES lists:
  - `tests/astra_wave41/test_runtime_session_recipe.py` (feeds the glm_wave47 audio recipe);
  - `tests/astra_wave55/recipe.py`;
  - `tests/astra_wave62/primary_host_recipe.py`;
  - `tests/astra_wave48/game_media_session_recipe.py`;
  - the `misc_adapter` lane of `tests/glm_wave1/integration_acceptance.py`.

  All verified PASS. Unverified, same drift: `tests/astra_wave37/test_runtime_prepare_recipe.py`,
  wave42/43/50/53 recipes, `tests/glm_wave2/sidecar_loading_test.py`.
- **P3 (R3, `_ex` fault injection):**
  - Makefile `GAME_RUNTIME_WRAPS` += `-Wl,--wrap=d2r_register_shim_ex -Wl,--wrap=d2r_register_shim_ordinal_ex`,
    plus matching `__wrap_*_ex` in `tests/astra_wave33/game_runtime_prepare_test.c`.
  - `cine_install_recipe.py` += `-Wl,--wrap=d2r_register_shim_ex`, plus `__wrap_d2r_register_shim_ex`
    in `cine_install_test.c`.
  - `game_media_session_recipe.py` += `--wrap=d2r_register_shim_ordinal_ex`, plus a wrapper in
    `game_media_session_test.c`.
  - All verified PASS (gcc, clang, sanitize).
- **P4 (R4):** in `tests/astra_wave23/bink_lifecycle_test.c`, add `d2r_register_shim_ex` and
  `d2r_register_shim_ordinal_ex` stubs that forward to the existing capture stubs.
  test-cine-rate(+san) verified PASS on gcc and clang.
- **P5 (R9):** in `tools/check_all.sh`, add `'.github'` to the snapshot copy tuple.
  test-build-registration verified PASS under check_all.
- **P1/P2 pin cascade (must land together with P1/P2):** these files are hash-pinned, so the pins must be bumped:
  - `primary_host_recipe.py`: pinned by `ACCEPTED` in `tests/astra_wave71/apple_library_build_test.py`
    (confirmed: "Accepted source drift"), `tests/astra_wave66/recipe.py`, and `tests/glm_wave66/registration_test.py`;
  - `resource_transfer_test.c`: pinned by `tests/glm_wave66/registration_test.py`;
  - `apple_library_build_test.py`: pinned by `tests/glm_wave75/registration_test.py`.

  Both registration tests PASS at HEAD and FAIL on the pin with the patches applied
  (logs/PROBE_tests_glm_wave{66,75}_registration_test.py.log). Several docs/fleet review
  files also cite the old hashes, which is historical.
- **P6 (R5, excel API):** owner decision. Either port test-excel-linkers, test-excel-preflight
  and the test-public-headers `excel_compile` probe to the `d2r_xc_*` API, or retire those
  three registrations. They have been dead since 587aace6.
- **P7 (R7):** in `tools/recomp/test_adapter_contracts.py`, build a synthetic catalogue row
  with DSOUND #1 = unknown/None for the 4 unknown-convention tests. The live catalogue has no
  unknown rows left.
- **P8 (R6):** the lifter owner should reconcile `tools/recomp/test_shift_flags.py` with the
  widened `find_shr_of_fixes` (the four stale points listed above).
- **P9:** stage the regenerated `build/w90-gates/fixtures/fib.exe` and `fib_pcode.json` as
  `build/fib.exe` and `build/fib_pcode.json` (check_all's fixture source), or document the
  two-command regeneration in PIPELINE.md.

- **Observations, not acted on:**
  - `tools/check_doc_links.py --root .` reports that `runtime/src/winsock_adapters.c` and its
    header cite `docs/realm/WINSOCK_GATE_HOOK.md`, which does not exist at HEAD (2c7d252d).
    The doc may be in the triaged WIP backup.
  - The top-level `build/{poc,poc.c,fib.exe,codex-*,glm2-*,claude-wave4,glm-wave1,w16-storm,intake-tests}`
    entries were created between 10:13 and 10:24 UTC by another session; none of my
    commands ran in the worktree's `build/`.

## NEXT
Root lands P1-P5 together with the pin bumps, then re-runs check_all. Expected result:
all R1-R4 and R9 rows go green, leaving NEEDS-*, R5, R6 and R7. Then the owners decide P6-P8.
