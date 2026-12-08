# Integration acceptance gate

One strict driver, `tests/glm_wave1/integration_acceptance.py`, re-runs the
focused acceptance surface of the adapter lanes, the finished GLM wave-1
fixes and the Claude wave-4 deliverables. Its own behavior is pinned by the
hermetic `tests/glm_wave1/integration_driver_test.py`. Run both from the repo
root:

```sh
python3 tests/glm_wave1/integration_acceptance.py --list              # catalogue
python3 tests/glm_wave1/integration_acceptance.py                     # full gate
python3 tests/glm_wave1/integration_acceptance.py --negative-control  # runner self-check
python3 tests/glm_wave1/integration_driver_test.py                    # driver tests
python3 tests/glm_wave1/integration_driver_test.py --round4-mutations # five repair controls
```

Artifacts go to `--outdir` (default `build/integration_acceptance/`;
anything outside `build/` is refused). Three checks write documented
scratch elsewhere under `build/` (see "External scratch" below). Stdlib
Python only; the only game-derived files touched are the canonical sweep
inputs under `build/` and `priv/`, and those are only hashed.

## Exit codes

There is no lenient mode. A run is green only when every selected check
passed on a stable tree.

| code | meaning |
|---|---|
| 0 | every selected check PASS, every per-check context stable, tree unchanged during the run |
| 1 | any FAIL or TIMEOUT (including a driver exception inside a check) |
| 2 | usage error, unknown name in `--only`/`--exclude`, or an empty selection |
| 3 | any PENDING or SKIP and nothing worse: not citable |
| 4 | `--negative-control`: a control was misclassified |
| 5 | an input changed during its check, or a watched area changed during the run |

Negative-control mode requires every result to be CONTROL-OK **and stable**;
correct classification never overrides an instability exit.

Precedence: 4 > 1 > 5 > 3 > 0. `--only`, `--tag` and `--exclude` give a
**partial** run: `report.json` has `"full_selection": false` and lists
`unselected`, and the summary line prints `PARTIAL RUN`. Only an
unrestricted run is a full gate. A check that never sets a status stays
PENDING, so it can't pass by accident.

## What each status requires

* **PASS:** an observed zero exit, with no sanitizer report anywhere in
  stdout or stderr (`ERROR: AddressSanitizer|LeakSanitizer|...`,
  `SUMMARY: ...Sanitizer`, `runtime error:`). Python unittest output must
  have no skipped cases and not `Ran 0 tests`. No process may be left in
  the check's process group.
* **TIMEOUT:** each check has one budget, its listed `timeout`. Every step
  draws from it: `cc -MM`, contract generation, `pkg-config`, the compile
  and the run. Each step runs in a new session. On timeout, exactly that
  process group is SIGKILLed. A step that starts after the budget is spent
  is a TIMEOUT without being run.
* **PENDING:** a GLM test whose maker is still in flight, a tests/glm_wave1
  file the catalogue doesn't know (`uncatalogued_*`), a dependency that
  didn't pass in this run, or a stale or absent canonical sweep.
* **SKIP:** an environment prerequisite is missing (SDL3 via pkg-config),
  or unittest skipped cases.

## Runtime policy

* **Builds.** `-std=c11 -Wall -Wextra -Werror`, plus
  `-O1 -fsanitize=address,undefined -fno-sanitize-recover=undefined
  -fno-omit-frame-pointer` for the `_asan` variants. A warning fails the
  build; there is no fallback and no `-Wno-error`.
* **Sanitizer environment.** Every child gets a pinned environment.
  Inherited `ASAN_/LSAN_/UBSAN_/TSAN_/MSAN_/HWASAN_OPTIONS` and
  `*_SYMBOLIZER_PATH` are dropped, never merged. The driver sets
  `ASAN_OPTIONS=detect_leaks=1:halt_on_error=1:abort_on_error=0`,
  `UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1` and
  `LSAN_OPTIONS=report_objects=0`. No suppressions exist.
