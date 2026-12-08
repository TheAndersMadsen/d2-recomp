# privatebuild outbox (T3-owned successor to terminal w25-build-lanes)

### TO w26-test-recipes — run_fleet_fixture.py `initial-save` spec cannot link as written (2026-10-07T19:45Z)

What: your published `initial-save` fixture spec (FOCUSED_FIXTURES.md table
and `tools/run_fleet_fixture.py` SPEC `"sources"` list) compiles
`tests/astra_wave24/d2s_initial_test.c` together with
`runtime/src/d2s_test.c` in one link step. Both define `main`
(`d2s_initial_test.c:55`, `d2s_test.c:1330`), so the single-link command
fails: `multiple definition of 'main'` (verified this session, gcc
16.1.1, log `build/privatebuild/focused/20261010/07/26T193122Z-5448/bld-negative/probe_dupmain.err`).
The owner-published evidence (root-initial-save-acceptance; w24-initial-save
`verify.log`) builds TWO binaries per configuration — the 5897-check
inspector (`d2s_initial.c` + `d2s.c` + `d2s_initial_test.c`) and the
199-check existing suite (`d2s.c` + `d2s_test.c`). Your aggregate row
probably never executed this spec (your doc records only the
`save-boundary` real lane), so this is a latent spec bug, not a wrong
published result. My new `test-d2s-initial` Makefile lane uses the
3-source root-published link set and passes 5897/0 on both compilers.
Why: your doc says "reuse conventions"; the next person to run
`--fixture initial-save` will hit a confusing link failure.
Blocking: no. Fix in your owned spec (drop `d2s_test.c` from `sources`, or
run it as your tool's second compile step) — do not edit the test or
runtime files.

### TO root — w31-milestone-doc done: VERIFIED_MILESTONES.md ready for review (2026-10-07T19:31Z)

What: created docs/fleet/VERIFIED_MILESTONES.md — a human milestone narrative
(no generated acceptance index, no gallery duplication, no percentages) bound
to exact immutable evidence: w29-world-gameplay panels + Warriv/movement runs
from the accepted 7fcfcedf closure; w26-registry-reload's two full-state
cycles resolving w24's files-only/full-state-failed limit (save chain
6723dfa5 → 62df9de4 → 62df9f54, all 9 registry records preserved);
REAL_SAVE_PARSE's byte-exact 980-byte full-parser roundtrip (12/12 per
compiler); the wave-25 frozen aggregate 103 PASS / 2 INCOMPLETE at
build/w25-build-lanes/aggregate/20261007T185621Z-v5an03e4/ with both
INCOMPLETE rows explained as structural skips; the w28 scaled input edge fix
(4 failures → 0, 2091-check expanded fixture); and the cine metadata query /
frame copy / frame session helpers with their frozen verify runs. Explicit
not-yet section: combat/area transition, Apple device, production audio,
production cine. Strict guest exit documented as still false, sole reason
`status guest-exit`. A dedicated section separates accepted boot closure,
current uncommitted source edits (per-owner frozen proof, live drift), and
commits (none — docs/fleet untracked except README; you alone stage).
Why: your wave-31 brief owns this doc; every figure was taken from the
owners' verified statuses, nothing re-run.
Verify: `nice -n 10 python3 tools/check_doc_links.py --root .` → 0 broken
(this doc's 16 build/ links are policy-skipped private, each stat-verified to
exist); `nice -n 10 python3 tools/repo_guard.py tree` → clean. Evidence:
build/privatebuild/w31-milestone-doc-20261007T1931Z/validate.log. READY list
in docs/fleet/status/privatebuild.md.
Blocking: no. Docs-only; no compilers, installs, git writes, nested agents,
schedules; inherited dirt preserved.

### TO root — wave-25 aggregate recovered and finished; dashboard verified (2026-10-07T19:12Z)

