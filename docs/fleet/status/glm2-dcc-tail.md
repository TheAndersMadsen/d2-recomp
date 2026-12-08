# status — glm2-dcc-tail (wave 44)

Lane: resumed + finished the glm2-dcc-remainder dirs∈{4,8,32} DCC
pixel-verification tail left budget-stopped + restart-truncated
(2026-10-08).

## State: DONE

- Found on arrival: `build/glm2-dcc-remainder/state.json` and the
  in-flight run dir were 0-byte truncations (T3 server restart killed
  the resumed run mid-write); `report.json` already removed per the
  root audit. No state to skip → re-derived the remainder set from the
  ASSET_SWEEP_FULL census (21,487 unique census-OK DCCs − 2,878 dirs=1
  − 14,405 dirs=16 = **4,204 files / 167.9 MB**) and re-verified
  everything fresh.
- Sweep result (one uninterrupted run, driver + machinery unmodified):
  **4,204 files / 387,876 frames / agreement 4,204/4,204 = 100.000% /
  0 disagreements / 0 pending / 0 census-sha drift.** Per dirs: 4 →
  54/54 (3,212f); 8 → 4,102/4,102 (374,872f); 32 → 48/48 (9,792f).
- Budget: 447.9 s wall of the 840 s cap (53%; Python-oracle decode
  431.3 s), well under the 15-min mission wall; no budget stop.
  Resume proof: rerun state-skips all 4,204 in <0.1 s, identical
  headline.
- Disagreements to reduce: none — no C bug, Python bug, spec
  ambiguity, or damaged-source case in this stratum.
- Docs: DCC_REMAINDER.md results section extended to the complete
  numbers + the 3-tier DCC roll-up (4,901 files / 397,884 frames,
  100.000%, tiers proven sha-disjoint).

## Evidence pointers

- build/glm2-dcc-remainder/sweep-tail1.log (fresh 447.9 s headline)
- build/glm2-dcc-remainder/sweep-tail2-resume.log (state-skip rerun)
- build/glm2-dcc-remainder/{state.json (4,204 rows), report.json}
  (gitignored, no game bytes)
- tests/glm_wave2/dcc_remainder_test.py — 9 tests OK (1 documented
  opt-in skip), incl. the real-tier report cross-check

## Not done / next

- Fold the roll-up into DCC_FULL_SWEEP.md's coverage story (proposal
  filed; not owned by this lane).
- If anyone ever wants 100% file-level pixel coverage: the dirs=16
  stratum (14,405 files) is the only DCC stratum still sampled
  (18/14,405); the driver machinery generalizes as-is.