* **Stale binaries.** A check deletes its binary and build log before
  compiling. `py_kernel32_text_contract_check` depends on
  `c_kernel32_text`: selecting the contract check pulls the C check into
  the same run, ahead of it. It consumes only that run's binary, checked by
  sha256 against the copy recorded after the C check passed. Otherwise it is
  PENDING.
* **Fingerprints.** Each check hashes its real inputs before and after it
  runs:
  * C checks: their sources plus every header `cc -MM` resolves. If
    `-MM` fails, `runtime/include` and `platform/host` are hashed whole.
  * `user32_adapter`: also `tools/recomp/` (the `build_game.py` generator)
    and the catalogue.
  * Python tests: their test directory plus `tools/recomp`, `runtime`,
    `platform` and `metadata`, and a bounded AST import closure. This includes
    the viewer's `tools/mpq.py` and `tools/celview.py`, transitive local imports
    and package initializers. Local search roots are the script directory,
    `tools`, `tools/recomp`, `tests/claude_wave4` and `tests/glm_wave1`.
    The ABI test also fingerprints its optional handoff JSON explicitly.
    Missing/unresolved imports, detected dynamic loading (including aliased
    `import_module`), escaping sources and scan-budget exhaustion fail the
    check before its body runs. No warning fallback or assumed provenance.
    Python scanning is limited to 256 sources, 2 MiB per source, 16 MiB total.
    Directory envelopes are bounded to 8192 entries, 8 MiB per file and
    64 MiB total; unexpected vendor/build/venv subtrees or symlinks fail
    instead of being traversed or silently omitted.
  * Auditor self-test: also the fixture tree.
  * Sweep cross-check: the reports plus all 19 canonical inputs.

  The whole-run snapshot covers `runtime`, `platform`, `tools/recomp`,
  `tools/repo_guard.py`, `tests/claude_wave4`, `tests/glm_wave1`,
  `metadata` and `Makefile`, plus a non-recursive `tools/*.py` snapshot
  (256 files / 2 MiB each). It does not recursively hash all of `tools` or
  the repository. A dependency edit invalidates both check and run scope.

  Provenance scope is conservative static analysis, not runtime tracing or
  a proof about arbitrary Python. The catalogue's existing runtime/platform/
  metadata envelopes cover known subprocess sources and data. Generated code,
  computed import aliases, environment-installed plugins and external tools
  require review; the scanner does not claim to discover all such behavior.
  Stdlib is part of the recorded Python environment, not individually hashed.
  Unresolved third-party imports fail closed even if they occur in an optional
  branch. The sole source-bound exception is the exact reference-model shift
  invocation described below; actual Unicorn execution still fails closed.

## Coverage

`--list` shows 55 checks:

* **Audit.** `audit_strict` runs the auditor's `audit --strict-pending`,
  then checks its `report.json`: all 12 lanes must be present, including
  the new `kernel32_boot`, which must register exactly 14 imports.
  `auditor_selftest` runs the auditor's hermetic self-test, with its scratch
  redirected into the gate's outdir through `D2R_ADAPTER_ACCEPTANCE_OUT`.
* **Wave-4 C tests.** 15 tests from `tests/claude_wave4`, each in a normal
  and an `_asan` variant.
* **GLM C regressions.** 5 finished tests, each normal and `_asan`, built
  from their documented source lists:
  * `boot_import_test.c` (kernel32_boot lane, header build line);
  * `thread_cleanup_test.c` (Makefile `test-threads`,
    `-fno-strict-aliasing`);
  * `files_adapter_test.c` (header build line, private sandbox argument);
  * `process_adapter_test.c` (`docs/reversing/adapters/KERNEL32_PROCESS.md`);
  * `winshim_layout_test.c` (header: `winshim.c` + `address_space.c`).
