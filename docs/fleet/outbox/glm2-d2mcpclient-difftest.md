# outbox — glm2-d2mcpclient-difftest (wave 44, bench; NEW family)

FILES:
- tests/glm_wave2/d2mcpclient_difftest_test.py (owned; late-flushed at
  `4239d78`, verified unchanged this instance; 21 fast tests: selection
  recipe on synthetic fixtures incl. the band-vs-pool exhaustion case and
  the >=40-row evidence bar, real export-directory facts vs a stdlib PE
  walk (base 0x6fa50000, 63 slots, zero named, 63 unique VAs), 1.14d
  provenance incl. a live patch.lst rescan via tools/intake.py, corpus
  artifacts with SKIP-not-fail, verdict table 69/3/1/6 at `--prefix
  20001`, the zero-unexplained-DIVERGED invariant (zero flags/lift-trap/
  lift-error/inconclusive anywhere; the 6 DIVERGED rows are exactly the
  named EMU-REP-FLAG-LEAK set with cmp/rep movsb/jb byte pins 81 FA /
  F3 A4 / 72 in the REAL bytes), op coverage 36/36 over VERIFIED rows,
  rerun stability x2, the 80-pair doubled-budget probe, 3239 -> 3318 delta)
- docs/fleet/D2MCPCLIENT_MODULE_DIFFTEST.md (owned; late-flushed at 83
  lines, this instance TRIMMED to exactly 70 — the lane-doc budget is
  <=70; all facts kept, no numbers changed)
- docs/fleet/status/glm2-d2mcpclient-difftest.md (owned, new — was
  missing when the first instance died mid-finalization)
- this outbox (owned, new — same)
- untracked scratch under build/glm2-d2mcpclient-difftest/: sandbox
  reflink D2MCPClient.dll (sha256 `7d759347355e3f25…` == priv, 49,212 B),
  d2mcpclient_census.json, pe_facts.json, patch_lst_scan.json,
  provenance.json (1.14d scan + selection + runs + probe + tool state),
  d2m1_*.txt strata + all_entries.txt, d2m1_pcode.json (filtered export,
  persistent project `d2mcpclient114b-b44`), prepared d2mcpclient/,
  d2m1-run{1,2,3}/ (runs), probe-seeds8/ (80-pair doubled-budget probe),
  d2m1_tables.md (scale.py report roll-up), replay_oracle_trace.py (the
  saved-trace replayer that pinned the oracle CF leak), run{1,2,3}.log,
  census/pcode export logs, gate log
- NO shared files touched: scale.py/run.py/compare.py/pcodelift.py/
  export_pcode.py all read-only this lane; one tool state across all runs
  (run.py `20180a04…`, compare.py `bc4146d6…`, scale.py `3096995e…`,
  pcodelift.py `fc227259…`, export_pcode.py `a30aa813…` — the frozen
  wave-44 state, same as every family lane)

VERIFY:
- python3 tests/glm_wave2/d2mcpclient_difftest_test.py
  -> Ran 21 tests in 0.158s — OK (re-run after the doc trim: OK)
- python3 tools/recomp/difftest/test_difftest.py
  -> Ran 23 tests in ~2.7s — OK (harness untouched)
- corpus (d2m1-run1, seeds 0-3, jobs 3, cache off, prefix 20001):
  | d2mcpclient | 69 | 3 | 1 | 6 | 79 |
  VERIFIED-IDENTICAL 69 (87.3%) / UNTRIAGED-LIVENESS 3 (named) /
  RECORD-ARTIFACT 1 (named) / DIVERGED 6 (classified, named) /
  UNSUPPORTED-OPS 0; per stratum ord_leaf 38/38, ord_call 11/15, small
  12/12, medium 5/6, nonleaf 3/8; mean pass coverage 84.2% (46 rows at
  100%); op coverage 36/36 distinct ops in VERIFIED rows; 64/79 run a
  seed to function end
- rerun stability x2: d2m1-run2 + d2m1-run3 (fresh workdirs) == run1 on
  all 79 verdicts AND per-seed outcomes (test_rerun_stable_x2)
