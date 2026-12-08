# Test registration census — read-only audit (w37-registration-census)

Audit time: **2026-10-07T20:37z** (live shared worktree; peers edit
concurrently — classifications are pinned to the SHA256 snapshot below, not
to "the tree forever"). Third revision of the bounded curated audit
(w16-test-registration → w24-test-catalogue → this), taken **after** the
completed wave-31 media lanes and wave-36 cine-frame lanes landed in the
Makefile (build-rules owner w36-build-frame-lanes).

Audited registration sources (textual, read-only; never edited by this
audit):

| File | SHA256 at census time |
|---|---|
| `Makefile` | `a551843e1fefbb02fdadc857b9703404b55affe0995e0496b7e1b88fe2dbd21c` |
| `platform/host/host.mk` | `8e7030eb73e7d1b00a1fbee663f622ca06d86ce9f85010d9232dbd981a43cfc6` |
| `.github/workflows/ci.yml` | `33e78da78f7df0f7f068abf932aaef405ba01d3b29e8fb25920f4c3549336226` |
| `tools/check_test_registration.py` (this revision) | `e1708c68a7e85804af2360b0321e0f4b935adad3fa6e4b9b758afd62e4035486` |

Candidate inputs frozen in
`build/w37-registration-census/audit-lawesR/inputs.sha256` (final snapshot;
the earlier `audit-4AR3ga` pins the pre-wiring ci.yml). Tool: the
curated table grows **12 → 16 entries**; tests are `tests/astra_wave37/
test_registration_census.py` (new, 7 checks) beside the untouched
`tests/test_test_registration.py` (20 checks, still green).

## Result at snapshot: 16 curated candidates — 12 registered (all CI-covered), 4 documented manual-only gaps

`python3 tools/check_test_registration.py` → `RESULT 16 candidate(s),
4 gap(s)`, exit 2. Exit 2 is the audit working as designed: the four
manual-only suites are **actual registration gaps**, reported with their
owner-published commands — not faked to a pass, and not forced to a
failure. CI wiring for registered lanes is informational only
(`ci_covered` flag); registration decisions belong to the build owner.

### The existing twelve remain explained (REGISTERED, ci=yes)

Unchanged invariants from the w24 revision, re-verified against the
refactored Makefile (group targets now recurse with `make -k`; the audit
attributes through the sub-make/artifact graph exactly as before):

| candidate | registering lanes |
|---|---|
| `tests/astra_wave15/memory_access_test.c` | `make runtime` member `test-memory-access{,-sanitize}` |
| `tests/astra_wave15/save_header_test.py` | `test-save-header` |
| `tests/astra_wave19/async_preflight_test.c` | `test-async-preflight{,-sanitize}` |
| `tests/astra_wave20/save_itemdb_verify.py` | `test-save-itemdb` |
| `tests/astra_wave20/seh_activation_test.c` | `test-seh-activation{,-sanitize}` |
| `tests/astra_wave22/async_source_test.c` | `test-async-source{,-sanitize}` |
| `tests/astra_wave22/seh_recovery_test.c` | `test-seh-recovery{,-sanitize}` |
| `tests/drlg_harness_test.py` | `test-drlg-harness` |
| `tests/test_d2s_bundle.py` | `test-d2s-bundle` |
| `tests/test_doc_links.py` | `test-doc-links` |
| `tests/test_mapview.py` | `test-mapview` |
| `tests/test_third_party.py` | `make test` member |

Their curated fallback commands are **withheld** by the tool while
REGISTERED (landing a registration supersedes the manual entry), so the
table's growth adds no stale manual claims for these.

### Completed media / new-frame lanes pinned (not curated — already registered)

The wave-36 frame lanes land the wave-28/29 fixtures with their exact
frozen link sets. The census pins them to their phony pairs so any lane or
link-set drift is a visible diff (`tests/astra_wave37/
test_registration_census.py::test_frame_lane_fixtures_pinned_to_their_lanes`):

| fixture | lanes at snapshot | ci |
|---|---|---|
| `tests/astra_wave28/cine_frame_copy_test.c` | `test-cine-frame-copy{,-sanitize}` | yes |
| `tests/astra_wave29/cine_frame_session_test.c` | `test-cine-frame-session{,-sanitize}` | yes |

`ci=yes` is the final-snapshot state: w38-frame-ci wired both lanes into
ci.yml's `Synthetic C lanes` step **during this census window** (the
earlier `audit-4AR3ga` snapshot still reads `ci=no`; the census test caught
the flip and was re-pinned deliberately). Registration/wiring decisions
remain the build owners' — the census records facts and re-pins on change.

### Four new curated entries — documented owner, expected manual status

Stable, ready, authored regressions that no audited file registers. Each
entry carries owner-published provenance plus the owner's exact command and
an evidence kind; each command was re-run by this audit (one sequential
`nice -n 10` compiler budget, outputs under unique per-run dirs):

1. **`tests/astra_wave21/public_header_verify.py`** — public header
   checker; owner w36-headers-cine (successor of w31-headers-next,
   originally w21-header-check). `direct`. Command
   `python3 tests/astra_wave21/public_header_verify.py`. Verified this
   audit: all ten modules (through `cine_decoder_bridge`) PASS, C++ link
   PASS(run) on g++ and clang++, `frozen source drift: none`,
   `overall: PASS`, exit 0.
