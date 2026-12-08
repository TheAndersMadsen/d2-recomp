# w41-exit-ci — cooperative-exit gate wired into CI (ready)

READY TO COMMIT for the owned delta. Root alone commits; the ci.yml diff vs
HEAD also contains inherited dirty edits from earlier waves, which are
preserved untouched — only the delta below is this task's work.

Done: wired the stable source-authored
`tests/astra_wave38/test_cooperative_exit.py` into the existing CI Python
lane exactly once, via its existing aggregate-only make registration
`test-cooperative-exit` (Makefile wave-40 block by w40-focused-registration,
unchanged). No make lane per-compiler duplication: the gate is self-matrixing
(it internally compiles+runs probe + both legacy lanes under gcc AND clang in
unique per-run dirs), so it was appended only to the `synthetic` job's
"Synthetic Python suites" make line (once per runner) and explicitly not to
the per-compiler `runtime-matrix` job or any core aggregate. tools/check_all.sh
already single-passes the target (its `single_pass` set), unchanged. No priv/
dependency: the gate freezes tracked sources only and writes under gitignored
`build/w38-exit-propagation/`. Media, cine-frame, cine-caller and guard lanes
are byte-identical; no Makefile edit; no remote Actions run claimed.

FILES (exact owned delta):

- .github/workflows/ci.yml — comment paragraph + appended
  `test-cooperative-exit` on the existing synthetic-Python make line only
- tests/astra_wave41/test_exit_ci.py — new placement/failure-propagation check
- docs/fleet/status/w41-exit-ci.md, docs/fleet/outbox/w41-exit-ci.md

VERIFY (all run on this tree, aarch64 Linux, exit 0 each):

`python3 tests/astra_wave38/test_cooperative_exit.py`

Baseline gate: exit 0 in 6.5s; `CODEGEN_GATES PASS`, both `gcc`/`clang`
probe+legacy legs PASS, `EVIDENCE_HASH_CHECK PASS`, `FROZEN_HASH_CHECK PASS`,
`LIVE_DRIFT []`.

`nice -n 10 make -k -j3 test-net test-portability test-menu-native test-save-header test-drlg-harness test-doc-links test-mapview test-apple-identity test-d2s-bundle test-save-itemdb test-cooperative-exit > build/w41-exit-ci/synthetic-lane.log 2>&1`

Exact CI step command (log redirected to the private dir instead of
build/ci): exit 0 in 8.7s; log shows the gate's `COMPILE nice -n 10 gcc …`
then `COMPILE nice -n 10 clang …` legs plus all ten prior lanes green.

`python3 tests/astra_wave41/test_exit_ci.py`

16/16 PASS (one invocation, synthetic-job placement, runtime-matrix and core
aggregates clean, `make -n` plans the authored gate, prior 10+8+3 lane
contracts and cine-caller/guard lanes kept, gate has no priv//machine paths,
failure propagates through the `bash -eo pipefail` tee pipeline: exit 3
negative control, exit 0 positive control).

`python3 tools/check_test_registration.py --candidate tests/astra_wave38/test_cooperative_exit.py`

`REGISTERED … [targets: test-cooperative-exit]  ci=yes` (was `ci=no`); audited
ci invocations 27 → 28 with only test-cooperative-exit added.

`python3 tools/repo_guard.py tree`

`repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`

Local PyYAML parse of ci.yml also OK (structural sanity only; no CI run
claimed). macOS-runner note: Apple's `/usr/bin/gcc` is clang, so the gate's
two passes are clang-equivalent there; GNU-gcc independence on macOS remains
the runtime-matrix brew-install path, unchanged.

STATUS: done for the wiring mission. Not claimed: GitHub Actions execution,
Makefile/check_all.sh changes, cooperative-exit production activation.

NEXT: root commits the owned delta; if a macOS synthetic failure ever
surfaces in the gate, gate it explicitly rather than re-introducing a
per-compiler lane.
