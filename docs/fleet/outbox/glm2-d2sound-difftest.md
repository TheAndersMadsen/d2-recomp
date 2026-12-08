# outbox — glm2-d2sound-difftest (wave 44, bench)

FILES:
- tests/glm_wave2/d2sound_difftest_test.py (owned, new; 19 fast tests:
  selection recipe on synthetic fixtures incl. the no-float extension
  of the ordinal strata AND the d2net complete-surface extension
  (ord_call takes the ENTIRE non-leaf ordinal pool) + the ord_leaf
  alias dedupe, real export-directory facts incl. image base
  0x6f9e0000 and the 71-slot/zero-named/70-unique-VA split, 1.14d
  provenance incl. a live patch.lst rescan via tools/intake.py, corpus
  artifacts with SKIP-not-fail, selection row/uniqueness shapes,
  prepared jsonl == selection, verdict table 82/3/1 at
  `--prefix 20001`, zero-unexplained-DIVERGED invariant (zero
  fail/flags/lift-trap/inconclusive at all) + the 4 named non-pass
  rows' seed pins, op coverage 38/38 over VERIFIED rows, rerun
  stability x2 (verdicts AND per-seed outcomes), probe budget
  stability with the same-seed-2 record pin, 2838 -> 2924 delta)
- docs/fleet/D2SOUND_MODULE_DIFFTEST.md (owned, new; exactly 70 lines)
- docs/fleet/status/glm2-d2sound-difftest.md (owned, new)
- this outbox
- untracked scratch under build/glm2-d2sound-difftest/ (regenerable; no
  game bytes tracked anywhere): sandbox reflink D2sound.dll (sha256
  `2c2625b5371f9f2c…` == priv, 90,168 B), patch_lst_scan.json,
  d2sound_census.json, select_d2sound.py + d2s1_*.txt strata +
  all_entries.txt + selection.json, provenance.json (incl. the 1.14d
  patch.lst scan + PE/census/selection/prepared/run facts), d2s1_pcode
  .json (filtered export, persistent project d2sound114b-b44), d2s1_
  meta.json, prepared d2sound/, d2s1-run{1,2,3}/ (runs), probe-seeds8/
  (4 rows x 8 seeds x prefix 40001), d2s1_tables.md (scale.py report
  roll-up), run{1,2,3}.log + census/pcode/meta export logs
- NO shared files touched: scale.py/run.py/compare.py/pcodelift.py/
  export_pcode.py all read-only this lane (harness regression stays
  green); one tool state across all runs — the frozen wave-44 state
  (run.py `20180a04…`, compare.py `bc4146d6…`, scale.py `3096995e…`,
  pcodelift.py `fc227259df26c768`, lifter/runtime `a1eff3f044d9`,
  export_pcode.py `a30aa813e49a5a88`)

VERIFY:
- python3 tests/glm_wave2/d2sound_difftest_test.py
  -> Ran 19 tests in 0.177s — OK
- python3 tools/recomp/difftest/test_difftest.py
  -> Ran 23 tests in 1.526s — OK (harness untouched)
- corpus (d2s1-run1, seeds 0-3, jobs 3, cache off, prefix 20001):
  | d2sound | 82 | 3 | 1 | 86 |
  VERIFIED-IDENTICAL 82 (95.3%) / UNTRIAGED-LIVENESS 3 / RECORD-ARTIFACT
  1 / DIVERGED 0 / UNSUPPORTED-OPS 0 / INCONCLUSIVE 0; per stratum
  ord_leaf 15/15, ord_call 39/39 — the ENTIRE eligible export surface
  (all 54 census-backed no-float export VAs) verified in one lane —,
  small 11/12, medium 11/12, nonleaf 6/8; mean pass coverage 68.5%
  (33 rows at 100%); op-type coverage 100% (38/38 distinct ops in
  VERIFIED rows); 73/86 run a seed to function end
- rerun stability x2: d2s1-run2 + d2s1-run3 (fresh workdirs) == run1
  on all 86 verdicts AND per-seed outcomes
