# D2GAME_MODULE_DIFFTEST — D2Game.dll as the difftest corpus's third module

Lane glm2-d2game-module-difftest (wave-44 bench #32): the module-agnostic
differential harness (DIFFTEST.md / DIFFTEST_SCALE.md) pointed at
D2Game.dll — the gameplay-logic module, the biggest remaining
verification chunk — beyond Game.exe (530), DSETUP.dll (40) and Storm.dll
(100). **57 new rows** (`d2game-w1`), a first D2Game stratum. Seeds 0–3,
jobs 3, no cache, `--prefix 20001`; real PE reflinked under
`build/glm2-d2game-module-difftest/sandbox/` (sha256 `a9f8f9c014a7…` ==
priv).

**Which D2Game.dll (1.14d provenance).** `priv/game/1.14d/` ships no
D2Game.dll (no MANIFEST row) and both 1.14d patch installers ship zero
D2Game targets (patch.lst scan via tools/intake.py: classic 1153 + LoD
215 lines, 0 bad, **0 d2game targets**) — a 1.14d install runs the
base-install D2Game.dll: the 1.14b PC-100x priv copy, the bytes verified
here. Same provenance shape the storm lane proved for Storm.dll.

**Selection (frozen pre-run; the storm-widen1 recipe minus prior
exclusion — no priors exist in this module).** D2Game.dll 1.14b: image
base 0x6fc60000, ordinal base 10001, 56 export slots, **53 code-bearing
ordinals**, zero named exports; census 2,848 functions / 780 thunks /
178 census leaves / 16 float-hinted / 4 computed jumps; 883 validated
import slots (D2CMP, D2Common, D2Net, Fog, Storm, KERNEL32, USER32,
WINMM). Strata (57): ord_leaf = ALL 10 census-leaf code-bearing
ordinals (≤400 insns, no computed jump); ord_call = 15 banded non-leaf
ordinals; small/medium/nonleaf = 12 leaves ≤48 + 12 leaves ≤200 + 8
non-leaves ≤200 insns (no float, no computed jump); prepared: 34 p-code
leaves / 18,658 ops / 39 distinct ops; 3 BRANCHIND all resolved.

## Result

| category | rows |
|---|---|
| VERIFIED-IDENTICAL | **55 (96.5%)** |
| UNTRIAGED-LIVENESS (named) | 2 |
| RECORD-ARTIFACT | 0 |
| DIVERGED | **0** |
| UNSUPPORTED-OPS | 0 |

Mean pass coverage 58.0%; op-type coverage 100% (39/39 distinct ops in
VERIFIED rows); 45/57 functions have a seed running to the function's
end. UNTRIAGED-LIVENESS: `0x6fcbaaa0` (ord_call stratum; seed 1 folds a
FLAG_POLICY-proven UNSAT `test` record after `0x6fcbaaa6` — stale
dead-write image, stream identical — seeds 0/2 complete, seed 3 is the
prefix dead-flag class) and `0x6fce5940` (medium stratum; seed 2 prefix
dead-flag class PF/SF/ZF, three seeds complete clean). Reruns
`d2w1-run2/-run3` reproduce run 1 exactly (57/57 verdicts and per-seed
outcomes).

## Delta vs the combined corpus

| scope | rows | VERIFIED | UNTRI | RA | DIV | U-OPS |
|---|---|---|---|---|---|---|
| combined corpus before (storm lane roll-up) | 670 | 611 | 43 | 2 | 10 | 4 |
| d2game-w1 (this lane) | +57 | +55 | +2 | +0 | +0 | +0 |
| combined roll-up after | **727** | 666 | 45 | 2 | 10 | 4 |

Reproduce: `build/glm2-d2game-module-difftest/` — sandbox reflink, census
(project `d2game114b-b44`), `select_d2game.py` -> filtered export,
`scale.py prepare --name d2game`, `run.py --funcs all --seeds 4 --jobs 3
--cache-dir "" --prefix 20001` (runs 1-3), `scale.py report` ->
`d2w1_tables.md`. Limitations: isolated bodies under the harness stub
policy; a first stratum of a 2,848-function module, not a whole-module
claim; the two non-pass rows are named, bounded-prefix evidence; export
ordinal names are NOT from the binary (zero named exports). `make poc
test runtime`, `python3 tools/repo_guard.py tree` green.
