# w22-ci-lanes — CI lane wiring (wave 22)

Updated: 2026-10-07T20:40Z

Current: mission complete. The exact briefed path `.github/workflows/ci.yml`
exists and is the only workflow in the repo (`ls .github/workflows/` →
`ci.yml`), so no path substitution was needed. The inherited (uncommitted,
pre-existing) `synthetic` job already implemented the synthetic CI lane —
I preserved it intact and added the four w18-build-registered standalone
Python suites to its existing make invocation, with the dependency/PATH
conventions documented in a job comment. No other job, matrix, or step was
changed; all inherited ci.yml dirt (bash defaults, nice/-k/-j3, tee'd logs,
artifact uploads, runtime sanitize step) preserved byte-for-byte.

## What was wired

`jobs.synthetic` step "Synthetic Python suites" now runs:

    nice -n 10 make -k -j3 test-net test-portability test-menu-native \
        test-save-header test-drlg-harness test-doc-links test-mapview

Rationale, verified against the tree:

- The four targets are registered standalone by w18-build (Makefile lines
  543-554, exact owner-published commands) and are aggregate lanes only:
  in neither `test:` (Makefile line 36) nor `RUNTIME_EXTRA_TARGETS`
  (Makefile line 74), so this job is their ONLY CI coverage. No double
  execution anywhere.
- `test-file-access` deliberately NOT added: it is in
  `RUNTIME_EXTRA_TARGETS`, so `make runtime` already runs it in the `test`
  and `runtime-matrix` jobs (w18-build registration). No duplication, per
  brief.
- Dependency/PATH conventions: recipes use `$(PYTHON)` (= `python3`;
  setup-python@v5 3.12 provides it on PATH on both runners);
  `PYTHONDONTWRITEBYTECODE=1` is set inside the Makefile recipe for
  test-drlg-harness; no compiler is invoked by these four targets; all four
  write unique per-run dirs under gitignored `build/`
  (`build/w15-save-fixture/run-<ts>-<pid>`, `build/w15-mapview/run-*`,
  tmpdirs elsewhere), so `-j3` concurrency is race-free.
- No private game asset requirement — proven by execution on a scratch tree
  containing ONLY `tests/` + `tools/` (no `priv/`, no `build/`): all four
  suites exit 0; save-header's three FleetHero-discovery tests skip cleanly
  (`OK (skipped=3)`), which is exactly the fresh-checkout condition.
  Grep evidence: the only `priv/` mention across the four suites is a
  string inside test_doc_links.py's own synthetic tmpdir fixture.

## w21-aggregate outbox (new lane registrations)

NOT FOUND in this worktree. Searched: no `w21-aggregate` status or outbox
file anywhere (`docs/fleet/status/`, `docs/fleet/outbox/`, root `outbox/`,
full-tree glob `**/*aggregate*` → 0 files). The root-level `outbox/`
contains only `w21-apple-resources.md` and `w21-table-provenance.md`
(neither registers lanes). Wave-21's aggregate owner per FLEET_WAVE21
(owns Makefile/check_all/host.mk/BUILD/FLEET_STATUS) left no outbox here,
so there were no additional lane registrations to wire. Requested from root
via outbox (outbox/w22-ci-lanes.md). If wave-21 registered new aggregate
lanes, they are not visible in this worktree's Makefile/check_all.sh beyond
w18-build's registrations.

Not done (per brief): no Makefile/check_all.sh edits, no remote CI claim
(no push, no run observed, nothing claimed about GitHub Actions results),
no git writes, no installations, no game bytes tracked anywhere
(`repo_guard tree` clean).

## Last verified results (all commands run in this worktree)

- `python3 -c "import yaml;yaml.safe_load(open('.github/workflows/ci.yml'))"`
  → parses OK (PyYAML 6.0.3, the existing local tool); jobs = guard,
  runtime-matrix, synthetic, test; synthetic run block shows all seven
  targets.
- `make -n test-save-header test-drlg-harness test-doc-links test-mapview`
  → exactly the four owner-published recipes.
- `nice -n 10 make -k -j3 test-save-header test-drlg-harness
  test-doc-links test-mapview` → exit 0; 16 / 9 / 27 / 25 tests OK
  (matches w18-build's published counts exactly).
- Fresh-checkout scratch tree (`/tmp/opencode/w22-ci-lanes/fresh-checkout-*`,
  tests/ + tools/ only, no priv/, no build/): all four suites exit 0;
  save-header `OK (skipped=3)`.
- `make -n` full synthetic line (7 targets) → expected recipes.
- `nice -n 10 tools/check_all.sh --list` → exit 0 (the job's self-check
  step works against the current Makefile).
- `python3 tools/repo_guard.py tree` → `clean — no Blizzard
  binaries/assets tracked (0 violations)`.

## READY TO COMMIT

- `.github/workflows/ci.yml` — synthetic job: four standalone Python lanes
  added to the existing make line + provenance/conventions comment. (File
  also carries inherited pre-existing uncommitted edits owned by root
  integration — preserved unchanged.)
- `docs/fleet/status/w22-ci-lanes.md` — this file.
- `outbox/w22-ci-lanes.md` — root addressee request re w21-aggregate outbox.

Verify commands:

- `python3 -c "import yaml;yaml.safe_load(open('.github/workflows/ci.yml'))" && echo YAML_OK`
- `git diff .github/workflows/ci.yml | grep "^+.*test-save-header"` → the
  added lane line
- `nice -n 10 make -k -j3 test-save-header test-drlg-harness test-doc-links test-mapview; echo $?` → 4 × OK, exit 0
- `python3 tools/repo_guard.py tree` → clean

Known limits: this is local validation only; no GitHub Actions run was
triggered or observed (no remote claims). The other synthetic-job targets
(test-net/test-portability/test-menu-native) were not re-run in full — they
are untouched inherited steps; their recipes dry-run clean.
