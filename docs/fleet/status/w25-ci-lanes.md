# w25-ci-lanes — CI lane wiring (wave 25)

Updated: 2026-10-07T18:52Z

Current: mission complete for this round. Read completed w22-ci-lanes
(status) and w21-aggregate (status + outbox). The two w21-aggregate-registered
standalone C lanes `test-async-preflight` and `test-seh-activation` are now
invoked by `jobs.synthetic` in `.github/workflows/ci.yml` via a NEW step
"Synthetic C lanes" (`nice -n 10 make -k -j3 test-async-preflight
test-seh-activation 2>&1 | tee build/ci/synthetic-c.log`). The step sits
between the inherited "Synthetic Python suites" step and the existing
synthetic-logs artifact upload (its log is picked up by that upload). Rationale
matches w22's: both lanes are in neither `test:` nor RUNTIME_EXTRA_TARGETS, so
the synthetic job is their ONLY CI coverage; w21-aggregate's outbox entry "TO
w22-ci-lanes" proposed exactly this and left the call to CI ownership. The
`-sanitize` twins deliberately stay aggregate-only: the runtime-matrix job
already sanitizes the linked cores (winshim/address_space/seh) on Linux, and
the aggregate enforces both twins every run.

Inherited workflow dirt preserved byte-for-byte: the full pre-edit diff
(61 insertions / 3 deletions vs HEAD — bash defaults, nice/-k/-j3, tee'd logs,
runtime-sanitize step, artifact uploads, w22's whole synthetic job) is
unchanged; my delta is exactly +10 lines (verified: diff is now 71/3, removed
lines identical).

New owned test `tests/astra_wave25/test_ci_lane_contract.py` (stdlib-only,
read-only, 12 cases) enforces the lane contract: workflow parses (PyYAML when
available, line-structure always); all nine standalone lanes invoked; sanitize
twins absent; no double registration in `test:`/RUNTIME_EXTRA_TARGETS; every
make target referenced by ANY ci.yml job is defined in Makefile/host.mk (the
"don't reference targets before available" guard); lane sources exist; both
lanes registered .PHONY + discovered by check_all.sh; synthetic job references
no priv//build_game; inherited conventions (nice -n 10 make -k -j3, tee
build/ci/, check_all.sh --list) preserved; `make -n` dry-run resolves to the
owners' published link sets.

New-lane coordination: NOT wired anything that does not exist yet. Per the
registration audit, `tests/astra_wave22/async_source_test.c` and
`tests/astra_wave22/seh_recovery_test.c` are MANUAL_ONLY ("registration still
outstanding") and w25-build-lanes owns registering test-apple-identity and any
ready async_source/seh_recovery/bundle-guard lanes. Outbox entry sent to
w25-build-lanes (docs/fleet/outbox/w25-ci-lanes.md) asking for a ping when
registrations land; I wire them into the synthetic job in a later round. A
negative control proves the contract test fails if a not-yet-registered target
(e.g. test-apple-identity) is referenced prematurely.

## Last verified results (all commands run in this worktree)

- `PYTHONDONTWRITEBYTECODE=1 python3 tests/astra_wave25/test_ci_lane_contract.py`
  → `Ran 12 tests ... OK`.
- Negative controls (scratch copy of ci.yml): removing `test-seh-activation`
  from the make line → FAIL ("synthetic job no longer invokes
  test-seh-activation"); inserting unregistered `test-apple-identity` → FAIL
  ("ci.yml references undefined make targets: ['test-apple-identity']").
- Fresh synthetic-only scratch `/tmp/opencode/w25-ci-lanes/scratch-20261007T185117Z/`
  (ONLY Makefile + .github/ + tests/ + tools/ + runtime/ + platform/; no priv/,
  build/, assets/, metadata/, reference/, third_party/ — verified 0 hits):
  contract test → 12 OK. The CI commands need no private or game assets.
- Bounded live run of the exact new CI command, one compiler, unique outputs:
  `nice -n 10 make -k -j3 test-async-preflight test-seh-activation
  BUILD_DIR=build/w25-ci-lanes/focused-185040Z CC=gcc` → exit 0;
  `async_preflight_test: 320 checks, 0 failures` and
  `seh activation: PASS (CPU/registry identity, nested/recursive generations,
  child context, bounds, leave/invalidate, exhaustion; no transfer)` — both
  lanes PASS on the live tree despite post-w21-freeze drift in
  winshim.c/winshim.h/seh_activation.h.
- `python3 -c "import yaml;yaml.safe_load(open('.github/workflows/ci.yml'))"`
  → parses; jobs = guard, runtime-matrix, synthetic, test; synthetic steps =
  Fleet runner self-check, Synthetic Python suites, Synthetic C lanes.
- `make -n test-async-preflight test-seh-activation` → exactly the two
  owner-published recipes (async: test + winshim.c + address_space.c, -pthread;
  seh: test + seh_activation.c only).
- `nice -n 10 python3 tools/check_test_registration.py` → ci invocations now
  include test-async-preflight and test-seh-activation; both lane sources
  REGISTERED ci=yes; `RESULT 6 candidate(s), 0 gap(s)` unchanged.
- `nice -n 10 tools/check_all.sh --list` → exit 0 (the job's self-check step),
  all four lanes (normal + sanitize twins) attributed.
- `python3 tools/repo_guard.py tree` → `clean — no Blizzard binaries/assets
  tracked (0 violations)`.

## READY TO COMMIT

- `.github/workflows/ci.yml` — jobs.synthetic: new "Synthetic C lanes" step
  (make test-async-preflight test-seh-activation, tee build/ci/synthetic-c.log)
  + provenance/conventions comment. Inherited uncommitted changes preserved
  unchanged; no other job/step touched.
- `tests/astra_wave25/test_ci_lane_contract.py` — new, 12 cases, OK.
- `docs/fleet/status/w25-ci-lanes.md` — this file.
- `docs/fleet/outbox/w25-ci-lanes.md` — RE w21-aggregate [DONE] + TO
  w25-build-lanes coordination.

Verify commands:

- `PYTHONDONTWRITEBYTECODE=1 python3 tests/astra_wave25/test_ci_lane_contract.py`
  → 12 OK
- `git diff .github/workflows/ci.yml | grep "^+.*Synthetic C lanes"` → the
  added step (and `grep -cE '^-[^-]'` on the diff → 3, all inherited)
- `nice -n 10 make -k -j3 test-async-preflight test-seh-activation
  BUILD_DIR=build/w25-ci-lanes/verify-$$ CC=gcc; echo $?` → 320 checks /
  seh activation: PASS, exit 0 (use any unique BUILD_DIR)
- `python3 -c "import yaml;yaml.safe_load(open('.github/workflows/ci.yml'))" && echo YAML_OK`
- `nice -n 10 python3 tools/check_test_registration.py | head -1` → ci
  invocations include test-async-preflight test-seh-activation
- `python3 tools/repo_guard.py tree` → clean

Known limits: local validation only — no push, no GitHub Actions run triggered
or observed (no remote claims). Only gcc exercised the live lanes this round
(one compiler at a time per fleet rules; clang lanes are enforced by the
aggregate and the CI runtime-matrix uses both compilers for the shared cores).
The synthetic job's other steps (Python suites, self-check) were not re-run in
full — untouched inherited content, recipes verified by dry-run/parse. The
sanitize twins were not run here (deliberately not wired; aggregate-owned).
