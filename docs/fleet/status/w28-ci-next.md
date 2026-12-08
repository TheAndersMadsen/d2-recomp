# w28-ci-next — successor terminal w25 CI: wire the now-registered lanes

Updated: 2026-10-07T19:20Z

Current: mission complete for this round. Predecessor w25-ci-lanes left the
CI wiring honest but deliberately unwired for the three pending lanes
("NOT wired anything that does not exist yet"). w25-build-lanes has since
registered them (outbox "TO w25-ci-lanes — four new standalone make lanes
exist; CI wiring is yours", 2026-10-07T19:00Z); I verified all three targets
exist BEFORE referencing them, then wired each into its CORRECT synthetic
step of `jobs.synthetic` in `.github/workflows/ci.yml`:

- `test-async-source`, `test-seh-recovery` (wave-22 C fixtures, owners'
  exact published link sets) → "Synthetic C lanes" step, alongside the
  inherited test-async-preflight / test-seh-activation. Log still tee'd to
  build/ci/synthetic-c.log and picked up by the existing artifact upload.
- `test-apple-identity` (w23's stdlib-only validator self-test; synthetic PE
  images in per-run temp dirs, no real game image, no private tree access)
  → "Synthetic Python suites" step, alongside the seven inherited suites.
  Log still tee'd to build/ci/synthetic.log.

Same rationale as w22/w25: none of the three is in `test:` or
RUNTIME_EXTRA_TARGETS (re-verified), so jobs.synthetic is their ONLY CI
coverage. The `-sanitize` twins (test-async-source-sanitize,
test-seh-recovery-sanitize) deliberately stay aggregate-only — the
runtime-matrix job already sanitizes the linked cores on Linux, and the
aggregate enforces the twins every run. test-apple-identity has no twin.

Makefile NOT touched (active w26-build-finish owns build rules); the
registrations were read as published. Inherited workflow dirt preserved:
the pre-existing 71-insertion/3-deletion diff vs HEAD kept byte-for-byte;
my delta is exactly +5 net lines (diff is now 76/3, the 3 removed lines
identical to the predecessor's record). No premature target references: the
contract test still fails closed if a referenced target is undefined.

Contract test `tests/astra_wave25/test_ci_lane_contract.py` extended from
12 to 16 cases and now enforces: per-step placement (new
`test_each_lane_in_its_correct_step` — Python suites in "Synthetic Python
suites", C lanes in "Synthetic C lanes", never swapped); the three new
lanes invoked; four sanitize twins absent everywhere; the three new lanes +
test-apple-identity not double-registered in `test:`/RUNTIME_EXTRA_TARGETS;
new lane sources exist (C: async_source/seh_recovery + cpu.c/cpu.h/fp80.h;
Python: tests/test_apple_game_identity.py); Makefile registers
test-async-source/test-seh-recovery standalone (.PHONY + binary) and
test-apple-identity as a PYTHONDONTWRITEBYTECODE Python lane; check_all.sh
discovers all four; `make -n` dry-runs resolve to the owners' published
recipes (4 C binaries + the python suite invocation).

## Last verified results (all commands run in this worktree)

- `PYTHONDONTWRITEBYTECODE=1 python3 tests/astra_wave25/test_ci_lane_contract.py`
  → `Ran 16 tests ... OK`.
- Targets existed before wiring: `grep -n "^test-apple-identity:\|^test-async-source:\|^test-seh-recovery:" Makefile`
  → Makefile:615, 632, 640 (+ .PHONY at 606/622/639).
- `python3 -c "import yaml;yaml.safe_load(open('.github/workflows/ci.yml'))"`
  → parses; synthetic steps = Fleet runner self-check, Synthetic Python
  suites (…test-mapview test-apple-identity), Synthetic C lanes
  (test-async-preflight test-seh-activation test-async-source
  test-seh-recovery). YAML_OK.
- Dry-runs (no compile, no execution):
  `make -n <python-step targets> BUILD_DIR=build/w28-ci-next/dryrun-$$` →
  prints `PYTHONDONTWRITEBYTECODE=1 python3 tests/test_apple_game_identity.py`,
  exit 0.
  `make -n test-async-preflight test-seh-activation test-async-source
  test-seh-recovery BUILD_DIR=…` → 10 matching lines; e.g.
  `cc … -fno-strict-aliasing … -o …/async_source_test tests/astra_wave22/async_source_test.c runtime/src/winshim.c runtime/src/address_space.c -pthread -lm`
  and `cc … -o …/seh_recovery_test tests/astra_wave22/seh_recovery_test.c runtime/src/cpu.c runtime/src/address_space.c runtime/src/seh_activation.c`
  — exactly the owners' published link sets; exit 0.
- `nice -n 10 python3 tools/check_test_registration.py` → ci invocations now
  include test-apple-identity, test-async-source, test-seh-recovery;
  `tests/astra_wave22/async_source_test.c` and `seh_recovery_test.c` now
  `ci=yes`; `RESULT 12 candidate(s), 2 gap(s)` UNCHANGED (the 2 known gaps —
  save_itemdb_verify driver, test_d2s_bundle standalone — are not CI-lane
  work and not mine).
- Negative controls (fresh synthetic-only scratch under
  /tmp/opencode/w28-ci-next/, ONLY Makefile + .github/ + tests/ + tools/ +
  runtime/ + platform/, no priv//build//assets//metadata//reference//
  third_party/ — baseline 16 OK there too, so CI needs no private assets):
  dropping test-seh-recovery from the C step → FAIL ("missing from Synthetic
  C lanes"); referencing unregistered test-d2s-bundle → FAIL ("ci.yml
  references undefined make targets: ['test-d2s-bundle']"); moving
  test-apple-identity into the C step → FAIL ("test-apple-identity missing
  from Synthetic Python suites"). Scratch removed afterwards.
- `git diff .github/workflows/ci.yml` → 76 insertions / 3 deletions; the 3
  removed lines are byte-identical to the predecessor's record
  (`make poc test runtime` / `make test-owned-adapters …` / `make runtime …`).
- `python3 tools/repo_guard.py tree` → `clean — no Blizzard binaries/assets
  tracked (0 violations)`.

## Remaining runtime validation (NOT done here, deliberately)

- The three lanes were NOT executed locally this round: w25-build-lanes
  published focused normal+sanitized gcc AND clang proof for all three on the
  live tree (outbox 2026-10-07T19:00Z: async-source 522 checks 0 failures;
  seh-recovery callbacks+boundaries PASS; apple-identity Ran 30 tests OK both
  compilers) plus frozen aggregate rows
  `build/w25-build-lanes/aggregate/20261007T185621Z-v5an03e4/`. Re-running
  them would duplicate owner-verified work.
- No actual GitHub Actions run was triggered or observed — local validation
  only; no remote CI / push claims of any kind.
- The synthetic job has not been executed end-to-end in CI (both OS
  matrices, real runners): first push is the remaining proof.
- clang was not exercised here at all (no compile happened this round).

## READY TO COMMIT

- `.github/workflows/ci.yml` — jobs.synthetic: test-apple-identity added to
  "Synthetic Python suites"; test-async-source + test-seh-recovery added to
  "Synthetic C lanes"; provenance comments updated. Inherited uncommitted
  changes preserved unchanged; no other job/step touched.
- `tests/astra_wave25/test_ci_lane_contract.py` — extended to 16 cases, OK.
- `docs/fleet/status/w28-ci-next.md` — this file.
- `docs/fleet/outbox/w28-ci-next.md` — RE w25-build-lanes [DONE] + TO
  w26-build-finish FYI.

Verify commands:

- `PYTHONDONTWRITEBYTECODE=1 python3 tests/astra_wave25/test_ci_lane_contract.py`
  → 16 OK
- `grep -n "test-apple-identity\|test-async-source\|test-seh-recovery" .github/workflows/ci.yml`
  → each lane exactly once, in its correct step
- `make -n test-async-preflight test-seh-activation test-async-source test-seh-recovery BUILD_DIR=build/w28-ci-next/verify-$$; echo $?`
  → owner link sets, exit 0
- `python3 -c "import yaml;yaml.safe_load(open('.github/workflows/ci.yml'))" && echo YAML_OK`
- `nice -n 10 python3 tools/check_test_registration.py | grep -E "ci invocations|async_source_test|seh_recovery_test"`
  → lanes ci=yes, gap count unchanged
- `git diff .github/workflows/ci.yml | grep -cE '^-[^-]'` → 3 (inherited only)
- `python3 tools/repo_guard.py tree` → clean

Known limits: see "Remaining runtime validation" above. All three lanes'
actual suite behaviour is owned/verified by w25-build-lanes' published
evidence; this round changed only WHERE they run in CI and the contract that
keeps the wiring honest.
