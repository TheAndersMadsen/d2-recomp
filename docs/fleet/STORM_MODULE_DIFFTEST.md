# STORM_MODULE_DIFFTEST — Storm.dll as the difftest corpus's second module

Lane glm2-storm-module-difftest (wave-44 bench #24): the module-agnostic
differential harness (DIFFTEST.md / DIFFTEST_SCALE.md) pointed at Storm.dll beyond the single Game.exe corpus — **62 new rows**
(`storm-widen1`) on top of the prior Storm selections (storm 20 +
stormcrypto 18). Seeds 0–3, jobs 3, no cache, `--prefix 20001`; real PE
reflinked under `build/glm2-storm-module-difftest/sandbox/` (sha256
`602dcd199e9f…` == priv).

**Which Storm.dll (1.14d provenance).** `priv/game/1.14d/` ships no
Storm.dll (no MANIFEST row) and both 1.14d patch installers ship zero
Storm targets (patch.lst scan via tools/intake.py: classic 1153 + LoD 215
lines, 0 bad, **0 storm targets**) — a 1.14d install runs the base-install
Storm.dll: the 1.14b PC-100x priv copy, the bytes verified here.

**Selection (frozen pre-run; disjoint from both priors).** Storm.dll
1.14b: ordinal base 101, 547 export slots, **346 code-bearing ordinals**,
zero named exports; census 825 functions / 25 thunks / 127 leaves. Priors
excluded: the 60-smallest `storm` selection + 18 `stormcrypto` ordinals
(501–518) = 78 entries. Strata (62): ord_leaf = ALL 15 census-leaf
code-bearing ordinals outside 501–518 (≤400 insns); ord_call = 15 banded
non-leaf ordinals; small/medium/nonleaf = 12 leaves ≤48 + 12 leaves ≤200
+ 8 non-leaves ≤200 insns (no float, no jumps); prepared: 39 p-code leaves /
29,867 ops / 45 distinct ops; 204 imports validated.

## Result

| category | rows |
|---|---|
| VERIFIED-IDENTICAL | **55 (88.7%)** |
| UNTRIAGED-LIVENESS (named) | 5 |
| RECORD-ARTIFACT (policy-proven) | 1 |
| DIVERGED — explained | 1 |
| UNSUPPORTED-OPS | 0 |

Mean pass coverage 57.4%; op-type coverage 100% (45/45 distinct ops in
VERIFIED rows). UNTRIAGED-LIVENESS: `0x6ffb1330` `0x6ffb82c0` `0x6ffbccb0`
`0x6ffcbe20` `0x6ffdfbc0` — budget-edge seeds differing only in
liveness-elided dead-flag images (CF/OF/PF/SF/ZF at 20001-insn boundaries;
`0x6ffcbe20` folds a proven-UNSAT `add` record after `0x6ffcbe35`).
RECORD-ARTIFACT ord 494 `0x6ffcd600` (seed 1: `shr` @ `0x6ffcd60d`, ZF
requires 0, record claims 1 — FLAG_POLICY.md theorem).
DIVERGED, explained: ord 492 `0x6ffcd5a0` (seed 0: `shr` @ `0x6ffcd5c1`,
PF/SF claim 1, oracle 0) — 12-seed diagnosis: seeds 1/4 are policy-proven
UNSAT records at the SAME producer, seeds 0/5/6/7 repeat the same-site
flag-image-only mismatch (stream-identical), 6/12 complete clean — the
same stale lifted flag-record class, the 4-seed window landing on seeds
where the policy's conservative guards do not fire (`__chkstk` boundary
precedent); zero pc/register/write/call differences — a flag-record emit
defect, not a function-semantics divergence. Reruns `stormw1-run2/-run3`
reproduce run 1 exactly (62/62 verdicts and per-seed outcomes).

## Delta vs the Game.exe corpus

| scope | rows | VERIFIED | UNTRI | R-ART | DIV | U-OPS |
|---|---|---|---|---|---|---|
| Game.exe corpus (round 5, unchanged) | 530 | 479 (90.4%) | 37 | 1 | 9 (classified) | 4 |
| Storm corpus before (storm+crypto) | 38 | 38 | 0 | 0 | 0 | 0 |
| storm-widen1 (this lane) | +62 | +55 | +5 | +1 | +1 (classified) | 0 |
| Storm corpus after | **100** | 93 | 5 | 1 | 1 | 0 |
| combined roll-up | **670** | 611 | 43 | 2 | 10 | 4 |

Reproduce: `build/glm2-storm-module-difftest/` — sandbox reflink, census
(project `storm114b-b24`), `select_storm.py` -> filtered export,
`scale.py prepare --name storm-widen1 --meta-json
build/glm2-difftest-scale/storm_meta_raw.json`, `run.py --funcs all
--seeds 4 --jobs 3 --cache-dir "" --prefix 20001` (runs 1-3). Limitations:
isolated bodies under the harness stub policy; the DIVERGED row is
bounded prefix evidence (classified); ordinal names are NOT from the
binary. `make poc test runtime`, `python3 tools/repo_guard.py tree` green.
