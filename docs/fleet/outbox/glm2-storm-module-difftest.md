# outbox — glm2-storm-module-difftest (wave 44, bench #24)

FILES:
- tests/glm_wave2/storm_difftest_test.py (owned, new; 16 fast tests:
  selection recipe on synthetic fixtures, real export-directory facts,
  1.14d provenance incl. a live patch.lst rescan, corpus artifacts with
  SKIP-not-fail, zero-unexplained-DIVERGED invariant, rerun stability x2)
- docs/fleet/STORM_MODULE_DIFFTEST.md (owned, new; exactly 70 lines)
- docs/fleet/status/glm2-storm-module-difftest.md (owned, new)
- this outbox
- untracked scratch under build/glm2-storm-module-difftest/: sandbox
  reflink Storm.dll (sha256 `602dcd199e9f…` == priv), storm_census.json,
  select_storm.py + strata/all_entries.txt + selection.json,
  provenance.json (incl. the 1.14d patch.lst scan), stormw1_pcode.json,
  prepared storm-widen1/, stormw1-run{1,2,3}/ (runs), diag-492/ +
  diag-ords-12seed/ (12-seed diagnosis), stormw1_corpus.md +
  stormw1_tables.md (scale.py report roll-ups)
- NO shared files touched: scale.py/run.py/compare.py/pcodelift.py/
  export_pcode.py all read-only this lane (harness regression stays green)

VERIFY:
- python3 tests/glm_wave2/storm_difftest_test.py
  -> Ran 16 tests in 0.233s — OK
- python3 tools/recomp/difftest/test_difftest.py
  -> Ran 23 tests in ~1.5s — OK (harness untouched)
- corpus (scale.py report, stormw1-run1):
  | storm-widen1 | 55 | 5 | 1 | 1 | 62 |
  VERIFIED-IDENTICAL 55 (88.7%) / UNTRIAGED-LIVENESS 5 / RECORD-ARTIFACT 1
  / DIVERGED 1 (explained) / UNSUPPORTED-OPS 0; mean pass coverage 57.4%;
  op-type coverage 100% (45/45 distinct ops in VERIFIED rows); prefix
  20001, seeds 0-3, jobs 3, cache off
- rerun stability x2: stormw1-run2 + stormw1-run3 (fresh workdirs) ==
  run1 on all 62 verdicts AND per-seed outcomes
- the single DIVERGED row: ord 492 `0x6ffcd5a0` (`shr` @ `0x6ffcd5c1`,
  PF/SF claim 1, oracle 0); 12-seed diagnosis (`diag-ords-12seed`):
  seeds 1/4 policy-proven UNSAT records at the SAME producer, seeds
  0/5/6/7 same-site flag-image-only mismatch (stream-identical), 6/12
  complete clean — the stale lifted flag-record class (FLAG_POLICY.md),
  corpus window on seeds where the conservative guards do not fire
  (`__chkstk` boundary precedent); zero pc/reg/write/call diffs anywhere
- delta vs the Game.exe corpus (stormw1_tables.md): Game.exe 530 rows
  unchanged (479 V / 37 UL / 1 RA / 9 D / 4 UO); Storm module corpus
  38 -> 100 rows (93 V / 5 UL / 1 RA / 1 classified D); combined
  roll-up 670 rows (611 V / 43 UL / 2 RA / 10 D / 4 UO)
- 1.14d provenance: priv/game/1.14d MANIFEST has no Storm.dll; patch.lst
  scan (tools/intake.py parser): D2Patch_114d.exe 1153 lines +
  LODPatch_114d.exe 215 lines, 0 bad, 0 storm targets — the sandbox's
  1.14b Storm.dll IS the Storm.dll a 1.14d install runs
- make poc test -> exit 0; make runtime -> exit 0 (no C touched)
- python3 tools/repo_guard.py tree -> clean (sandbox bytes gitignored)

STATUS: done. Evidence bar met with honest numbers: 62 new Storm rows
(>=40 required), 5 named strata, verdict table above, delta table vs the
Game.exe corpus, rerun stable x2, ZERO unexplained DIVERGED (the one
DIVERGED row carries a named site + class + 12-seed reduction). The
mission's "1.14d sandbox" scoping is resolved honestly: 1.14d ships no
Storm.dll (proven), so the verified bytes are the base-install Storm.dll
that a 1.14d install actually loads.

PROPOSALS:
1. lifter owners (pcodelift.py): the ord-492/ord-494 `shr`/`xor` flag
   records in Storm's 491-497 neighborhood show stale/wrong flag-record
   images with correct semantics — same class as FLAG_POLICY.md's seven
   Game.exe reductions; a lifter-side fix or a policy widening (judge
   later differing images of a stream-identical prefix, not just the
   first) could reclassify the ord-492 fail seed. No comparator change
   made by this lane.
2. difftest-lane successors: storm's remaining surface is large — 346
   code-bearing ordinals (286 non-leaf, most 501-518-adjacent blocks
   521-552/561-581/601-647 untouched) and ~600 non-leaf bodies; the
   select_storm.py recipe + frozen meta reuse needs no new tooling.
3. (carried) the 5 UNTRIAGED-LIVENESS rows are the standard budget-edge
   class: the widen4 recipe (--seeds 8 probes; --prefix 40001) applies
   unchanged if a successor wants them closed.

NEXT: strongest follow-on is a `storm-widen2` taking the 521-552 +
601-647 ordinal blocks (the mission's "hash/registry helper" candidates
live there — naming stays community lore, the binary has zero named
exports), or pointing the same recipe at a THIRD module (D2Game.dll /
D2Common.dll via the 1.14b tree) — both need zero new machinery.