2. **`tests/astra_wave32/test_cine_metadata_callers.py`** — cine-caller
   census self-test; owner w32-cine-callers. `direct`. Command
   `nice -n 10 python3 tests/astra_wave32/test_cine_metadata_callers.py`.
   Verified this audit: 10/11 cases green; the real-tree-agreement case
   **currently fails on three peer-owned in-flight files** (see Drift
   below) — reported, not papered over.
3. **`tests/astra_wave33/apple_geometry_order_test.py`** — apple geometry
   publication order; owner w33-apple-geometry. `direct`. Command
   `python3 tests/astra_wave33/apple_geometry_order_test.py`. Verified
   this audit: exit 0 (`apple_input_wiring_test: 108 checks, 0 failures`,
   gcc + clang lanes; it also reports peers' unrelated header edits as
   `live input drift` — informational, by design).
4. **`tests/astra_wave35/thread_membership_test.c`** — thread membership
   standalone; owner w35-thread-membership. `runner-mediated`: the curated
   command is the owner's frozen-snapshot replay
   `bash build/w35-thread-membership/final-tuhnxd9_/verify.sh` (gitignored
   private snapshot; the wave-36 Makefile header keeps this work out of
   every link set by owner decision). This audit additionally re-ran a
   direct one-compiler reduction of the owner's published link set against
   the live tree (gcc lane, `build/w37-registration-census/tmreg-nWpLdH`):
   all four modes PASS (`return/exit/cleanup/close`, 64 admission races).

MANUAL_ONLY rows keep `ci=no` and never count as covered anywhere — the
tool echoes the command only while the file is unregistered, and a future
lane from the build owner supersedes each entry automatically.

### Drift observed during the audit window (peer-owned files; reported, not edited)

Two peers changed audited registration state while this census ran; both
were caught by re-running the tool/census test, never assumed:

- w38-frame-ci wired `test-cine-frame-copy`/`test-cine-frame-session` into
  ci.yml (frame lanes `ci=no` → `ci=yes`; census test re-pinned, new
  snapshot `audit-lawesR`).
- `tools/check_cine_metadata_callers.py` exits FAIL (5 errors) on the live
tree because three in-flight owner files reference `d2r_cine_bink_metadata`
outside its bounded manifest: `tests/astra_wave37/cine_playback_provider_test.c`
(w37-cine-provider, positional `{0}` + unregistered reference),
`tests/astra_wave34/cine_playback_binding_test.c` (same two errors), and
`tests/astra_wave21/public_header_verify.py` (one unregistered reference —
the wave-36 public-header extension). The census test `test_cine_metadata_callers.py`
therefore shows 10/11 (synthetic drift negatives all green; only the
real-tree case trips). Routed as non-blocking FYIs in
`outbox/w37-registration-census.md`; their owners decide allowlist/census
updates. This is exactly the honest-gap behavior the census must keep: no
magic pass.

### Synthetic semantics proven (missing target / wrong link set)

Small fixture trees (never the live tree) prove the census detects both
regressions with the checker's **existing** semantics — no tool changes
were needed:

- Positive: a candidate listed in a link-set `VAR :=` and built by an
  `$(BUILD_DIR)/name:` artifact rule with a phony lane classifies
  REGISTERED with exactly that phony target.
- **Missing target**: deleting the phony lane (artifact rule left behind)
  flips the candidate to UNREGISTERED — an `$(VAR)`-form artifact rule
  registers nothing on its own; the file must be reachable from a runnable
  phony target (probed before relying on it: `ARTIFACT_RE` flattens only
  `${VAR}` forms, so `$(VAR)/name` artifacts carry no attribution without
  a referencing lane).
- **Wrong link set**: dropping the candidate from the link-set variable
  (lane kept) flips it to UNREGISTERED.

All three live in `tests/astra_wave37/test_registration_census.py`
(`SyntheticDrift`), beside the live-tree pins (`LiveTreeCensus`).

## Honest limits

- Detection is textual over exactly the three audited files; runner-script
  registration, generated rules, and anything outside them is invisible.
  The default scope is the curated table — a bounded hand-picked census,
  never a tree-wide completeness claim. `--scan` remains a labeled triage
  aid; no all-repo heuristic graveyard was added.
- One-compiler budget (gcc) for the new candidates' re-runs; owner-published
  clang/clang-san evidence is cited, not re-measured. The w35 snapshot
  verifier was not replayed in full; the direct gcc lane above is this
  audit's live-tree evidence.
- Snapshot pinned at 20:37z on a shared dirty tree (Makefile/ci.yml are
  actively owned by w36-build-frame-lanes). Any later classification must
  re-run the tool and the census test, not quote this doc.
- No Makefile/CI edit, no git writes, no behavioural/boot/parity claim.
  Registration here is build wiring, not a statement that any manual suite
  is "covered".

## Verification (all run by this audit; outputs above are verbatim)

```sh
nice -n 10 python3 tools/check_test_registration.py   # RESULT 16 candidate(s), 4 gap(s); exit 2
python3 tests/astra_wave37/test_registration_census.py  # Ran 7 tests — OK
python3 tests/test_test_registration.py                 # Ran 20 tests — OK
python3 tests/astra_wave21/public_header_verify.py      # overall: PASS, exit 0 (10 modules)
nice -n 10 python3 tests/astra_wave32/test_cine_metadata_callers.py  # 10/11 (peer-file drift, see above)
python3 tests/astra_wave33/apple_geometry_order_test.py  # exit 0, 108 checks
# thread-membership gcc lane → build/w37-registration-census/tmreg-nWpLdH: 4 modes PASS
python3 tools/repo_guard.py tree                        # clean
```