* **Python.**
  * Wave-4 `boot_runner_test.py`, `test_recover_boot_targets.py`,
    `kernel32_text_contract_check.py` (dependent) and
    `menu_native_archive_test.py --no-real`.
  * The DT-013 guard `tools/recomp/test_shift_flags.py`, tagged `oracle`:
    17,280 + 17,280 cases.
  * GLM `abi_contract_test.py` and `boot_probe_test.py`.
* **Pending by catalogue** (maker in flight; move a row into
  `C_TESTS`/`PY_TESTS` once the maker is terminal and reviewed):
  `socket_adapter_test.c`, `fp80_oracle.py`, `fp80_test.c`,
  `boot_tail_test.py`.
* **`canonical_sweep_crosscheck`**, read-only, never launches the sweep.
  It checks:
  * `report.json` against `report_sha256.txt`, along with the pre-fix
    report's sha; a missing pre-fix digest is FAIL even if both reports
    have internally consistent content;
  * that the 19 input hashes match between start and end, and that the
    swept `pcodelift.py` is the cited
    `e61e47185bfe4f1163ffc53cce90251f3d2d111b8f24fc7ff1ed4c20a89fcd42`;
  * every input against the current tree. Any difference makes the result
    PENDING: "rerun the sweep before citing it";
  * meta `lifter_hash 462a5c01e516` and `inputs_stable`;
  * function verdicts pass 13121 / pass-prefix 87 / inconclusive 16 /
    fail 2, and seed outcomes 26016 / 368 / 65 / 3;
  * DT-013 `0x429440` pass or pass-prefix, and the failing functions are
    exactly `0x584cd0` (HL-005) and `0x67d050` (HL-004);
  * that, compared with the pre-fix sweep, only `0x429440` changed.

  The start and end header lines (time, HEAD) are read from the files and
  reported, not hardcoded. Scope: isolated-body seeded agreement against
  Unicorn, not game boot.
* **`repo_guard_tree`.**

### External scratch