- the 10 non-pass rows, all classified:
  DIVERGED x6 — one oracle-side artifact class `EMU-REP-FLAG-LEAK`:
  first divergence is a `jb` right after the MSVC inline block-copy tail
  `cmp edx,0xffff / rep movsb / jb`; the six sites are byte-identical in
  the real file (81 FA / F3 A4 / 72; asserted by the suite). The
  harness's Unicorn oracle leaks a CF/AF-clearing write across a `rep
  movsb` iteration (image CF=1 AF=1 -> CF=0 AF=0, PF/SF/ZF preserved;
  replay-pinned from the saved oracle traces by replay_oracle_trace.py),
  while Intel SDM Vol 2A defines REP MOVS as flag-preserving — so the
  SDM-faithful lifted TU keeps the cmp's CF=1 (all tail counts < 0xffff)
  and takes the branch. Rows+seeds: 0x6fa51ef0 s1/3 (site 0x6fa51fa6),
  0x6fa52320 s0 (0x6fa52409), 0x6fa525a0 s2 (0x6fa5261f), 0x6fa52670
  s0-3 (0x6fa526ef), 0x6fa527f0 s1 (0x6fa528c4), 0x6fa52b20 s0/1/2
  (0x6fa52ba7). Isolated unicorn probes (rep alone, ± fault-mapped
  pages, ± code/write hooks) preserve CF — the leak needs the full
  harness environment and is deterministic there. Precedent:
  fog-widen2's classified DIVERGED row saw the same MSVC rep-copy
  neighborhood from the lifted side; this is the oracle-side twin.
  UNTRIAGED-LIVENESS x3 (budget-edge dead-flag prefixes, stream
  identical): _strncpy 0x6fa55b00 (seeds 0/1/3), _memset 0x6fa55df0
  (seeds 0/3), FUN_6fa54bd0 (seeds 0/1). RECORD-ARTIFACT x1:
  FUN_6fa51df0 seed 0 — a lifted flag record UNSAT for its own operand
  images (FLAG_POLICY.md class)
- probe (80 seed-pairs: 10 non-pass rows x 8 seeds, --prefix 40001):
  every non-pass row keeps its run1 class at 2x budget; zero
  flags/lift-trap/lift-error/inconclusive seeds anywhere
- delta vs the canonical combined corpus: 2838 (27-family canonical
  table) + 401 (seven landed post-refresh-3 families: d2sound-w1 86 +
  d2gfx-w1 71 + d2ddraw-w1 54 + d2glide-w1 41 + bnclient-w1 54 +
  d2direct3d-w1 41 + fog-widen2 54) = 3239 -> 3318 rows (3145 V / 47 VD
  / 80 UL / 35 RA / 9 classified D / 2 INC / 0 UO); D2MCPClient module
  corpus 0 -> 79
- 1.14d provenance: priv/game/1.14d MANIFEST has no D2MCPClient.dll;
  patch.lst scan (tools/intake.py parser): D2Patch_114d.exe 1153 lines +
  LODPatch_114d.exe 215 lines, 0 bad, 0 d2mcpclient targets — the
  sandbox's 1.14b D2MCPClient.dll IS the D2MCPClient.dll a 1.14d install
  runs (base-install reuse, re-proven; now sixteen DLLs wide)
- export-table facts, documented: 63 code-bearing ordinal slots
  10000-10062 resolve to 63 unique code VAs (zero aliases, zero empty,
  zero named — the D2Win shape); zero census-missing ordinals, zero
  float-hinted, zero computed jumps, zero over-400 bodies — the ENTIRE
  export surface was eligible; selection 38 + 15 banded + 12 + 6 + 8
- make poc test runtime -> exit 0 (no C touched); gate logs:
  build/glm2-d2mcpclient-difftest/gate_poc_test_runtime.log (first
  instance) and gate_finalize.log (this instance's fresh re-run)
- python3 tools/repo_guard.py tree -> clean (sandbox bytes gitignored)
- note: run.py exits 1 on any non-pass verdict by design; all three runs
  and the probe alike

STATUS: done (finalize-r2 of a late-flush casualty — the first instance
landed doc + test at `4239d78` but died before the status/outbox and
with the doc over the <=70-line budget). Evidence bar exceeded with
honest numbers: 79 new D2MCPClient rows (>= 40 required), 5 frozen
strata, verdict table above, delta table vs the 3239-row combined
corpus, rerun stable x2, ZERO unexplained DIVERGED — all 10 non-pass
rows named with seed-level + byte-level pins and a doubled-budget probe.
The six DIVERGED rows are proven oracle-side artifacts (replayed from
saved traces), not lifted-semantics divergence. Provenance answered by
evidence: 1.14d installs run the sha256-pinned 1.14b bytes.

PROPOSALS:
1. canonical refresh succession: d2lang-w1 (+79), this lane (+79) and
   d2sound-widen2 (+172) each computed "combined" from the same 3239
   base concurrently; the true disjoint union is 3569 (3145+76+69 V
   etc. need re-adding) — the next canonical-corpus-report run should
   fold all three plus d2launch-w1 when it lands, per the established
   FAMILIES-row recipe.
2. EMU-REP-FLAG-LEAK as a comparator/oracle class: the six rows here are
   the same MSVC inline block-copy tail fog-widen2 named from the lifted
   side. A harness-side fix (Unicorn rep movsb flag fidelity) or a
   named-comparator rule (deadflag-rule precedent) would upgrade these
   rows to VERIFIED corpus-wide; requires an independent cross-check
   that the rule cannot mask real divergence (authored divergent
   fixtures). Harness edit = owning-lane succession, not made here.
3. d2mcpclient-widen2: the named pool is 10 remaining non-leaf ordinals
   + ~91 census bodies unsampled (180 census functions, 79 rows taken);
   the select_d2mcpclient.py recipe + frozen census + project
   d2mcpclient114b-b44 reuse needs no new tooling.
4. probe evidence retention: replay_oracle_trace.py + the saved
   d2m1-run1 oracle traces are the only machine-checkable pin of the
   CF-leak mechanism; keep them under build/glm2-d2mcpclient-difftest/
   (regenerable, but the trace re-run is the cheapest re-verification).

NEXT: d2mcpclient-widen2 on the 10-ordinal pool + census bodies, or fold
this family into the next canonical refresh (PROPOSAL 1). If another
module family lands with the same `cmp/rep movsb/jb` DIVERGED shape,
cite PROPOSAL 2 and classify against EMU-REP-FLAG-LEAK before any new
triage.

FLEET_COORDINATION: no other lane's files touched; build dir
build/glm2-d2mcpclient-difftest/ used unique run/probe subdirs
(d2m1-*) — no collision with d2multi/d2lang/d2sound lanes' trees.

## outbox addendum — EMU-REP-FLAG-LEAK comparator succession (root, 2026-10-09)

See the status addendum: d2m1-run4-repleak/run5-repleak reclassify the six
oracle-leak rows under the witnessed comparator rule; canonical cites
run4-repleak. Evidence: build/glm2-d2mcpclient-difftest/d2m1-run{4,5}-repleak/.
