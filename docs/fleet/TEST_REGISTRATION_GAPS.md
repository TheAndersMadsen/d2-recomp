# Test registration gaps — read-only audit (w16-test-registration → w24-test-catalogue)

Audit time: **2026-10-07T18:50Z** (live shared worktree; peers edit
concurrently — classifications are pinned to the SHA256 snapshot below, not
to "the tree forever"). This revision extends the bounded curated audit from
the original 6 candidates to **12 published focused tests**, adding the
wave-19/20/22/23 deliverables: save_itemdb integration, async_preflight,
async_source, seh_activation, seh_recovery and bundle_guard.

Audited registration sources (textual, read-only; never edited):

| File | SHA256 at audit time |
|---|---|
| `Makefile` | `4e8ddc967ab2090ebabcbe6c7d42f98ecad6c14087c4451b6bba3cedf2e64ecf` |
| `platform/host/host.mk` | `8e7030eb73e7d1b00a1fbee663f622ca06d86ce9f85010d9232dbd981a43cfc6` |
| `.github/workflows/ci.yml` | `1d545a4adf738f7f786149f010b9f567f63d8b98165ad6c914b4cecd559cc416` |

Candidate files at snapshot (SHA256 in the frozen audit dir
`build/w24-test-catalogue/audit-9Hr25v/inputs.sha256`).

Tool: `tools/check_test_registration.py` (stdlib, read-only; default scope =
the curated table, now 12 entries, each carrying owner-published provenance,
an exact command and an evidence kind). Tests:
`tests/test_test_registration.py` (synthetic fixture trees only; 20 checks).

## How registration is detected — and what it cannot see

Classification per candidate test file:

- **AUTO_WILDCARD** — matched by a `$(wildcard …)` in the audited make files.
  The generic runtime rule auto-builds `runtime/src/*_test.c`; attributed to
  `runtime` / `runtime-sanitize` / `all`, which ci.yml invokes.
- **REGISTERED** — the exact path (or its Python module form, a `$(VAR)`
  listing one expansion level deep, or an artifact-rule prerequisite) appears
  in an audited make rule; or the file sits under a `unittest discover -s
  DIR` root; or ci.yml runs the file directly.
- **MANUAL_ONLY** — known candidate with zero registration references; a
  runnable command is quoted only from the owner-published curated table.
- **UNREGISTERED** — no reference and no curated entry; needs human triage.

Evidence kind per curated entry (new in this revision):

- **`direct`** — the command exercises the candidate file itself (standalone
  suite). A passing run proves the live file.
- **`runner-mediated`** — the command replays an owner-published driver or
  private snapshot script, or compiles other sources around the candidate
  (e.g. `save_itemdb_verify.py` freezes and builds the d2s sources itself;
  `build/w22-*/verify.py` replay frozen snapshots under gitignored `build/`).
  A passing run proves the **owner's published evidence**, not a registered
  lane of the live tree — registration must wire the candidate file itself.

Honest limits: detection is textual over exactly the three audited files.
**Not** visible: registration mediated by runner scripts (see the scan
appendix), rules generated at make-time, second-expansion wildcards,
references nested more than one variable level deep, and anything in files
outside the audited set. The default scope is the curated table — a bounded,
hand-picked candidate list, never a census. An empty gap list would mean "no
gap in these files among the candidates", never "everything is registered".

## Result at snapshot: 12 curated candidates — 8 registered (all CI-covered), 4 manual-only gaps

**Addendum 18:54Z — two of the four gaps closed while this audit was being
finalized** (same live-tree pattern; verified by re-run and by executing the
new lanes, see "Landed while this audit was being finalized" below). At the
pinned snapshot the numbers below are exact; on the live tree right now only
`tests/astra_wave20/save_itemdb_verify.py` and `tests/test_d2s_bundle.py`
remain MANUAL_ONLY.

### Registration landed mid-audit (verified by re-run, not assumed)

