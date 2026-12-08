# outbox — glm2-d2common-w3 (wave 44, bench)

FILES:
- tests/glm_wave2/d2common_w3_test.py (owned, new; 22 tests: 4 synthetic
  delta-machinery fixtures — identity / verdict-move / seed-move-within-
  same-verdict / row-verdict-follows-non-pass — plus 18 real-artifact
  pins, SKIP-not-fail when build/ is pruned: zero-verdict-moves delta vs
  d2w2-run3 + the single named seed movement with its before/after whys,
  x2 identity (verdict AND per-seed), the 13 focus rows' verdicts/seeds/
  RA sites/deadflag whys, the 60001 probe (RA-4 single-seed reclassifica-
  tion with pinned sites, 0x6fd9d7c0 partial, 6 stable, zero semantic-
  divergence seeds, per-seed equality with the old-lifter d2w2-run4-succ
  harvest), and input identity (sandbox DLL sha 646f0dc4… == priv,
  wrapper snapshots 3006113e… in both runs, provenance.json's live-lifter
  pin 7d15b2ff… forward-compatible-skip if the live lifter advances)
- docs/fleet/D2COMMON_W3.md (owned, new; 70 lines)
- docs/fleet/status/glm2-d2common-w3.md (owned, new)
- this outbox
- untracked scratch under build/glm2-d2common-w3/: sandbox/D2Common.dll
  (cp --reflink=always of priv/game/1.14b/PC-100x/D2Common.dll, sha256
  `646f0dc49a50…` == predecessor sandbox == w2 inputs/ — never moved),
  pcodelift_fp80.py (byte-identical copy of the predecessor wrapper,
  `3006113ef605…`; resolves the LIVE pcodelift.py via sys.path),
  provenance.json (hash pins + exact command), delta.py (the 977-row
  verdict+per-seed differ), d2w3-run{1,2}/ (full runs),
  d2w3-ul60001/ (the 11-row 60001 probe), run{1,2}.log, ul60001.log
- NO shared files touched: pcodelift.py / run.py / compare.py / scale.py
  / export_pcode.py all read-only; predecessor evidence tree
  build/glm2-d2common-widen2/ read-only (inputs referenced in place)

VERIFY:
- python3 tests/glm_wave2/d2common_w3_test.py
  -> Ran 22 tests in 0.069s — OK (pruned-tree copy: 18 skipped, OK)
- corpus (d2w3-run1, `--funcs all --seeds 4 --jobs 3 --cache-dir ""
  --prefix 20001`, wrapper 3006113e over live lifter 7d15b2ff):
  | all | 964 | 0 | 2 | 11 | 0 |...| 0 | 977 |  (VERIFIED-IDENTICAL
  964 / UNTRIAGED-LIVENESS 11 / RECORD-ARTIFACT 2 / DIVERGED 0 / 0
  elsewhere) — bucket-identical to d2w2-run3; wall 42.0 s (run2 41.2 s)
- delta vs d2w2-run3 (build/glm2-d2common-w3/delta.py):
  "verdict moves: 0; per-seed-only moves (same verdict): 1" —
  SEEDMOVE 0x6fdd4940 (FUN_6fdd4940) verdict record-artifact (same
  both): seed 2 record-artifact -> pass-prefix. Classified: the old
  UNSAT was "SF: image requires 0, record claims 1" on the shr record
  @0x6fdd497e — exactly the result-based SF image the SHR-record-repair
  generation reconstructs; the row stays RA via seeds 1,3
  ("CF: image requires 1, record claims 0", stream identical — CF of
  shr is shift-out based, outside the repair's result-based set). Zero
  pass->X movement anywhere; nothing folded.
- x2: run1 vs run2 "verdict moves: 0; per-seed-only moves: 0" on all
  977 rows (fresh workdir, same snapshot; snapshot lifter hash
  af1cd1bf1699, predecessor generation was f2afd8c9eddf)
- focus rows: 11 UL + 2 RA per-seed identical at 20001 across
  generations except the one named movement; UL whys all LIFTER.md §11
  dead-flag elision ("prefix agrees for N instructions except the
  ... images the lifted TU elides as dead flag writes")
- 60001 probe (d2w3-ul60001, `--only-failed d2w3-run1/report.json
  --verdicts untriaged-liveness --prefix 60001`, wall 10 s): 4 RA + 7 UL
  — RA-4 reclassify on the SAME single seeds/sites as root's
  ra4-currentlifter (0x6fdb8cf0 s1 sub@0x6fdb8cf4; 0x6fdca7a0 s3
  xor@0x6fdca7ca; 0x6fdc7f70 s3 and@0x6fdc7f9f; 0x6fdafc50 s2
  xor@0x6fdafc87); 0x6fd9d7c0 seeds 1,2 -> RA (sub at own entry), seed 3
  stays UL, row verdict unchanged; other 6 prefix-stable; per-seed
  IDENTICAL to the old-lifter 60001 harvest d2w2-run4-succ on all 11
  rows (test-asserted) — the map is lifter-generation-invariant; zero
  seeds in fail/flags/lift-trap/lift-error/compile-error/driver-error
- make poc test -> exit 0; make test -> exit 0; make runtime -> exit 0
  (no C touched); python3 tools/repo_guard.py tree -> clean

STATUS: done. Evidence bar met: full 977-row delta table (the product:
zero bucket movement, every movement named + classified — there is
exactly one, a repair-attributable seed-level improvement), x2 stable
on verdicts AND per-seed outcomes, RA-4 question answered (yes — the
current lifter's records still fire RA, but only at 60001, on the same
single-seed pattern; at 20001 the RA-4 sit at §11 UL), zero
unexplained movement. Honest scope note: this lane ADDS no rows by
design (re-verification generation); its value is the generation-
stability proof of the largest single-generation D2Common corpus.

PROPOSALS:
1. pcodelift owners (FYI, no action needed): the SHR-record repair's
   effect is now MEASURED end-to-end on a full 977-row corpus — seed 2
   of 0x6fdd4940 (shr SF-record) closed to pass-prefix exactly as
   designed; the surviving RA seeds (CF-image on shr, 0x6fdd497e) are
   shift-out-based CF, a different flag-producing rule than the
   result-based repair — if a successor succession targets shr-CF
   records, this row is its built-in regression pin.
2. BRANCHIND_CLOSURE.md owners: the "UL re-witness harvest" conclusion
   now has current-lifter confirmation on the FULL corpus (not just the
   RA-4): all 11 UL rows are generation-stable at 20001 and their 60001
   reclassification map is byte-identical across lifter generations
   (d2w3-ul60001 == d2w2-run4-succ per-seed). The d2common-w2 family
   needs no further prefix-harvest probes.
3. canonical-corpus-report owners: no denominator change (0 rows), but
   the d2common family citation can now name d2w3-run1/run2 as the
   current-generation evidence for the 977-row stratum (lifter 7d15b2ff
   generation, x2 stable) while d2w2-run3 remains the historical
   citation.
4. deadflag lever owners (dormant): the 11 UL rows remain §11
   budget-edge; the opt-in verified-deadflag policy would upgrade them
   exactly as it did for storm/d2gfx/d2vidtst/d2ddraw — unchanged
   priority, but this corpus is now x2-proven on the current lifter if
   that lever reopens.

NEXT: the re-verification recipe (wrapper-unchanged, inputs-in-place,
full delta) is directly reusable for the other large pre-7d15b2ff
generations — d2common-w1 (280 rows) and d2game-w2/storm-w1 would be
the next-highest-value re-generations if the fleet wants whole-corpus
generation alignment; each is a ≤2-minute job at w2's measured rates.
