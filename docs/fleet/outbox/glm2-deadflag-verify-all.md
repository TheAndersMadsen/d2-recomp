# outbox — glm2-deadflag-verify-all (wave 44, bench #36)

FILES:
- tests/glm_wave2/deadflag_verify_all_test.py (owned, new; 11 fast
  tests: opt-in data pins, 24-row target list frozen as data, RANK-fold
  derivation of the honest RA re-fold, sandbox provenance vs priv,
  real-run evidence with SKIP-not-fail: default == frozen 435/435
  per-seed, upgrades exactly the witnessed targets, witness validity +
  per-row pins + x2 stability, r5/r6 witnesses == comparator-lane
  frozen, probe class boundaries)
- docs/fleet/DEADFLAG_VERIFY_ALL.md (owned, new; 68 lines, <= 70)
- docs/fleet/status/glm2-deadflag-verify-all.md (owned, new)
- this outbox
- untracked scratch under build/glm2-deadflag-verify-all/: sandbox
  reflinks cp --reflink=always (Storm.dll `602dcd19…`==priv 1.14b
  PC-100x, D2Game.dll `a9f8f9c0…`==priv, Game.exe `631066c1…`==priv
  1.14d, fp80 wrapper `3006113ef6…`), prepared pcode/meta copies
  (sha-pinned to the source lanes' prepare.json), verify_deadflag.py
  (opt-in driver — wraps compare.prefix_check(deadflag="verified"),
  appends dead_flag_data witnesses to <workdir>/witness_data.jsonl;
  run.py itself unmodified), sw1/sw2/d2w1/d2w2/r5/r6 x {def-1, ver-1,
  ver-2} + sw2-probe-ver-1 (19 workdirs)
- NO shared files touched: run.py/compare.py/scale.py/pcodelift.py/
  export_pcode.py all read-only this lane

VERIFY (recipe; every command from repo root, run.py argv is the exact
frozen round recipe — seeds 0-3, jobs 3, cache off, --prefix 20001):
- control (default policy, must reproduce the frozen round):
  python3 tools/recomp/difftest/run.py --funcs all --seeds 4 --jobs 3 \
    --cache-dir "" --prefix 20001 \
    --pcode build/glm2-deadflag-verify-all/prepared/<corpus>/<pcode>.jsonl \
    --meta build/glm2-deadflag-verify-all/prepared/<corpus>/<meta>.json \
    --pe build/glm2-deadflag-verify-all/sandbox/<Module> \
    --workdir build/glm2-deadflag-verify-all/<corpus>-def-1
  corpora: sw1 = storm-widen1{,_pcode.jsonl,_meta.json} + sandbox/Storm.dll;
  sw2 = storm-widen2{,...}; d2w1/d2w2 = d2game{,...} + sandbox/D2Game.dll;
  r5/r6 use --funcs leaf:all,nonleaf:all, prepared/widen{5,6}/ +
  sandbox-r56/Game.exe + --lifter sandbox-r56/pcodelift_fp80.py
- verified (the documented opt-in, witness-recording):
  build/venv/bin/python build/glm2-deadflag-verify-all/verify_deadflag.py \
    <same argv, --workdir ...-ver-1>   (rerun: -ver-2)
- probe: same driver, --funcs 0x6ffd7810,0x6ffb49e0,0x6ffb4cf0,0x6ffd8680,
  0x6ffd8400 --seeds 8 --workdir .../sw2-probe-ver-1
- suite: python3 tests/glm_wave2/deadflag_verify_all_test.py
  -> Ran 11 tests in 0.031s — OK (0 skips; evidence live)

RESULTS:
- 13 NEW conversions: storm-widen1 0x6ffb1330/0x6ffb82c0/0x6ffbccb0/
  0x6ffdfbc0; storm-widen2 ords 537 0x6ffd7810 / 540 0x6ffd8680 /
  529 0x6ffd8400 / 643 0x6ffb4cf0; d2game-w1 0x6fce5940; d2game-widen2
  0x6fc69ef0 + 0x6fd252f0 — each on a witness record (first_index > 0,
  pc/GPR/write/call equality over the whole prefix, constant images):
  35 witness records across the six verified runs.
- 11 round-5/6 rows re-asserted (7+4): fresh pass-deadflag, witness
  records BYTE-EQUAL to build/glm2-deadflag-comparator-rule/
  run-r{5,6}-verified-1/witness_data.jsonl (9 + 6 records).
- 2 rows honestly stay non-verified: 0x6ffcbe20 (sw1), 0x6fcbaaa0
  (d2w1) — each carries a FLAG_POLICY-proven UNSAT record seed; the
  row's max-RANK fold is RECORD-ARTIFACT (2.5 > 2.25) while the
  budget-edge seeds themselves upgraded with witnesses. No forcing.
- regression: default-policy controls reproduce ALL frozen round
  reports per-seed (62+67+57+57+96+96 = 435 rows); every non-target
  row byte-identical under BOTH policies; ord 492's classified DIVERGED
  and every RA/INC row untouched; verified reruns stable x2 (verdicts,
  per-seed, canonical witness sets).
- probe (8 seeds, verified): 13 witnessed PD seeds; ords 537/540/529
  row-level PD; ord 643 (RA seed 5) + ord 640 (RA seeds 3+4) honestly
  stay RECORD-ARTIFACT at the doubled window — the class boundary holds.
- delta vs the 784-row combined corpus (category migration, no new
  rows): 718 V / 47 UL / 4 RA / 1 INC / 10 D / 4 UO -> 718 V / 14 VD /
  31 UL / 6 RA / 1 INC / 10 D / 4 UO. Storm-module parallel accounting
  (widen2+3, 79 rows): 74 V / 4 UL / 1 RA -> 74 V / 4 VD / 0 UL / 1 RA.
  widen6 (96 rows): 92 V / 4 UL -> 92 V / 4 VD. Full universe 959 rows:
  884 V / 22 VD / 31 UL / 7 RA / 1 INC / 10 D / 4 UO.
- gates: make poc test -> exit 0; make runtime -> exit 0 (no C touched);
  python3 tools/recomp/difftest/test_difftest.py -> 23 tests OK;
  python3 tools/repo_guard.py tree -> clean (sandbox bytes gitignored)

STATUS: done. Every row in the brief's target list run under the
documented opt-in; every row that earned VERIFIED-DEADFLAG converted on
a frozen witness; the two UNSAT-record rows and all classified
DIVERGED/RA/INC rows honestly untouched; previously-VERIFIED rows
unchanged under both policies; reruns stable x2.

PROPOSALS:
1. run.py (flag-policy lane owns; carried from the comparator lane's
   PROPOSAL 1): the text summary table has no VERIFIED-DEADFLAG column,
   so upgraded rows vanish from the TOTAL line (report.json is correct;
   scale.py cmd_report renders the category fine). A --deadflag CLI
   threading + the summary column would make future verified rounds
   self-describing.
2. storm-widen1 0x6ffcbe20 + d2game-w1 0x6fcbaaa0 (lifter owners): the
   UNSAT-record class keeps holding rows below verified — the
   FLAG_POLICY record-time validation (flag-policy lane) is the lever
   that would let these two rows convert on a rerun.
3. docs bookkeeping: the "combined corpus" roll-ups drifted across
   lanes (670 -> 737 storm-era vs 670 -> 727 -> 784 d2game-era; widen6
   in neither). A single canonical roll-up (my 959-row universe table
   in DEADFLAG_VERIFY_ALL.md is a candidate) would stop the drift.

NEXT: sweep the remaining 31 gameexe budget-edge rows (dsetup __chkstk,
gameexe114d, widen1-4, float corpora — outside this brief's target
list) with the same one-command recipe; the full landed universe would
then carry zero untriaged-liveness rows except proven-UNSAT-record
holds.