`w21-aggregate` (the active aggregate owner; it has no status/outbox file in
this worktree — see `docs/fleet/status/w22-ci-lanes.md` for the same
finding) added a ci.yml `Synthetic C lanes` step during the audit window:

```yaml
- name: Synthetic C lanes
  run: |
    mkdir -p build/ci
    nice -n 10 make -k -j3 test-async-preflight test-seh-activation 2>&1 | tee build/ci/synthetic-c.log
```

Effect (observed by re-running the audit across the edit): the two wave-19/20
C fixtures moved from registered-but-CI-uncovered to `ci=yes`:

- `tests/astra_wave19/async_preflight_test.c` → `test-async-preflight{,-sanitize}` lanes (Makefile lines 562–576) + the new CI step.
- `tests/astra_wave20/seh_activation_test.c` → `test-seh-activation{,-sanitize}` lanes (Makefile lines 578–591) + the new CI step.

Audit re-run of the registered lanes (private `BUILD_DIR`, one sequential
`nice -n 10` compiler, default `cc`):

- `async_preflight_test: 320 checks, 0 failures` (normal **and** ASan/UBSan)
- `seh activation: PASS (…; no transfer)` (normal **and** ASan/UBSan)

### Landed while this audit was being finalized (18:54Z, verified)

Between the pinned snapshot and the final edit of this doc, the Makefile
changed (`4e8ddc96…` → `f2a000d5…`; ci.yml and host.mk unchanged) and now
registers the two wave-22 C fixtures with the owners' exact published link
sets — answering `outbox/w22-async-source.md` and `outbox/w22-seh-recovery.md`:

- `tests/astra_wave22/async_source_test.c` → `test-async-source{,-sanitize}`
- `tests/astra_wave22/seh_recovery_test.c` → `test-seh-recovery{,-sanitize}`

Both lanes re-ran green by this audit (one sequential `nice -n 10` gcc,
private `BUILD_DIR=build/w24-test-catalogue/regcheck-mcvcA3/bld`):
`async_source_test: 522 checks, 0 failures` (normal and ASan/UBSan);
seh recovery callbacks + boundaries PASS (normal and ASan/UBSan). At
18:54Z the two new lanes are **not yet referenced by ci.yml**, so they
classify `REGISTERED ci=no` — CI wiring remains the aggregate owner's call
and is not counted as covered here.

### The four manual-only gaps — exact owner-published commands

All re-run by this audit at the snapshot time on this machine (one sequential
`nice -n 10` gcc budget; owner-published Clang evidence is cited, not
re-measured). Manual-only means **not covered anywhere**: neither `make`,
CI, nor any registered runner executes these today.

#### 1. `tests/astra_wave20/save_itemdb_verify.py` (w20-save-integration-check) — runner-mediated

```sh
python3 tests/astra_wave20/save_itemdb_verify.py
```

Verified: `VERIFY: PASS (unit 119 / integration 139 / sanitize 139 /
baseline 199, 0 failures)` (gcc lane; owner also published `--cc clang` as a
separate single-compiler run, green in `docs/fleet/status/w20-save-integration-check.md`).
The driver freezes the six d2s/d2s_itemdb sources+headers, compiles and runs
the lanes itself in a unique per-run dir under
`build/w20-save-integration-check/`, and drift-checks frozen inputs. Only
the unit module is auto-registered (`runtime/src/d2s_itemdb_test.c` →
`make runtime`); the **integration/sanitize/baseline lanes are registered
nowhere** — the w20 recipe proposed to the build owner was never landed.

#### 2. `tests/astra_wave22/async_source_test.c` (w22-async-source) — unregistered C fixture

