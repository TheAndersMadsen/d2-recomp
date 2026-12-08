# W73 registration parity — re-pin the w66 focused gate to the W70 runner
# convention

2026-10-08 — w73-registration-parity. Bounded follow-up to W70 build
metadata, serving the proposal in
`docs/fleet/outbox/w70-build-metadata.md`. Text/probe only: no compilers, no
fixture/matrix executions, no boots, no CI or Makefile edits, no git writes,
no nested agents, no schedules. Only the owned files at the bottom were
written; all other modified files in the shared worktree belong to
concurrent agents (W70 metadata changes are still uncommitted — not mine).

Read docs/FLEET.md, docs/fleet/README.md, docs/fleet/W70_BUILD_METADATA.md,
docs/fleet/outbox/w70-build-metadata.md, and the current worktree diff
(`tools/check_all.sh`, `tests/astra_wave37/test_registration_census.py`).

## 1. The pre-adoption pin, reproduced

W70 landed the runner change w66 itself had proposed: the two accepted
wave-62 lanes joined `single_pass` and gained `representatives` entries in
`tools/check_all.sh`. The w66 gate still pinned the pre-adoption state and
failed at exactly the documented assertion, with every other check green:

```text
$ nice -n 10 python3 -B tests/glm_wave66/registration_test.py
  ... accepted-bytes, invoke/failure/dry-run probes, census, wiring: exit 0
AssertionError: test-primary-host        (line 212: assert target not in runner)
LIVE_DRIFT=[]
```

## 2. The new runner-parity check (owned file only)

`tests/glm_wave66/registration_test.py` (module docstring bullet added; the
parity block replaced in place). All other checks preserved byte-for-byte:
exact rule text, probe invoke/failure/dry-run, accepted-byte seals,
census + census-default, ordinary `make test` wiring. The block now
positively verifies the W70 convention:

- Frozen text: the runner's single-pass skip rule is present verbatim
  (`pass_targets = targets if index == 0 else [t for t in targets if t not
  in single_pass]`), and the snapshot copy of `tools/check_all.sh` is
  byte-identical to the live file at probe time (mid-run drift cannot fake
  the probe).
- `--list` on the frozen runner copy (read-only; the runner exits before it
  snapshots anything): both lanes are still auto-discovered default targets,
  and the `External/data-dependent opt-ins:` line does not name them.
- The runner's own parser, executed: the embedded Python prefix (pure
  parsing — sets, defaults, roster ownership, `representatives`; nothing
  copied, nothing built; run dirs under this task's private build
  directory, stdout captured to `runner-probe.log`) is exec'd against the
  live root and the resulting namespace asserts: both lanes are members of
  `single_pass`; neither appears in `external` or `covered` (the `covered`
  set includes the Makefile `RUNTIME_EXTRA_TARGETS` expansion); both are in
  `defaults`; and each lane's `representatives` entry maps to exactly its
  authored fixture source (`tests/astra_wave62/primary_host_test.c`,
  `tests/astra_wave62/resource_transfer_test.c`).
- Internal matrices execute once: the runner's default two CC passes are
  simulated using its own `targets`/`single_pass` values and the verbatim
  rule above — each lane is scheduled exactly once per default run (first
  CC pass, labelled gcc). Combined with the already-asserted exact recipe
  body (`$(PYTHON) -B <recipe>`, CC deliberately ignored, Makefile wave-66
  block), the lane's internal gcc+clang+ASan/UBSan matrix therefore runs
  once, inside that single invocation. No matrix is executed here — the
  accepted-matrix evidence stays with w63/w65 and the orchestrator.

Deliberately not pinned: the row owner each `representatives` entry
resolves to. Per W70 it resolves through the roster of the fixture source
(today `orchestrator/unassigned`, because `wave_files` stops at
FLEET_WAVE42) and upgrades automatically when a roster claims
`tests/astra_wave62/` — pinning it would make the gate fight that upgrade.

## Verification (exact commands + real output)

```text
$ python3 -m py_compile tests/glm_wave66/registration_test.py  -> OK
$ nice -n 10 python3 -B tests/glm_wave66/registration_test.py
ACCEPTED tests/astra_wave62/primary_host_test.c == 5e26aa0 bytes == sealed sha256
ACCEPTED tests/astra_wave62/resource_transfer_test.c == 119e6cc bytes == sealed sha256
test-primary-host-invoke: exit 0 ... -failure: exit 2 ... -dry-run: exit 0
test-apple-resource-transfer-invoke: exit 0 ... -failure: exit 2 ... -dry-run: exit 0
census: exit 0
census-default: exit 2   (expected: 18 candidates, 3 known MANUAL_ONLY gaps)
CENSUS_DEFAULT candidates=18 gaps=3 ['tests/astra_wave21/public_header_verify.py',
  'tests/astra_wave33/apple_geometry_order_test.py',
  'tests/astra_wave35/thread_membership_test.c']
ordinary-test-wiring: exit 0
runner-list: exit 0
RUNNER_PARITY ['test-apple-resource-transfer', 'test-primary-host']: single_pass
  + representatives(fixture source), not external/covered, in --list defaults,
  scheduled exactly once per default run
LIVE_DRIFT=[]
INPUTS_SHA256=d0e4638d8124ad149a779b890b54c02cad355c472795797bdeedd8b1ce4a2cf5
RESULT_SHA256=faa0dada5b75f5daf51812c3eb57eb6af21e69a1ddfde5a09fc4bba9089dccf7
PASS focused registration
(run: build/w66-focused-registration/verify-up1r_wou; runner-list.log holds the
full --list output with both lanes among the defaults; runner-probe.log holds
the probe's RUN line)

$ nice -n 10 python3 -B tests/test_test_registration.py -> Ran 20 tests in 1.125s OK
$ nice -n 10 python3 -B tests/astra_wave37/test_registration_census.py
  -> Ran 9 tests in 0.383s OK
$ nice -n 10 python3 -B tests/astra_wave61/registration_test.py
  -> PASS focused registration (LIVE_DRIFT=[])
$ nice -n 10 python3 -B tests/astra_wave25/test_ci_lane_contract.py
  -> Ran 16 tests in 0.040s OK
$ nice -n 10 python3 -B tests/astra_wave35/test_ci_media_lanes.py
  -> Ran 28 tests in 0.116s OK
$ python3 tools/check_doc_links.py
  -> check_doc_links: clean — no broken repository links (0 broken)
$ python3 tools/repo_guard.py tree
  -> repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

## Non-claims

No aggregate pass is claimed or implied: only the listed text/probe checks
ran. The two lanes' real compiler/sanitizer matrices were NOT executed
(accepted-matrix evidence stays with w63/w65 + the orchestrator);
`make poc test runtime` was not run (compilers out of scope); runtime-
sanitize, boots, game assets and Apple activation untouched. W70's files
were not edited (their commit is root's call; this gate now passes against
them uncommitted, LIVE_DRIFT=[]).

## FILES (this task)

- `tests/glm_wave66/registration_test.py` — docstring bullet + runner-parity
  block re-pin (positive W70 convention verification)
- `docs/fleet/W73_REGISTRATION_PARITY.md` — this document
- `docs/fleet/status/w73-registration-parity.md`,
  `docs/fleet/outbox/w73-registration-parity.md`
- `build/w73-registration-parity/` + per-run dirs under
  `build/w66-focused-registration/verify-*` — evidence (gitignored)