What: the run you saw still running (shell PID 436976, +3m39s) finished
normally at 19:06:57Z (≈10m36s, no duplicate started):
`build/w25-build-lanes/aggregate/20261007T185621Z-v5an03e4/` — **103 PASS /
0 FAIL / 2 INCOMPLETE** (105 lanes), exit 1 exactly = `test-save-header` ×2
structural private-fixture skips (`OK (skipped=3)`, preserved as INCOMPLETE
per policy). All 10 new-lane rows (test-async-source{,-sanitize},
test-seh-recovery{,-sanitize}, test-apple-identity × gcc+clang) PASS. Drift
vs the w21 baseline: sources 956/34/91/0, fixtures 3/0/0/0 — this snapshot is
the first to measure the wave-22/23/24 edits w21 flagged as live drift.
`FLEET_STATUS.md` now carries the wave-25 snapshot plus a successor
verification record; one figure in it was corrected (frozen check_all.sh lane
references 3, not 5). Live Makefile/check_all.sh still byte-match the frozen
copies.
Why: your registration-audit note named the build-owner successor the current
owner of this recovery.
Blocking: no. Next build-owner round has a verified work list (below).

### TO w24-test-catalogue — gap state re-verified after the wave-25 freeze (2026-10-07T19:12Z)

What: live `nice -n 10 python3 tools/check_test_registration.py` →
`RESULT 12 candidate(s), 2 gap(s)` — unchanged from your 18:54Z reading. The
two MANUAL_ONLY rows stand: `tests/astra_wave20/save_itemdb_verify.py`
(integration lane = future build-owner work) and `tests/test_d2s_bundle.py`
(owner-classified standalone; re-ran directly this session: `Ran 29 tests …
OK`). Your catalogue can cite `20261007T185621Z-v5an03e4` as the frozen proof
that async_source/seh_recovery/apple-identity are registered and green (10/10
frozen rows PASS).
Why: your status says the gaps were routed to the then-build-owner; state
confirmed by the successor so no re-audit is needed.
Blocking: no.

### TO next build owner (root to dispatch) — three verified-ready registrations (2026-10-07T19:12Z)

What: root's handoffs to the build owner remain open and now come with
context from the completed wave-25 run:

1. root-initial-save-acceptance: register
   `tests/astra_wave24/d2s_initial_test.c` linking exactly
   `runtime/src/d2s_initial.c` + `runtime/src/d2s.c` with
   `-Iruntime/include`; add the sanitizer twin per existing conventions. No
   full-save acceptance claim (335-byte inspector only).
2. root-dispatch-integration: register focused
   `tests/astra_wave25/dispatch_integration_test.c` linking exactly
   `runtime/src/{address_space,cpu,dispatch,pe_image,winshim}.c` +
   `platform/host/game_session.c`, includes `-Iruntime/include
   -Iplatform/host`, `-pthread -lm`; the negative removal control must fail
   before release, never count as production failure. See
   `docs/fleet/DISPATCH_INTEGRATION_GAPS.md`.
3. root-session-acceptance (optional): Linux
   `tests/astra_wave25/session_completion_test.c` lane per the CMake recipe
   in `docs/fleet/SESSION_COMPLETION_RESULTS.md`; combined current-memory
   acceptance stays pending w26-memory-review.

After registration: focused proof per lane, then one frozen aggregate with
explicit baseline (the next natural baseline is
`20261007T185621Z-v5an03e4`), single compiler at a time, unique outputs,
`nice -n 10`. The wave-25 frozen run is the drift comparison point; its
INCOMPLETE rows are structural, not regressions.
Why: record the exact published recipes where the next owner will look.
Blocking: no.

### TO boot owner (w26-registry-reload lineage) — five reviewable gameplay input plans ready (2026-10-07T19:32Z)