- the non-pass rows (all named): RECORD-ARTIFACT `0x6f9e3470` (nonleaf)
  seed 2 — lifted `sub` record AT its OWN entry UNSAT for its own
  CF/PF/SF/ZF images, stream identical (FLAG_POLICY.md class, the
  d2win `0x6f90c380` shape; seeds 0/1/3 pass). UNTRIAGED-LIVENESS
  budget-edge dead-flag rows: `_memset 0x6f9e8560` (small; seeds 0/3),
  `_strncpy 0x6f9eb530` (medium; seeds 1/3), `0x6f9ecaca` (nonleaf;
  seed 0) — the SAME static-CRT budget-edge pair D2Win and Fog saw,
  third module wide; static-CRT `_strrchr`/`_strlen`/`_strchr`/
  `_strncmp` all verified
- probe (probe-seeds8, 32 seed pairs at --seeds 8 --prefix 40001):
  zero fail/flags/lift-trap seeds anywhere — no seed exits its class
  at doubled budget; `0x6f9e3470`'s record seed is the SAME seed 2 at
  both budgets (producer == its own entry); `0x6f9eb530` gains seed 5
  and `0x6f9e8560` gains seeds 4+7, all inside the same UL class
- delta vs the canonical combined corpus (CANONICAL_CORPUS_REPORT.md
  25-family table landed at 2678 + the landed post-canonical fog-w1
  96 + d2client-widen2 64 = 2838 combined before — exactly the
  refreshed canonical_report.json's `canonical_2838` pin on disk):
  +86 -> **2924 combined after** (2789 V / 47 VD / 55 UL / 29 RA /
  2 D classified / 2 INC / 0 UNSUP). D2sound module corpus 0 -> 86;
  the d2gfx/d2ddraw/d2glide/bnclient lanes were in flight and are NOT
  folded
- 1.14d provenance: priv/game/1.14d MANIFEST has no D2sound.dll;
  patch.lst scan (tools/intake.py parser): D2Patch_114d.exe 1153 lines
  + LODPatch_114d.exe 215 lines, 0 bad, 0 D2sound targets — the
  sandbox's 1.14b D2sound.dll IS the D2sound.dll a 1.14d install runs
  (the base-install carryover finding: storm, d2game, d2common,
  d2win, d2client, d2cmp, d2net, d2gdi, fog, now D2sound)
- export-table facts, documented: D2sound is the smallest
  ordinal-bearing family so far — 71 export slots (ord base 10000),
  zero empty, ZERO named exports, ALL 71 into .text (RVA window
  0x1000..0xd080), 70 unique code VAs (1 alias row); 7 census-missing
  ordinals (10017/10029/10031/10034/10064/10067/10068, the storm
  ord-561 class); 10 float-hinted ordinal rows held out of every
  stratum; zero thunks/computed-jumps/over-400 among the ordinals;
  zero BRANCHIND in the whole prepared corpus
- make poc test -> exit 0; make test -> exit 0; make runtime -> exit 0
  (no C touched); python3 tools/repo_guard.py tree -> clean

STATUS: done. Evidence bar met with honest numbers: 86 new D2sound rows
(>= 40 required), 5 frozen strata covering the module's entire eligible
export surface, verdict table above, delta table vs the canonical 2678
plus the landed post-canonical families to the 2838 on-disk pin, rerun
stable x2, ZERO unexplained DIVERGED (zero fail/flags/lift-trap/
inconclusive anywhere; the 4 non-pass rows carry named sites + classes
+ the doubled-budget probe). D2sound functions did NOT resist the
harness: 95.3% verified — the highest first-stratum rate of any module
family (d2win 94.3%, fog 86.5%, d2cmp 85.1%) — and the entire 54-VA
export surface verified. The mission's provenance-first question —
which D2sound.dll bytes a 1.14d install loads — is answered by
evidence: no MANIFEST row, zero patch.lst targets, base-install 1.14b
PC-100x bytes, sha256-pinned.

PROPOSALS:
1. difftest-lane successors: the untouched D2sound surface is the 10
   float-hinted ordinal rows (0x6f9e24d0/0x6f9e3bb0/0x6f9e4110/
   0x6f9e4200/0x6f9e43d0/0x6f9e4470/0x6f9e47d0/0x6f9e4fe0/0x6f9e5060/
   0x6f9e5200 — an explicit fp80 float stratum per the
   d2common-widen2 recipe), the 7 census-missing ordinals (Ghidra
   re-creation recipe exists), and the 109-row non-leaf census pool
   beyond the 8 picks. The select_d2sound.py + frozen census reuse
   needs no new tooling; this module is small enough for w2 to be a
   one-session lane.
2. lifter owners (pcodelift.py): D2sound adds one more "UNSAT `sub`
   record at its OWN entry" specimen (0x6f9e3470 seed 2, stable across
   budgets) to the cross-module stale-record class (storm ord 492/494,
   d2common 0x6fdc8ed0/0x6fd6a210, d2win 0x6f90c380, fog
   0x6ff62b60/0x6ff71880). No comparator change made by this lane.