| check | writes |
|---|---|
| `auditor_selftest`, `audit_strict` | only inside the gate's `--outdir` |
| `py_boot_runner_test` | `build/claude-wave4/boot_runner_test/` (test's documented scratch) |
| `py_glm_boot_probe_test` | `build/glm-wave1/boot_probe_fixes/test/` (test's documented scratch) |

Don't run those two while a maker is using the same test.

## Adapter auditor changes (`tools/recomp/test_adapter_contracts.py`)

* **Boot lane.** `LANES` gains `kernel32_boot` (`kernel32.dll`).
  `INVENTORY` compares its `d2r_kernel32_boot_entries()` declarations with
  what it actually registers.
* **Output directory.** `D2R_ADAPTER_ACCEPTANCE_OUT` moves the self-test
  scratch. It must still resolve inside `build/`.
* **Unknown-convention tests now use a truly unknown row.** The catalogue
  now verifies `InterlockedIncrement` and WS2_32 #9 as stdcall/4, so the
  old tests and fixture would have passed vacuously or failed for the wrong
  reason. They now use `dsound.dll` ordinal 1, which is observed by
  ordinal only, with no symbol or convention. Each test asserts that
  precondition first.
* **Content-level sensitivity.** The `bad_unknown_conv` fixture registers
  DSOUND #1 in `misc`, which must produce exactly `UNBINDABLE_UNKNOWN_CONV`
  and `PROBE_TRAP` on `DSOUND.dll!#1`. In the same build it registers
  WS2_32 #9, same shape, in `socket_stubs`, which must PASS and probe OK. A
  unit test also shows the same DSOUND #1 registration becomes clean once
  its catalogue row is verified.

## Verification of the gate itself

* `integration_driver_test.py`: 47 hermetic tests (the original 39 guards plus eight round-4 regressions). They cover:
  * every negative control;
  * the exit-code table and its precedence;
  * empty, unknown and partial selection;
  * dependency pulling, and refusal of stale or tampered binaries;
  * the pinned sanitizer environment;
  * sanitizer reports on an exit-0 run;
  * `Ran 0 tests` and skip handling;
  * shared per-check budgets and listed-equals-enforced timeouts;
  * the fingerprint contents;
  * audit lane and boot-row enforcement;
  * GLM test coverage, including the `uncatalogued_*` fallback;
  * a synthetic canonical sweep: PASS, absent, tampered, stale input,
    wrong counts, wrong lifter, wrong scope, missing pre-fix report.
* **Mutation check.** Setting `D2R_ACCEPTANCE_DRIVER` to a modified copy
  must make the suite fail. Twelve mutations were each killed:
  * PENDING treated as green;
  * instability ignored;
  * empty selection treated as green;
  * inherited sanitizer environment;
  * no sanitizer scan;
  * timeout killing only the direct child;
  * stale binary kept;
  * a `-Wno-error` fallback;
  * skips passing;
  * the boot lane dropped;
  * a hardcoded sweep HEAD;
  * a dependency consuming any on-disk binary.
* `--negative-control` runs 12 controls through the real runner paths:
  * exit 3 must be FAIL;
  * a child and grandchild must hit TIMEOUT and leave no survivor;
  * a leftover background process must be FAIL and get killed;
  * an ASan leak and a UBSan overflow, both under hostile inherited
    `*SAN_OPTIONS`, must be FAIL;
  * a sanitizer report with exit 0 must be FAIL;
  * a stale binary plus a failing compile must be FAIL with the binary
    removed;
  * an unused static function must be FAIL;
  * a slow compiler must hit TIMEOUT;
  * a skipped unittest must be SKIP;
  * a dependency binary not built in this run must be PENDING;
  * an input mutated during a check must be unstable and exit 5.

## Recorded results (2026-10-07; live tree, NOT citable)

Concurrent makers were still editing during these runs (socket lane,
host bridges / `user32shim.c`, winshim layout, boot runner, fp80, shared
tails), and root committed `743631c` meanwhile. Every live result below is
therefore **pending**, not final. Exact output is in the ignored
`build/opus-wave5/acceptance_gate_fixes/` (`run2.txt`, `run2/report.json`).

* **Strict audit:** all 12 lanes PASS, with `kernel32_boot` registering 14
  imports. Inventory is 284 declared = 284 registered. Static boot-slice
  coverage is 163/176 core imports bound (not game boot). 15
  `PARTIAL_CONTRACT` warnings remain on audio/Bink stubs; they are
  warnings, not defects, and are listed in the check's findings.
* **Full gate,** excluding three checks (partial run):
  * excluded: `shift_flags_DT013` (17k oracle, not re-run),
    `py_boot_runner_test` and `py_glm_boot_probe_test` (shared scratch
    in use by another maker);
  * result: 46 PASS / 2 FAIL / 4 PENDING, whole run UNSTABLE, exit 1;
  * the FAILs: `c_gdi32_adapter` and `c_gdi32_adapter_asan`,
    `11 FAILURES` in present-info assertions at
    `tests/claude_wave4/gdi32_adapter_test.c:466,485,513-515`, after
    `runtime/src/user32shim.c` changed at 12:39 under an in-flight maker;
  * the PENDINGs: the four in-flight GLM tests.
* **Canonical sweep cross-check:** PASS. 19/19 inputs matched that run’s frozen
  tree. This historical source-bound result is not current acceptance. Header HEADs are `a6d377a` → `ff5020c`. Verdicts are 13121/87/16/2,
  seeds 26016/368/65/3. DT-013 is pass/prefix, and the diff against the
  pre-fix sweep is exactly `0x429440`.
* **No sanitizer report** in any check that ran, with the pinned
  environment.

## Native boot — recorded blocker (not re-run here)

The gate does not run the boot probe; `make game` artifacts are root's.
The latest record:

* 58 import calls, then a `cpu-trap` at `0x0068c9c9` transferring to the
  unregistered shared tail `0x0068c9fa`;
* stage lower bound `crt_static_init`;
* **WinMain and the menu are not reached.**

The shared-tail recovery and its test (`boot_tail_test.py`) are in flight
and PENDING here.

## Open items

1. The in-flight GLM tests above: catalogue them when their makers are
   terminal.
2. The `gdi32_adapter` regression against the current `user32shim.c`.
3. 15 partial audio/Bink contracts.
4. HL-004 / HL-005 / HL-003 stay open in the difftest sweep.
5. A full, unrestricted, stable run, exit 0, is still required before
   anything here is cited as green.

## Round-4 driver repair (2026-10-07)

Three additional round-3 findings are repaired: actual Python dependencies
are included in check/run fingerprints; negative-control mode preserves
instability exit 5; the pre-fix sweep report must have a matching digest.
New regressions exercise real catalogue callbacks against private copies of
both viewer dependencies, main() at both instability scopes, unresolved and
dynamic imports, bounded scans, transitive packages, and absent/tampered
pre-fix digests. Synthetic mutation bodies establish driver behavior only,
not viewer/game correctness. Existing 39 guards and 12 controls are retained. The tracked
`--round4-mutations` command reverses each repair (including check/run
dependency coverage separately and unresolved-import refusal); all five must
produce assertion failures, never merely loader or setup errors.

Evidence and exact frozen hashes belong under
`build/astra-fleet-wave2-20261007/acceptance_gate_round4/`. This is focused
driver repair evidence. The whole-tree gate remains pending root integration
and active makers; no game boot, menu, Apple SDK or GPU milestone is claimed.
The historical GDI failure above has since received a root assertion repair;
this round does not independently certify the host bridge.


## Round-6 shift provenance routing (2026-10-07)

The default shift check runs the Python reference model plus normal/sanitized C
comparisons. It does **not** request the actual-instruction Unicorn oracle.
The driver admits only logical argv `tools/recomp/test_shift_flags.py` and
executes exactly `[sys.executable, "-I", "-B", "tools/recomp/test_shift_flags.py"]`.
The reviewed script SHA256 is
`5154093ec51b1b2b8dec5c0d775b1d9b5985cbf76937c0ef01a9cc58c6592472`
(re-pinned 2026-12-08; until then
`d0c795de08d5bae40ab4d9b3e4d2358e5606badc959d5ce5fc258b3b425a0507`, the script
as it stood before commit `27c8a6d1`. That commit changed eleven lines of
fixture expectations for the shift-flag fixes: `expect_correction` and the
`shr_of_snapshots` counts. The pin was not moved with it, so this gate failed
from then until the re-pin. The argument parser, `main` and both import sites
are as reviewed).
That digest binds argparse's `store_true` default, `parse_args`, and main entry.
AST checks additionally require the two original imports inside `unicorn_check`
and its sole reference in `unicorn_check(fixtures, cases) if args.unicorn else None`.
Only those two AST import nodes are excluded from dependency resolution. All
transitive reference-model sources, including the current lifter, remain hashed.
Source changes (even comments), aliases/call changes, any additional argv or
`--unicorn` invalidate the route. The execution boundary checks again; an unbound
static scan still rejects the external import. No module-name whitelist exists.

`inspect_oracle_identity(interpreter, deadline, expected=None)` provides bounded
**inspection-only** evidence: isolated chosen interpreter and venv config,
environment digest, resolved package payload, loaded Python modules, and Linux
file-backed mappings (native library plus loaded dependencies). It checks mapping
inode/device identity and hashes bytes; version text alone is insufficient.
Missing package/library, unsupported platform, changed retained manifest or
exceeded file/time budgets raise an error. Environment values are not published.
Use a retained manifest as `expected` for comparison; discovery without it only
records an observation and does not approve that package. Inspection never runs
the shift corpus and is not consumed as an acceptance permit.

Actual `--unicorn` execution is unsupported and remains nonzero. A separate PID's
inspection cannot establish which images a subsequent oracle process loads,
including lazy `dlopen` dependencies. Even Linux path/inode/hash observations do
not attest all already-mapped pages against concurrent in-place writes. Enabling
that route needs a reviewed same-process launcher/shift-script attestation and
an immutable approved package/native dependency snapshot. macOS loaded-image
attestation is also unimplemented. This round does not edit the peer-owned shift
script, accept an external native package, or imply actual Unicorn results.

The original 47 self-tests, 39 original guards, 12 negative controls and five
`--round4-mutations` controls remain. Seven routing/identity guards and four
`--round6-mutations` controls are added. The 12-lane/14-boot-registration inventory
and unresolved peer-package PENDING rows are unchanged. Evidence is confined to
`build/astra-fleet-wave4-20261007/acceptance_shift_provenance_round6/`; no costly
oracle corpus, canonical sweep, full integration or Apple/game milestone is
established. Historical sweep hashes remain binding and cannot accept a changed
lifter or loader as current evidence.

The bounded real inspection on this host observed 177 files, including the
venv's `unicorn/lib/libunicorn.so.2`, with repeatable hashes. It returned **1**:
32 system image mappings reported device `00:1e`, while `stat` reported `00:1f`
(inodes agreed). The library itself mapped from the workspace device. The
inspection retains all mismatches and hashes, but refuses to infer that the
system dependency paths prove backing-image identity across that mismatch.
A private copied-package source mutation changed its observed manifest; no
installed package was modified. These observations are not native acceptance.

## Adapter-integrator verification (2026-10-07)

The five integrator-owned C tests now have a reusable plain/O2/sanitizer
runner at tests/claude_wave4/adapter_acceptance_fixtures/check_owned_matrix.py.
It reuses this gate's source lists, bounded subprocess runner, pinned
sanitizer environment and fingerprints, and reports its narrower scope
explicitly. No gate prerequisites or pending rows were removed.

Observed focused gate: 13 PASS, whole-run context STABLE, exit 0; 43 other
catalogued checks were not run by that selection. The 12 primary lanes
declare/register 288 imports with no duplicates or defects, and the boot
lane has 14 registrations. Fifteen audio partial-contract warnings remain.
Driver self-test: 54 tests, OK. Round-4 and round-6 mutations: all five and
four controls killed by assertions. Negative-control mode: 12 CONTROL-OK,
whole-run context STABLE, exit 0. See
[ADAPTER_ACCEPTANCE.md](../ADAPTER_ACCEPTANCE.md) for exact commands.

The six separately selected peer checks report PENDING, stable, exit 3:
four in-flight catalogue rows (socket, fp80 oracle, fp80 C, boot tail),
uncatalogued sync_adapter_test.c, and the stale canonical sweep. The sweep's
19 saved start/end hashes agree with each other; current pcodelift.py and
cpu.c differ from the saved inputs. These results cannot establish a full
gate pass. Updating peer rows requires orchestrator review; accepting a new
sweep requires new evidence, not replacing the historical expected hashes.

The owned C matrix passes all 15 Clang variants and all 334 real-image misc
lookup round trips in each variant. GCC 16's four O2 builds encounter the
committed winshim.c key_full_path truncation warning under Werror. That raw
shim requires an owner fix; no warning suppression was added. The native
boot probe still stops after 58 imports at the known shared-tail blocker.

Later handoff checks ran during peer edits. The matrix still passes each of
15 tests but returns exit 5 for a changed tree. The final focused selection
returns 12 PASS / 1 FAIL: its strict audit fails to build the newly present
unitcomp.c because snprintf has no stdio.h declaration. Platform/runtime
context also changes. The final make run fails four peer boot-tool cases;
the earlier complete make run passed. These are current acceptance blockers,
outside integrator ownership. Fix them and rerun in a quiet source window;
the historical stable results above cannot certify the changed worktree.