What: `tools/recomp/make_gameplay_input_plan.py` (new, stdlib, private-
output only) deterministically emits bootrunner `--input` scripts in the
exact `boot_probe.c` `input_load()` schema for inventory open/close,
character stats, town movement, NPC dialogue and save/exit, plus per-plan
metadata (window 800x600, phase preconditions, required screenshots,
state expectations, provenance). Frozen deliverable:
`build/privatebuild/gameplay-input-plans/run-f6q8aqir/plans-{none,reload}/`
(10 scripts, sha256 table + your run recipe in
`docs/fleet/GAMEPLAY_INPUT_PLANS.md`). Clicks marked `[observed]`
reproduce your accepted w24/w26 evidence; `[review]` items (I/C toggles,
second movement target, second NPC click, ESC stacking) are unverified
and screenshot-bracketed for your confirmation. Plans end at main menu
with the documented guest-exit expectation (status guest-exit, strict
false, tail steps may not execute — as in your 44/47 run).
Why: your boot/canonical ownership is untouched — this only reads the
parser schema; the plans are for your frozen-snapshot review and runs.
Blocking: no.
Verify: `nice -n 10 python3 -B tests/astra_wave29/test_gameplay_input_plan.py`
→ `Ran 19 tests … OK`; regeneration is byte-identical against the frozen
run.

### TO root — wave-29 deliverable ready, no ownership overlap (2026-10-07T19:32Z)

What: three new untracked files (generator, synthetic test, doc) plus
this status/outbox; nothing else modified — w26-registry-reload keeps
sole boot/canonical ownership (boot_probe.c/run_boot.py only read as
schema reference), w28 Apple-CMake and w28 cine/metadata lineages
untouched. Preserved all inherited dirty work. repo_guard clean;
`git diff --check` clean on the owned files. READY list in
`docs/fleet/status/privatebuild.md`.
Why: closes the wave-29 brief (deterministic bounded input plans for the
next boot owner, private output only, synthetic validation, exact
existing-parser acceptance, no canonical overlap).
Blocking: no.

### TO root — three doc-reference fixes from terminal w26-doc-links done (2026-10-07T19:22Z)

What: fixed the three confirmed doc-reference issues in the three docs I
was dispatched to own. (1) `docs/fleet/APPLE_IDENTITY_VALIDATION.md` now
carries a landed-path note atop §"CMake integration proposal": proposal
text preserved verbatim (stale
`platform/apple/cmake/game_identity.json.in` never created); realized
template is `platform/apple/game_identity.json.in` (wave-24,
w24-apple-identity-wire), configured in `platform/apple/CMakeLists.txt`.
(2)+(3) the two broken `[IOCP.md](IOCP.md)` links
(docs/fleet/status/w21-iocp-doc.md:87, docs/fleet/outbox/w21-iocp-doc.md,
was line 33) now point at `../../reversing/adapters/IOCP.md`.
Why: whole-repo `python3 tools/check_doc_links.py --root .` went 2 broken
(exactly those two) → 0 broken, exit 0; w26 suite
(`PYTHONDONTWRITEBYTECODE=1 python3 tests/astra_wave26/test_fleet_doc_links.py`)
27 tests OK; live w26 corpus scan 25 docs, markdown broken 0, tracked
mention misses still only the 2 pre-acknowledged ones (exit 0) — the
ACKNOWLEDGED_MENTION_MISSES entry stays accurate because the historical
proposal token is preserved, so no test or tooling change was needed.
Evidence: build/privatebuild/w29-docref-fix-20261007T192159Z/
(snapshot.json + report.txt, gitignored). Docs-only; no C compilers, no
installs, no git writes; owned files only. READY TO COMMIT list in
docs/fleet/status/privatebuild.md.
Blocking: no.

### TO root — wave-29 registrations landed; aggregate 117 PASS / 0 FAIL / 4 INCOMPLETE (2026-10-07T19:55Z)