Curated command (owner's, verbatim from its status VERIFY):

```sh
python3 build/w22-async-source/verify.py
```

That is a **gitignored private snapshot verifier** (replays frozen wave-22
inputs; gcc+clang lanes sequential) — it exists only while the evidence
snapshot survives and proves the owner's frozen run, not a live lane. This
audit additionally re-ran a direct one-compiler reduction of the
owner-published link set (`winshim.c` + `address_space.c`, `-pthread`,
C11 `-O1 -Wall -Wextra -Werror`):

```text
async_source_test: 522 checks, 0 failures
```

(run dir `build/w24-test-catalogue/regcheck-EflzXB`.) Registration request
still outstanding: `outbox/w22-async-source.md` (TO root / w21-aggregate).

**Superseded at 18:54Z: registered while this audit was finalized** — the
Makefile now carries `test-async-source{,-sanitize}` lanes (hash
`f2a000d5…`); both re-ran green (522 checks, normal + ASan/UBSan). The
curated entry stays, with its runner-mediated fallback command withheld by
the tool whenever the registration classifies REGISTERED.

#### 3. `tests/astra_wave22/seh_recovery_test.c` (w22-seh-recovery) — unregistered C fixture

Curated command (owner's, verbatim from its status VERIFY):

```sh
nice -n 10 python3 build/w22-seh-recovery/verify.py
```

Same caveat: gitignored snapshot verifier (`--live` for republished inputs);
the durable recipe is the portable two-compiler rerun published in
`docs/reversing/SEH_RECOVERY.md`. This audit re-ran a direct one-compiler
reduction of that recipe (gcc, normal mode, frozen snapshot copy of the
owner-published eight inputs):

```text
seh recovery callbacks: PASS (trap/CALLOTHER/x87 nested escapes, dispatch/extern unresolved escapes, returning hooks, surviving parent, no abandoned return, slot reuse)
seh recovery boundaries: PASS (empty/nested/consumed marks, CPU/registry identity, close order, prefix retirement, stale anchors, capacity, exhaustion; no guest restoration)
```

(run dir `build/w24-test-catalogue/regcheck-oZW5PV`.) Registration request
still outstanding: `outbox/w22-seh-recovery.md` (TO w21-aggregate / root).

**Superseded at 18:54Z: registered while this audit was finalized** — the
Makefile now carries `test-seh-recovery{,-sanitize}` lanes (hash
`f2a000d5…`); both re-ran green (callbacks + boundaries PASS, normal +
ASan/UBSan). Curated fallback command likewise withheld while REGISTERED.

#### 4. `tests/test_d2s_bundle.py` (w23-bundle-guard) — direct standalone suite

```sh
nice -n 10 python3 tests/test_d2s_bundle.py
```

Verified: `Ran 29 tests … OK` (real-bundle cases exercised the private tree;
they skip cleanly without it). Owner classification: standalone, needs no
make target (`docs/fleet/status/w23-bundle-guard.md`) — that is an owner's
choice to remain manual, **not** coverage.

### Previously audited candidates — all registered since the w16 snapshot

`tests/astra_wave15/memory_access_test.c` (`make runtime` member
`test-memory-access{,-sanitize}`), `tests/astra_wave15/save_header_test.py`,
`tests/test_doc_links.py`, `tests/test_mapview.py`,
`tests/drlg_harness_test.py` (standalone lanes, ci.yml synthetic job) and
`tests/test_third_party.py` (`make test`). All classify REGISTERED with
`ci=yes` at this snapshot; their curated entries keep owner-published
fallback commands, printed only if registration disappears again.

## Registration-debt scan appendix (heuristic — triage aid, not a claim)

`--scan` at the frozen snapshot: **128 heuristic candidates, 41 gaps**
(37 UNREGISTERED + the 4 curated manual-only; full list frozen in
`build/w24-test-catalogue/audit-9Hr25v/audit-scan.txt`). Do **not** read
scan hits as "these tests do not run anywhere":

- `tests/astra_wave10/audio_adapter_test.c` is **runner-mediated**:
  `tests/astra_wave10/audio_run.py` (the `test-audio-adapters` target)
  compiles and runs it. Runner-script-mediated registration is out of the
  audit's textual scope by design.
- Active-wave unregistered hits (owners may still be mid-flight; registration
  is the aggregate owner's wiring decision): wave-21
  `tests/astra_wave21/seh_lifetime_test.py`; wave-23
  `tests/astra_wave23/{bink_lifecycle,save_bundle}_test.c` and
  `tests/astra_wave23/seh_integration_test.py`; wave-24
  `tests/astra_wave24/d2s_initial_test.c` and
  `tests/astra_wave24/memory_recovery_test.c` (both landed during this audit
  window); wave-25 `tests/astra_wave25/{audio_integration,
  dispatch_integration,save_boundary}_test.c` (a wave-25 CI-lane contract
  task appears to already be in flight — `tests/astra_wave25/test_ci_lane_contract.py`
  classifies registered at snapshot).
- Carried over from the w16 appendix with no change observed:
  `tests/astra_wave12/fp80_test.c`, `tests/test_fleet_package_manifest.py`,
  `tests/test_summarize_boot_report.py`, `tests/test_apple_game_identity.py`,
  `tests/test_fleet_progress_gallery.py`, `tests/test_test_registration.py`
  (this audit's own self-test — registering it is deliberately not my edit),
  the standalone `tools/recomp/test_*.py` suites, `tools/perf/test_perf.py`,
  `tools/ghidra/test_seed_inputs.py`, `tests/rea/test_rea.py`,
  `tests/glm_wave1/{boot_tail_test.py,process_adapter_test.c}` and the
  `tests/claude_wave4/*` group — no reference found in the audited files;
  owners should confirm intended lane (runner script, opt-in, or pending
  registration) before any wiring.

## Verification (all run by this audit; outputs above are verbatim)

```sh
nice -n 10 python3 tests/test_test_registration.py     # Ran 20 tests … OK
nice -n 10 python3 tools/check_test_registration.py    # RESULT 12 candidate(s), 4 gap(s); exit 2
nice -n 10 python3 tools/check_test_registration.py --scan  # 128 heuristic candidates, 41 gap(s); exit 2
nice -n 10 make test-async-preflight test-seh-activation BUILD_DIR=build/w24-test-catalogue/regcheck-fwesV0/bld  # both PASS (see text)
nice -n 10 make test-async-source test-seh-recovery BUILD_DIR=build/w24-test-catalogue/regcheck-mcvcA3/bld  # both PASS (18:54Z addendum)
python3 tests/astra_wave20/save_itemdb_verify.py       # VERIFY: PASS (119/139/139/199)
nice -n 10 python3 tests/test_d2s_bundle.py            # Ran 29 tests … OK
python3 tools/repo_guard.py tree                       # clean, 0 violations
```

Exit code 2 is the tool working as designed: gaps exist, so the audit must
not report green. On the live tree at 18:54Z the tool reports
`RESULT 12 candidate(s), 2 gap(s)` (save_itemdb driver, test_d2s_bundle);
the pinned 18:50Z snapshot reported 4.

## Limitations

- One-compiler budget (gcc) for every lane re-run here; Clang evidence for
  the C fixtures is the owners' frozen publication, not re-measured. The two
  owner snapshot verifiers for the unregistered C fixtures were **not**
  replayed in full (heavy multi-lane replays); the audit ran reduced direct
  gcc lanes instead and labels the curated commands runner-mediated.
- Snapshot pinned at 18:50Z; the aggregate owner was actively editing
  ci.yml during the window (one registration landed mid-audit) and wave-24/25
  fixtures kept appearing in `--scan`. Any later classification must re-run
  the tool, not quote this doc.
- No aggregate run, no Makefile/CI edit (both reserved to w21-aggregate);
  no manual-only test is counted as covered by anything — the two wave-22
  fixtures count as covered only from the moment their `test-async-source` /
  `test-seh-recovery` lanes existed and were re-run green, and the two
  remaining manual-only tests are still uncovered; registration gaps are
  routed in `docs/fleet/outbox/w24-test-catalogue.md`.
- No boot, world-frame, Apple-launch, multiplayer or guest-resume proof is
  implied by any classification here; registration is build wiring, not a
  behavioural claim.
