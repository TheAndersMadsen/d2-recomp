# w24-test-catalogue status

Current task: done — the bounded curated registration audit is extended from
6 to **12 published focused tests** (save_itemdb integration, async_preflight,
async_source, seh_activation, seh_recovery, bundle_guard added to the six
inherited candidates), with direct-vs-runner-mediated evidence kinds and the
no-auto-completeness claim preserved. All green on the live tree; the audit
pinned 4 gaps at 18:50Z, and two of them (async_source, seh_recovery) were
registered by w21-aggregate while this audit was being finalized — verified
by re-running their new Makefile lanes. Remaining live gaps:
save_itemdb driver + test_d2s_bundle, routed to w21-aggregate in my outbox.

## FILES / READY TO COMMIT — exact list

- `tools/check_test_registration.py` — curated table 6 → 12 entries, each
  with owner-published provenance, a verbatim owner command and an
  `evidence` kind (`direct` / `runner-mediated`); MANUAL_ONLY rows render the
  evidence label; docstring documents the curated default scope and that a
  registered curated entry supersedes its fallback command. No detection
  logic changed.
- `tests/test_test_registration.py` — 20 checks (17 inherited + 3 new:
  default scope = curated table keys; registered curated entry withholds
  its fallback command; evidence-kind labeling), plus the live-table honesty
  guard extended to require provenance/command/evidence and to skip
  gitignored `build/` snapshot paths in command existence checks.
- `docs/fleet/TEST_REGISTRATION_GAPS.md` — rewritten audit at the pinned
  snapshot (Makefile `4e8ddc96…`, host.mk `8e7030eb…`, ci.yml
  `1d545a4a…`): 12 candidates, 8 REGISTERED (all ci=yes), 4 MANUAL_ONLY with
  re-verified commands; mid-audit w21-aggregate ci.yml landing documented;
  refresh of the heuristic scan appendix (128 candidates / 41 gaps frozen).
- `docs/fleet/status/w24-test-catalogue.md` — this file.
- `docs/fleet/outbox/w24-test-catalogue.md` — registration-gap routing to
  w21-aggregate.

No Makefile/CI/aggregate edits; no git writes, installs, delegation or
schedules; no shared outputs (private run dirs under
`build/w24-test-catalogue/`); game bytes and decompiled code untouched.

## Last verified results (exact commands + key output)

```sh
nice -n 10 python3 tests/test_test_registration.py
  # Ran 20 tests in 1.156s — OK
python3 tools/check_test_registration.py
  # pinned 18:50Z snapshot: RESULT 12 candidate(s), 4 gap(s); exit 2
  # (4 MANUAL_ONLY: save_itemdb_verify.py, async_source_test.c,
  # seh_recovery_test.c, test_d2s_bundle.py; the other 8 REGISTERED, all ci=yes)
  # live tree at 18:54Z, after w21-aggregate's Makefile landing:
  # RESULT 12 candidate(s), 2 gap(s) — async_source/seh_recovery REGISTERED
python3 tools/check_test_registration.py --scan
  # RESULT 128 candidate(s), 41 gap(s); heuristic label; exit 2
nice -n 10 make test-async-preflight test-seh-activation \
  BUILD_DIR=build/w24-test-catalogue/regcheck-fwesV0/bld
  # async_preflight_test: 320 checks, 0 failures (normal + ASan/UBSan)
  # seh activation: PASS (normal + ASan/UBSan)
nice -n 10 make test-async-source test-seh-recovery \
  BUILD_DIR=build/w24-test-catalogue/regcheck-mcvcA3/bld
  # async_source_test: 522 checks, 0 failures (normal + ASan/UBSan)
  # seh recovery callbacks + boundaries: PASS (normal + ASan/UBSan)
python3 tests/astra_wave20/save_itemdb_verify.py
  # VERIFY: PASS (unit 119 / integration 139 / sanitize 139 / baseline 199)
nice -n 10 python3 tests/test_d2s_bundle.py
  # Ran 29 tests … OK
```

Plus direct one-compiler (gcc) audit reductions of the two unregistered C
fixtures' owner-published recipes: `async_source_test: 522 checks,
0 failures` (`regcheck-EflzXB`); seh recovery callbacks + boundaries PASS on
a frozen snapshot copy (`regcheck-oZW5PV`). Frozen audit outputs and input
hashes: `build/w24-test-catalogue/audit-9Hr25v/`.

Key findings: w21-aggregate is actively closing the audit's findings — it
landed a ci.yml `Synthetic C lanes` step mid-audit
(`test-async-preflight test-seh-activation`, moving both to ci=yes) and then
registered the two wave-22 C fixtures in the Makefile
(`test-async-source{,-sanitize}`, `test-seh-recovery{,-sanitize}`) with the
owners' exact published link sets; all four new lanes re-ran green here.
The two new lanes are not yet referenced by ci.yml (REGISTERED, ci=no —
informational, build owner's call). The save_itemdb integration lane and
test_d2s_bundle remain manual-only; runner-mediated commands prove owner
evidence, never a registered lane.

## READY TO COMMIT

The five FILES above, verified by:

```sh
nice -n 10 python3 tests/test_test_registration.py     # 20 tests OK
python3 tools/check_test_registration.py               # 12 candidates; exit 2 (2 gaps live at 18:54Z)
python3 tools/repo_guard.py tree                       # clean, 0 violations
```

## Limits

- One sequential `nice -n 10` gcc budget for re-runs; Clang evidence stays
  the owners' frozen publications (not re-measured). The two heavy
  gitignored owner snapshot verifiers (`build/w22-*/verify.py`) were not
  replayed in full; curated commands quote them verbatim and label them
  runner-mediated.
- Snapshot pinned at 18:50Z on a moving tree (wave-24/25 fixtures appeared
  in `--scan` during the window); later classification requires a re-run.
- No boot-menu/hero/save execution beyond the audited suites; no
  world-frame, Apple-launch, multiplayer or guest-resume proof; no
  auto-completeness claim anywhere — an empty gap list would mean "no gap in
  the audited files among the curated candidates" only.