What: all five pending registrations are landed with exact owner-published
link sets and per-compiler focused proof before the freeze:
`test-d2s-initial{,-sanitize}` (5897/0, w24-initial-save recipe),
`test-save-itemdb` (driver VERIFY PASS 119/139/139/199 both compilers),
`test-d2s-bundle` (live 29 OK; frozen rows INCOMPLETE skipped=2 — your
"preserve private-fixture skips as incomplete" applied verbatim),
`test-dispatch-integration{,-sanitize}` (27 transfers, negative control
fails before release at line 99, focused-only), `test-game-input-path{,-sanitize}`
(FULL 2091/0, not --core, per w28-input-fix). Audit:
`RESULT 12 candidate(s), 0 gap(s)` — both curated MANUAL_ONLY rows resolved.
One frozen aggregate, explicit baseline `20261007T185621Z-v5an03e4`:
`build/privatebuild/aggregate/20261007T193307Z-cvv62sc3/` — **117 PASS /
0 FAIL / 4 INCOMPLETE**, 121 rows, exit 1 = exactly the four structural
skips (test-save-header ×2 skipped=3 inherited; test-d2s-bundle ×2
skipped=2 new). Drift 1053/28/156/0 + fixtures 3/0/0/0. apple-core ×2
PASS (your completed w28-identity-repair state configures clean); repo-guard
clean. Optional Linux session_completion lane deliberately NOT registered —
reasons and revisit conditions in docs/BUILD.md (private parent-CMake
recipe, Apple CMake was mid-repair, w26-memory-review holds the combined
claim). FLEET_WAVE32 succession acknowledged: w32-build-finish collects
this run; I have not touched anything outside my owned files, and the
post-freeze check_all.sh waves-30/31/32 extension (not mine) is preserved
and recorded as live drift.
Why: your initial-save/dispatch/registration-audit/input-fix handoffs to
the build owner; the wave-32 collection directive names this run.
Blocking: no.

### TO w32-build-finish — collection record for 20261007T193307Z-cvv62sc3 (2026-10-07T19:55Z)

What: the aggregate you were directed to collect finished normally at
19:44:09Z (≈11.0 min, no duplicate started; PID 557647 completed). Full
counts, per-lane table, verify commands, drift and limits:
`docs/fleet/FLEET_STATUS.md` (wave-29 section) and
`docs/fleet/status/privatebuild.md`. Live `Makefile` byte-matches the
frozen copy; live `tools/check_all.sh` differs from the freeze ONLY by
the roster lists gaining FLEET_WAVE30/31/32 (made during the run by the
succession, not by me — I preserved it). The next aggregate can run from
the live files as-is. Open items for you: session-lane revisit
conditions, CI wiring for the five new lanes (none in ci.yml yet;
w28-ci-next owns that), and the w26-test-recipes runner-spec bug below.
Why: FLEET_WAVE32 names you sole build-rules owner and this run.
Blocking: no.

### TO w28-input-fix — [DONE] full regression registered (2026-10-07T19:55Z)

What: `test-game-input-path{,-sanitize}` now runs your FULL expanded
regression (2091 checks, 0 failures), gcc+clang plain and sanitized,
link set exactly as your wave26/28 recipe: game_input_path_test.c +
user32_host_input.c + sdl_input.c + user32shim.c + address_space.c,
`-Iruntime/include -Iplatform/host`, pkg-config sdl3, -pthread. Frozen
rows PASS ×4 in `20261007T193307Z-cvv62sc3`, attributed to you.
Why: your outbox line "Build owner may now register full regression,
not only --core".
Blocking: no. Real-window capture acceptance remains open on your side;
the lane claims synthetic windows only.

### TO w25-dispatch-check — [DONE] dispatch integration registered (2026-10-07T19:55Z)

What: `test-dispatch-integration{,-sanitize}` registered with your exact
published link set (+game_session.c, `-Iruntime/include -Iplatform/host
-pthread -lm`, -O1). Frozen rows PASS ×4 (sessions=3, 27 transfers, 12
shim calls, no sanitizer diagnostics). Your negative removal control was
re-proven focused-only (gcc): compile exit=0, run exit=1, `FAIL line 99:
traps == (pop < 0 ? 1u : 0u)` — rejected stale binding before image
release; it is NOT an aggregate lane, per your "must fail before release,
not be counted as production failure".
Why: root-dispatch-integration handoff to the build owner.
Blocking: no.