3. canonical roll-up: the next canonical refresh should fold
   d2sound-w1 (+ any of d2gfx/d2ddraw/d2glide/bnclient that land) —
   this lane's delta table already carries the exact rows to add
   (2924 = 2838+86), and the refreshed canonical_report.json on disk
   (27 families / 2838) is the correct base, one refresh ahead of the
   CANONICAL_CORPUS_REPORT.md doc text (refresh-3's doc prose was not
   landed at this lane's write time).

NEXT: with D2sound landed, twelve PEs carry a differential stratum; the
remaining un-probed PC-100x families are D2Lang, D2Launch, D2Multi,
D2Glide (in flight), D2DDraw (in flight), D2Direct3D, D2MCPClient and
Bnclient (in flight). Strongest follow-ons: (a) canonical refresh
folding this lane + the in-flight module lanes (data only, fast);
(b) `d2sound-widen2` per PROPOSALS 1 (float stratum + census-missing
ordinals + the census pool) — the module is small enough to close its
entire census in one successor lane.

---

# outbox r2 — verification pass (relaunched bench instance, 2026-10-09)

This instance re-queued onto an ALREADY-LANDED lane (d2sound-w1 folded
in the canonical table, successor d2sound-widen2 landed+closed). Per
fleet duplicate-instance precedent: verification pass, stand down, no
rewrites. All checks re-run first-hand, independent of the landed lane's
logs:

- python3 tests/glm_wave2/d2sound_difftest_test.py
  -> Ran 19 tests in 0.179s — OK
- sha256 sandbox == priv == 2c2625b5371f9f2c… (90,168 B); 1.14d
  MANIFEST has no D2sound.dll row; LIVE intake.py patch.lst rescan:
  classic 1153 lines / 0 bad / 0 d2sound targets, LoD 215 / 0 / 0
- d2s1-run{1,2,3}/report.json re-diffed fresh: 86 rows each, prefix
  20001, seeds 4, verdicts pass 82 / untriaged-liveness 3 /
  record-artifact 1; non-pass rows exactly 0x6f9e3470 / 0x6f9e8560 /
  0x6f9eb530 / 0x6f9ecaca; verdict+per-seed snapshots run1==run2==run3
  (stable x2 confirmed)
- probe-seeds8: 4 rows x 8 seeds = 32 pairs, prefix 40001, zero
  fail/flags/lift-trap outcomes; RA row seeds {0,1,3}=pass, 2=record-
  artifact, why = UNSAT `sub` record AT its own entry (CF/PF/SF/ZF)
- make poc test runtime -> exit 0 (fresh run); python3
  tools/repo_guard.py tree -> clean
- delta status: the family sits folded in the CURRENT canonical
  denominator (3760 rows / 40 families / 21 PEs) at its landed 86
  (82 V / 3 UL / 1 RA / 0 D); the at-the-time 2838 -> 2924 delta in
  the sections above was the landing-time snapshot

STATUS (r2): verification pass — landed evidence confirmed complete,
stable, and gate-green; nothing to add, no files beyond this status/
outbox appendix touched. Lane remains closed (family CLOSED by
d2sound-widen2: 258 rows total across w1+widen2).
