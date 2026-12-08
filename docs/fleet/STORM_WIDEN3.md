# STORM_WIDEN3 — Storm.dll corpus closes ordinal block 561–581

Lane glm2-storm-widen3 (wave-44 bench #35), successor to landed
glm2-storm-widen2: the blocks-as-strata recipe generalizes,
`select_storm_widen2.py` + frozen meta reused, zero new machinery.
**+12 new rows** on top of the 737-row combined corpus. Sandbox reflink
`build/glm2-storm-widen3/sandbox/Storm.dll` (266,280 B, sha256
`602dcd199e9f…` == priv; the 1.14d provenance in
STORM_MODULE_DIFFTEST.md carries over).
**Selection (frozen pre-run; single stratum = the block).** Chained
excludes: storm 60-smallest + stormcrypto 501–518 + all 62 widen1
entries + all 67 widen2 entries. Eligibility gates = the widen1 recipe
verbatim (census: non-thunk, no computed jump, ≤ 400 insns;
code-bearing slots only), no banding — ALL eligible ordinals taken.
Block denominators (states, not just the pick): 21 export slots →
15 code-bearing (non-zero RVA), 6 empty (ords 565–570), 2 priors
(ord 563 `0x6ffc2fa0` storm, ord 573 `0x6ffdafb0` widen1), 1
non-census (ord 561 `0x6ffc27e0`: no Ghidra function entry at that VA
in the frozen census — it lies in the gap between FUN_6ffc2720, ending
0x6ffc27d5, and FUN_6ffc2860; an export alias, not an independently
testable entry), 0 gate-skipped → **12 new rows**, all census non-leaf,
2 float-hinted (ords 574/577).

Prepared: 12 filtered bodies / 3,427 ops / 39 distinct ops (persistent
Ghidra project `storm114b-b24` re-exported, wall 4 s); 204 imports
validated against the frozen `storm_meta_raw.json`; runs `--funcs all
--seeds 4 --jobs 3 --cache-dir "" --prefix 20001` (runs 1–3).

## Result

| category | rows |
|---|---|
| VERIFIED-IDENTICAL | **12 (100%)** |
| everything else (UL / RA / DIVERGED / U-OPS / INC) | **0** |

Mean pass coverage 69.2% (3 bodies at 100%); **39/39** distinct ops in
VERIFIED rows; 11/12 bodies run a seed to the function's end. Zero
DIVERGED — nothing to classify, nothing flagged for lifter owners; the
known ord 492/494 neighborhood is not in this corpus. Probe (widen4 recipe, `--seeds 8 --prefix 40001`, all 12):
**12/12 pass**, mean coverage 73.5%, 12/12 seeds-to-end, zero `fail` —
the two float-hinted bodies included. Reruns run2/run3 == run1 exactly
(verdicts AND per-seed outcomes AND coverage). Comparator state:
`run.py`/`compare.py`/`scale.py` sha256s identical across every run of
this lane (the concurrent deadflag lane's edits landed neither mid-run
here); lifter/runtime `a1eff3f044d9`, pcodelift sha `fc227259df26c768`
(same as widen2).

## Delta vs the 737-row combined corpus

| scope | rows | VERIFIED | UNTRI | R-ART | DIV | U-OPS |
|---|---|---|---|---|---|---|
| combined corpus before (STORM_WIDEN2 roll-up) | 737 | 673 | 47 | 3 | 10 (classified) | 4 |
| storm-widen3 (this lane) | +12 | +12 | +0 | +0 | +0 | +0 |
| storm-track roll-up | **749** | 685 | 47 | 3 | 10 | 4 |
| Storm module corpus | 167 → **179** | 155 → 167 | 9 | 2 | 1 | 0 |

Mission target ≥760 total: **met on the all-track denominator, not on
the storm track alone** — the all-track roll-up (adding the documented
d2game families, 784-row roll-up + widen2's 67) stands at 851 → **863**
rows. The storm-track-only ceiling for this block is 737+21 = 758 < 760
(a 21-slot block cannot carry the target alone); stated honestly.

Reproduce: `build/glm2-storm-widen3/` — sandbox reflink,
`select_storm_widen3.py`, filtered `export_pcode.py`, `scale.py
prepare --name storm-widen3 --meta-json
build/glm2-difftest-scale/storm_meta_raw.json`, `run.py --funcs all`
(runs 1–3 + probe), `stormw3_tables.md`. Limitations: isolated non-leaf
bodies under the harness stub policy; ordinal names are NOT from the
binary. `make poc test runtime` + `repo_guard.py tree` green; suite
`tests/glm_wave2/storm_widen3_test.py` green.
