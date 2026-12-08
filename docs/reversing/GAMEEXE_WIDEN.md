# GAMEEXE_WIDEN — the gameexe114d selection widened 24 → 96, stratified

[GAMEEXE_CORPUS.md](GAMEEXE_CORPUS.md) selection widened with the landed
comparator verdicts (glm2-compare-fixes). Same harness, seeds 0–3, jobs 3,
`--cache-dir ""`; lifter/runtime `80b31ae068ee` (binary64) / `c9af814f8000`
(fp80). No boot, no git writes, `priv/` read-only; game-derived artifacts
stay under gitignored `build/glm2-gameexe-widen/`.

## Result — gameexe roll-up (corpus 24 + widen 96)

| module / stratum | functions | VERIFIED-IDENTICAL | UNTRIAGED-LIVENESS | DIVERGED | UNSUPPORTED-OPS |
|---|---|---|---|---|---|
| gameexe114d (prior corpus) | 24 | 21 | 3 | 0 | 0 |
| widen: small (24) | 24 | 23 | 0 | 1 | 0 |
| widen: medium (52) | 52 | 47 | 5 | 0 | 0 |
| widen: float (12, fp80-standalone) | 12 | 7 | 0 | 1 | 4 |
| widen: non-leaf (8) | 8 | 7 | 1 | 0 | 0 |
| **widen total** | **96** | **84** | **6** | **2** | **4** |
| **gameexe total** | **120** | **105 (87.5%)** | **9** | **2** | **4** |

84/96 widen functions VERIFIED-IDENTICAL; no divergence traced to a lifter
defect. Coverage: 56.0% mean (binary64), 61.8% (fp80). Per-function table:
`build/glm2-gameexe-widen/widen_tables.md`.

## Stratified selection (scale.py select, frozen census, disjoint)

Census reused from the corpus lane (13,048 fns); four deterministic
invocations, each `--exclude`ing the prior 24 and the earlier strata:

| stratum | select flags | picks | shape |
|---|---|---|---|
| float | `--count 12 --float-count 12 --max-insns 200` | 12 | float-hinted leaves, 25–99 insns |
| small | `--count 24 --max-insns 48` | 24 | leaves 30–48 insns |
| medium | `--count 52 --max-insns 200` | 52 | leaves 13–198 insns |
| non-leaf | `--count 0 --nonleaf 8 --max-insns 200` | 8 | stubbed-call bodies, 197–200 insns |

New in scale.py (selection widening only): `--nonleaf N` reserves N slots
for NON-leaf census candidates — the harness stubs every call out of the
body identically on both sides, so isolated non-leaf bodies verify like
leaves; float-hinted and computed-jump rows stay out. Pool ≤200 insns: 1,083.
Exports: 4 entry-filtered batches of 24 (10 BRANCHIND all resolved; 41,625
ops, 49 distinct ops — the corpus's 35 op-types all reappear); ONE Ghidra
project paid the ~103 s analysis, batches 1–3 reused it; prepare: 96 fns /
88 leaves / 371 import slots.

## The 12 non-pass rows, root-caused

UNTRIAGED-LIVENESS (6; __chkstk-family shape — budget-bound seeds whose
prefix agrees except liveness-elided dead-flag images): medium `0x0042d460`,
`0x00607b90`, `0x004f6f60`, `0x00594740`; non-leaf `0x00427bb0`, `0x0067b9f0`.
Extended seeds 4–7: four complete all-pass; the others keep 1–2 budget-bound
seeds; same class as the corpus's 3 rows (policy deliberately unrelaxed,
pinned by difftest_recover_test).

UNSUPPORTED-OPS (4; the fp80 exact-mode FIST guard): `0x0047cc90`,
`0x0047cd00`, `0x00683006`, `0x0069d0be`. Binary64 control: these lift, 3 of
4 PASS; `0x69d0be` fails there (FISTP stores `0xff` where the oracle writes
`0x00`). Exact mode is more faithful but narrower.

