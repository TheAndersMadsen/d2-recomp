# status — glm2-storm-widen3 (wave 44, bench #35)

Lane: close the last contiguous untouched Storm.dll ordinal block
561–581 (+12 rows landed; mission's ≥760 combined target met on the
all-track denominator — see STORM_WIDEN3.md for the honest split).
LANDED.

1. **Corpus `storm-widen3`: 12 new rows** on the real Storm.dll 1.14b
   PC-100x (sandbox reflink, sha256 `602dcd199e9f…` == priv; 1.14d
   provenance carried over). Selection = the widen2 blocks-as-strata
   recipe verbatim, chained excludes over all FOUR priors (storm 20 +
   stormcrypto 18 + widen1 62 + widen2 67). Block denominators stated:
   21 slots → 15 code-bearing − 2 priors (ords 563/573) − 1 non-census
   alias (ord 561 `0x6ffc27e0`, no function entry at that VA) − 0
   gate-skipped = **12**; 6 slots empty (565–570). Frozen meta reused;
   persistent project `storm114b-b24` re-exported 12 bodies (3,427 ops
   / 39 distinct ops); 204 imports validated.
2. **Verdicts: 12 VERIFIED-IDENTICAL (100%) — zero rows of any other
   category** (no untriaged-liveness, no record-artifact, no DIVERGED,
   no unsupported ops). Mean pass coverage 69.2%; op-type coverage
   39/39; 11/12 bodies run a seed to the function's end. Reruns
   run2/run3 reproduce run1 exactly (verdicts AND per-seed outcomes
   AND coverage).
3. **Zero unexplained DIVERGED — trivially: zero DIVERGED.** The
   widen4 probe recipe (`--seeds 8 --prefix 40001`) was run over all
   12 rows as cheap hardening (nothing needed classification): 12/12
   pass, mean coverage 73.5%, 12/12 seeds-to-end, the two float-hinted
   bodies included. Comparator state unchanged across every run of
   this lane (sha256s recorded in tool_state_{run1,end}.txt).
4. **Delta tables** (source: `STORM_WIDEN3.md`, per-function rows in
   `build/glm2-storm-widen3/stormw3_tables.md`): storm-track combined
   737 → 749 rows (685 V / 47 UL / 3 RA / 10 classified D / 4 UO);
   Storm module corpus 167 → **179**; all-track combined (incl. the
   d2game families) 851 → **863** ≥ the mission's ≥760 target.

## Evidence tree (untracked, build/glm2-storm-widen3/)

sandbox/Storm.dll, select_storm_widen3.py + selection.json (with
per-block denominators) + all_entries.txt + stormw3_block_561_581.txt,
pcode_export.log, stormw3_pcode.json, prepared storm-widen3/ (inputs
frozen + jsonl + meta), stormw3-run{1,2,3}/, probe-seeds8/,
stormw3_tables.md, report_rollup.log, tool_state_{run1,end}.txt, run
logs + gate logs.
