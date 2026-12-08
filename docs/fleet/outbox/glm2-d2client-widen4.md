# outbox — glm2-d2client-widen4 (wave 44, scale-D2Client)

FILES:
- tests/glm_wave2/d2client_widen4_test.py (owned, new; 18 fast tests:
  widen4 selection recipe on synthetic census fixtures via
  scale.select_candidates (24 leaf slots with 7 reserved float + 88
  non-leaf + 23 non-leaf-float shapes, the 400-insn bound, computed-
  jump/thunk exclusion, pairwise-disjoint strata, bounds, chained-
  exclude disjointness from a landed set, determinism), real
  export-directory facts on this lane's reflink sandbox (sha256 ==
  priv, base 0x6fad0000, ordinals 10001-10004 all code-bearing,
  "QueryInterface"), 1.14d provenance (MANIFEST negative + live
  patch.lst rescan, zero d2client targets), the lifter wrapper
  (regenerated from the tracked gameexe-float template, byte-identical
  to the proven d2common-w2 artifact; per-function fp80 mode picker
  exercised), corpus artifacts SKIP-not-fail: selection shapes +
  disjointness from ALL landed D2Client rows (240 w1/widen2/widen3
  entries + 6 gated, gated read from the canonical report), prepared
  jsonl == selection, verdict table 126/8/1 at `--prefix 20001`
  (`--seed-base 0` pinned), zero-DIVERGED invariant + all nine
  non-pass rows classified with frozen per-seed pins, float strata
  30/30 VERIFIED (has_float p-code truth 5/7 + 16/23 = 21 rows
  pinned), probe evidence (doubled-budget UL->RA upgrade with the
  exact UNSAT OF witness on seeds 0 AND 5; landed-policy x8
  stability), op coverage 51/51 inside VERIFIED rows incl. all 12
  float-class ops, rerun stability x2 (verdicts AND per-seed
  outcomes), delta arithmetic 6099+135=6234 with the canonical
  partition sum-checked)
- docs/fleet/D2CLIENT_WIDEN4.md (owned, new; 70 lines)
- docs/fleet/status/glm2-d2client-widen4.md (owned, new)
- this outbox
- untracked scratch under build/glm2-d2client-widen4/: sandbox reflink
  D2Client.dll (sha256 `f9cb265e6bda…` == priv, cp --reflink=always
  via the widen3 sandbox), select_widen4.py + d2l4_leaf.txt/
  d2l4_leaf_float.txt/d2l4_nonleaf.txt/d2l4_nonleaf_float.txt/
  gated_entries.txt + all_entries.txt + selection.json (frozen
  pre-run), d2l4_pcode.json (filtered export from the REUSED
  persistent project d2client114b-w2 — 8 s wall, no re-analysis),
  prepared d2client/ (scale.py prepare; meta imports recomputed from
  the PE), pcodelift_fp80.py (private lifter wrapper), d2l4-run/ +
  d2l4-run2/ (the two runs), probe-nonpass/ + probe-seeds8/ +
  probe-seeds8-pfx20001/ (the probes), d2l4_tables.md,
  provenance.json, run logs + probe logs + export log + gate logs
- NO shared files touched: scale.py/run.py/compare.py/pcodelift.py/
  export_pcode.py all read-only this lane; w1 + widen2 + widen3 lane
  dirs read-only (census, all_entries, gated report reused frozen)

VERIFY:
- python3 tests/glm_wave2/d2client_widen4_test.py
  -> Ran 18 tests in 0.543s — OK
- corpus (d2l4-run, 135 funcs, seeds 0-3, jobs 3, cache off, prefix
  20001, --lifter pcodelift_fp80.py): TOTAL 126 0 1 8 0 0 0 0 0 0 0 0
  -> VERIFIED-IDENTICAL 126 (93.3%) / UNTRIAGED-LIVENESS 8 (named) /
  RECORD-ARTIFACT 1 (named) / DIVERGED 0 / UNSUPPORTED-OPS 0;
  leaf 15/17, leaf-float 7/7, nonleaf 81/88, nonleaf-float 23/23
  (float strata 30/30, zero --stub pins); deep band 39/41; mean pass
  coverage 50.8% (19 rows at 100%); 110/135 rows run a seed to its
  sentinel; biggest verified FUN_6fba01e1 (1,844 ops); run.py wall
  16.1 s (exits non-zero by design while a non-pass verdict exists,
  both runs alike)
- rerun stability x2: d2l4-run2 (fresh workdir) == run on all 135
  verdicts AND per-seed outcomes (python-verified True; suite-pinned)
