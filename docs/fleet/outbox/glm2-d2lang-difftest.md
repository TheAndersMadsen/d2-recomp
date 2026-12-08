# outbox — glm2-d2lang-difftest (wave 44, bench, r3 relaunch)

FILES:
- docs/fleet/D2LANG_MODULE_DIFFTEST.md (owned; landed late-flush at 84
  lines by the r3 casualty, now tightened to the ≤70-line family
  convention — ALL facts preserved, plus the fresh x2 rerun evidence;
  16th family doc, siblings are 67-70)
- docs/fleet/status/glm2-d2lang-difftest.md (owned, new — was MISSING
  when the r3 core died mid-finalization)
- docs/fleet/outbox/glm2-d2lang-difftest.md (this file, new)
- tests/glm_wave2/d2lang_difftest_test.py — READ-ONLY this session
  (landed `4239d78` by the r3 core; verified 18/18, no edits needed)
- new untracked run evidence under build/glm2-d2lang-difftest/:
  d2l1-run4/, d2l1-run5/ (fresh default-policy reruns),
  d2l1-ver3/, d2l1-ver4/ (fresh verified-DEADFLAG reruns), run4.log,
  run5.log, ver3.log, ver4.log — the finalize gate's stability proof
- NO shared files touched: scale.py/run.py/compare.py/pcodelift.py/
  export_pcode.py read-only; tool state == the frozen wave-44 chain
  every family ran under (run logs pin pcodelift `fc227259…`, lifter
  hash `a1eff3f044d9`)

CONTEXT (honest completion story): the brief said r3 died "before
writing anything" — stale. The r3 core actually late-flushed
doc + test (root commit `4239d78`, roster line "LANDED (late flush)")
and left a complete 117 MB evidence tree, but died before writing
status/outbox — the d2win-widen2/d2cmp/d2xmusic mid-finalization
pattern. This relaunch (a) verified every landed claim against the
frozen artifacts, (b) added independent post-landing stability runs,
(c) completed the deliverable set. The landed doc's own honesty note
stands: the r2 scratch provenance.json on disk misparsed the 47 export
names as "49009".."50491" (mangled Unicode symbols, not ordinals);
the test pins the TRUE facts via its own stdlib PE walk, and selection
used only entry/insn/leaf facts, so the corpus is unaffected.

VERIFY:
- python3 tests/glm_wave2/d2lang_difftest_test.py
  -> Ran 18 tests in 11.975s — OK
- python3 tools/recomp/difftest/test_difftest.py
  -> Ran 23 tests in 1.677s — OK (harness untouched)
- sha256 pin (re-verified this session):
  d4fd2f9625bbaf746203ef98c5876c82802b0de861dc1ebdba4e887ad04c843c
  == priv/game/1.14b/PC-100x/D2Lang.dll == sandbox reflink
- provenance: priv/game/1.14d/MANIFEST.txt D2Lang rows = 0;
  patch.lst live rescan classic 1153 + LoD 215 lines, 0 bad, zero
  D2Lang targets (d2lang_targets: [] both installers)
- corpus (d2l1-run1, seeds 0-3, jobs 3, cache off, prefix 20001):
  VERIFIED-IDENTICAL 76 (96.2%) / UNTRIAGED-LIVENESS 1 (named) /
  RECORD-ARTIFACT 1 (named) / DIVERGED 1 (named, witnessed placement
  artifact) / unexplained DIVERGED 0 / UNSUPPORTED-OPS 0; per stratum
  ord_leaf 32/32, ord_call 15/15, nonleaf 8/8, small 11/12, medium
  10/12; mean pass coverage 67.9%; op coverage 38/38 distinct ops in
  VERIFIED rows; 64/79 run a seed to function end
- rerun stability — frozen: run2/run3 == run1, ver2 == ver1; THIS
  SESSION's fresh runs (exact recipe, new workdirs), snapshot =
  per-function (verdict + all seed outcomes):
    d2l1-run4 == run1: True (79 rows)     d2l1-run5 == run1: True
    d2l1-ver3 == ver1: True (79 rows)     d2l1-ver4 == ver1: True
  i.e. x2 both policies, independently reproduced post-landing
- make poc test runtime -> exit 0 (1m38s; 56 PASS lines, zero fails)
- python3 tools/repo_guard.py tree -> clean, 0 violations
- delta: 2838 canonical + 401 post-canonical = 3239 -> **3318** (+79:
  76 V / 1 UL / 1 RA / 1 D-named) = 3152 V / 47 VD / 78 UL / 35 RA /
  4 D (all named-classified) / 2 INC / 0 UO — 35 families / 18 PEs

STATUS: done. 79 new rows (>= 40 bar), verdict table complete, zero
unexplained DIVERGED, delta vs the combined corpus recorded, rerun
stable x2 on both policies (fresh, this session). Full deliverable set
now on disk: doc (70 lines) + test (18/18) + status + outbox. Honest
notes: (1) the r2 scratch provenance.json export-name misparse is
documented in-doc and test-override-pinned by the independent PE walk;
(2) d2launch-w1 (41 rows) remains unfolded — that lane is still
partial, not this lane's gap; (3) isolated bodies under the harness
stub policy; first stratum of a 237-function module.

PROPOSALS:
1. canonical-corpus-report owner (when d2launch lands): fold d2lang-w1
   79 + d2launch-w1 41 into the next canonical refresh — this lane's
   delta arithmetic (3239 -> 3318) is the pin.
2. FLAG_POLICY/deadflag lane successors: D2Lang adds one more
   witnessed placement-artifact case (`_strncpy` seed 3, PF at the
   20001 boundary, pass-deadflag at 40001) to the budget-edge
   placement-artifact class — worth a line in DEADFLAG/FLAG_POLICY
   tables by their owners.
3. fleet roster: the "died before writing anything" assumption in
   relaunch briefs cost this lane a redundant relaunch — a quick
   `ls docs/fleet/status/<lane>.md docs/fleet/outbox/<lane>.md` +
   `git log --oneline -3` gate before relaunching casualties would
   catch the late-flush-then-die pattern (root workflow, not mine).

NEXT: d2launch-difftest finalize (status/outbox missing, same pattern
as this lane was) is the cheapest corpus completion (41 rows pending
fold); after that, D2Lang non-leaf census pool (237 − 79 selected − 14
thunks − 3 float) is the widen2 stratum if the family appetite
continues.