DIVERGED (2):
- `0x00604fe0` (float, fp80): `reg EAX: expected 0x9c663000 got 0x9c663002`
  — FNSTSW copies the x87 status word; the lifted fp80 model differs in bit 1
  (C1/TOP-adjacent): DT-010 ("x87 TOP field not maintained") surfacing; the
  binary64 approximation masks it. Classify: **reference-vs-fp80 model gap**;
  needs the DT-010 fix, not a comparator change.
- `0x004b7180` (small, binary64): seed 1 prefix divergence "after 0x4b7183:
  PF/SF/OF expected 0 got 1" at the entry `sub esp,8`. Minimal reduction: the
  triple is UNSATISFIABLE for ANY `sub esp,8` under either semantics (SF=1
  forces result ≥ 0x80000000; OF=1 forces the pre-sub operand into
  [0x80000000,0x80000008), whose result has SF=0; CF/ZF agree) — a
  prefix-window record artifact at a budget boundary, not a lifter-emit or
  reference-model divergence; 5/8 seeds pass. Classify: **comparator
  candidate** (proposal below); no compare.py change made or proposed.

fp80 vs binary64 control (12 float rows): 7/1/4 vs 11/1/0 — flips: 3
pass→trap (exact-mode FIST guards), `0x604fe0` pass→fail (DT-010 exposed),
`0x69d0be` fail→trap. Per-function best-of (11/12) is NOT a corpus policy
until run.py has a per-function --x87 choice (proposal).

## Reproduction (explicit opt-in; filtered exports only)

```sh
# 4x scale.py select (flags per the stratum table; each --exclude
# build/glm2-gameexe-corpus/gameexe_entries.txt + earlier stratum files)
$GHIDRA_VENV/bin/pyghidra --project-path /tmp/opencode/ghidra-proj/widen --project-name d2r \
  --verbose priv/game/1.14d/Game.exe tools/ghidra/export_pcode.py \
  O/gameexe_widen_b0_pcode.json $(cat O/widen_batch_00)   # + _b1/_b2/_b3; ~103 s once
python3 tools/recomp/difftest/scale.py prepare --name gameexe114d-widen --pe priv/game/1.14d/Game.exe \
  --meta-json build/glm2-gameexe-corpus/gameexe_meta_raw.json \
  --pcode-json O/gameexe_widen_b{0,1,2,3}_pcode.json --out O/gameexe114d-widen   # O=build/glm2-gameexe-widen
python3 tools/recomp/difftest/run.py --pcode O/gameexe114d-widen/gameexe114d-widen_pcode.jsonl \
  --meta O/gameexe114d-widen/gameexe114d-widen_meta.json --pe O/gameexe114d-widen/inputs/Game.exe \
  --funcs leaf:all,nonleaf:all --seeds 4 --jobs 3 --cache-dir "" --workdir O/widen-run1  # binary64
# float stratum: same run.py, --funcs $(paste -sd, O/stratum_f_float.txt) --lifter O/lifter_fp80.py \
#   --runtime-extra runtime/src/fp80.c --workdir O/widen-run-float
python3 tools/recomp/difftest/scale.py report gameexe114d=build/glm2-compare-fixes/gameexe-run1/report.json \
  gameexe114d-widen=O/widen-merged-fp80/report.json --md O/widen_tables.md
```

## Tests + honesty

`tests/glm_wave2/gameexe_widen_test.py` (12 fast synthetic tests): nonleaf
stratum disjointness/clamping/composition, float-stratum leaf pool, unchanged
leaf behaviour + rejection counts, cmd_select plumbing, exclude-chaining
disjointness, batch partitioning, fp80 variant anchor uniqueness.
Leaf-dominated slice: 120 of 13,048 functions; the non-leaf majority and
mapping/interact-heavy code remain future work. Non-leaf verification is
ISOLATED-BODY evidence: callees stubbed deterministically, not composed.
Float exactness covers 12 of 42 float-hinted leaves; hardware-x87 flag
behaviour unverified; the float headline is the pre-registered fp80 policy.