- the nine non-pass rows, named + classified (zero unexplained):
  8 UL all §11 dead-flag elision (pc/register/write/call identical
  throughout, images constant to re-convergence) — `0x6fb63b70` s0-3,
  `0x6fb5b7d0` s2/s3, `0x6fadc0a0` s0, `0x6fb84050` s0/s3 (s1/s2
  inconclusive: unequal write/call log lengths at the 20001-prefix
  boundary), `0x6fb0df20` s0 (full 20001-insn prefix agrees),
  `0x6fba1d50` (_memset) s1-3, `0x6fb09430` s0/s2/s3, `0x6fadc890`
  s0/s2; the RA `0x6fae72e0` s2: lifted flag record after
  `0x6fae72e0` (sub) UNSAT for its own operand images (CF/OF/PF/SF/ZF;
  FLAG_POLICY.md), s0/s1/s3 pass
- probe evidence: doubled-budget (x8 @40001) UPGRADES `0x6fadc0a0`
  s0+s5 to PROVEN RECORD-ARTIFACT — "lifted flag record after
  0x6fadc0b5 (sub) is UNSAT for its own operand images: OF: image
  requires 0, record claims 1" (FLAG_POLICY.md), other 6 seeds pass,
  other 7 rows stay {pass, UL}; landed-policy x8 (@20001): all 64
  seeds {pass, UL, inconclusive} — zero fail at any seed, any prefix
- op coverage 51/51 distinct ops inside VERIFIED rows — all 12
  float-class ops verified by this slice's float rows (FLOAT_MULT 36,
  INT2FLOAT 39, FLOAT_NAN 26, FLOAT_EQUAL 13, FLOAT_LESS 13,
  FLOAT2FLOAT 135, FLOAT_ADD 8, FLOAT_DIV 7, FLOAT_SUB 4, FLOAT_ABS 1,
  ROUND 1, TRUNC 1); widen3's 39-op integer set fully contained
- delta vs the canonical corpus (CANONICAL_TOTALS, refresh-37
  generation): 6099 unique rows (V 5813 / VD 70 / OR 8 / UL 174 /
  RA 31 / D 0 / INC 3 / UO 0) +135 here (V 126, UL 8, RA 1) ->
  **6234 unique rows** (V 5939 / UL 182 / RA 32; every other column
  unchanged). D2Client: 246 -> 381 rows, verified 238 -> 364 =
  18.47% of the 1,971-body census (from 12.08%). Zero overlap
  possible: this lane excludes all 246 landed D2Client entries.
- selection reuse honored: frozen w1 census + all three all_entries.txt
  files + the gated report consumed read-only via
  scale.select_candidates; persistent Ghidra project d2client114b-w2
  reused (export 8 s wall); frozen selection written pre-run
  (selection.json, 24+88+23, pools 234 leaves / 7 leaf-float /
  23 non-leaf-float / 246 excluded / 41 deep)
- make poc -> exit 0; make test -> exit 0; make runtime -> exit 0
  (no C touched by this lane; logs: build/glm2-d2client-widen4/
  gate_*.log)
- python3 tools/repo_guard.py tree -> clean (0 violations)

STATUS: done for the lane's own scope. Everything this lane owns is
green: 135 new rows (>= 24 required, 5.6x), the named float strata
exhausted at 30/30 verified, rerun stable x2, zero unexplained
DIVERGED (zero fail rows at any seed/prefix), every non-pass row named
+ classified, delta table arithmetic suite-pinned.

PROPOSALS:
1. FLAG_POLICY owners: the doubled-budget UL->RA upgrade is now
   witnessed TWICE (widen3 `0x6fb09500` s0; widen4 `0x6fadc0a0` s0+s5)
   — always a stale flag record UNSAT for its own operand images with
   zero pc/register/write/call difference. A run.py probe mode
   ("UL rows: one x8 @2x-prefix re-check; UL->RA upgrade automatic")
   would make this mechanical. No comparator change made by this lane.
2. canonical owner: fold `d2client-widen4` into FAMILIES
   (build/glm2-d2client-widen4/d2l4-run/report.json, 135 rows) —
   6234 is the citable combined number meanwhile; D2Client row moves
   to 381 rows / 364 verified / 18.47%.
3. float-lane owners: D2Client's clean float strata is now EXHAUSTED
   (7 leaf + 23 non-leaf, 30/30 at fp80-standalone, zero stub pins) —
   the module needs no further float attention; remaining float
   frontier (FIST/fnstsw recognizers) is Game.exe-side per
   GAMEEXE_FLOAT_CORPUS.md.

NEXT: d2client-widen5 — deep-band round 3 (~1.35k clean non-leaf
bodies remain at 400 insns) and/or a wider leaf band (234 qualifying
leaves remain); the persistent d2client114b-w2 project keeps exports
at ~10 s. Alternatively fold this family into the queued canonical
refresh.
