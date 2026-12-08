# D2GLIDE_WIDEN2 — the float stratum, the over-400 bodies, the census close-out

Lane glm2-d2glide-widen2 (wave-44 bench): successor to glm2-d2glide-difftest
(`d2glide-w1`, 41 rows). `d2glide-w2` runs the ENTIRE remaining non-thunk
census of D2Glide.dll 1.14b PC-100x — **176 new rows** in four disjoint
strata tiling w1's remainder exactly (217 non-thunk census bodies − 41 w1 =
176; zero computed jumps remain module-wide). Sandbox PE reflinked (sha256
`042d82ffb52d6da6…` == priv) under `build/glm2-d2glide-widen2/`; same frozen
Ghidra project `d2glide114b-b44`; tool state == w1's (hashes in the
outbox; lifter/runtime `f2afd8c9eddf`).

**Selection (frozen pre-run; exhaustive, no banding, w1-excluded).** `float`
— ALL 27 float-hinted census bodies (5 leaves + 22 non-leaves; 2 are the
over-400 float bodies `0x6f871b20` 542 insns / `0x6f877f80` 526 insns): the
glide vertex/texture math, run under the fp80 wrapper (private lifter variant
regenerated from the landed float-lane writer: `x87="fp80-standalone"` exactly
where the p-code has float ops, binary64 otherwise). `over400` — the one
non-float over-400 body (`0x6f87d8d7`, 417 insns): with float, all 3 over-400
bodies ran. `nonleaf` — the remaining 125 non-float non-leaves ≤ 400 insns;
`leaf` — the remaining 23 non-float leaves. 27+1+125+23 = 176.
## Result

| category | rows |
|---|---|
| VERIFIED-IDENTICAL | **169 (96.0%)** |
| UNTRIAGED-LIVENESS (named) | 7 |
| RECORD-ARTIFACT (row-level) | 0 (1 RA seed inside `0x6f87d1e0`) |
| DIVERGED | **0** |
| UNSUPPORTED-OPS | 0 |

Per stratum: float 25/27, over400 1/1, nonleaf 122/125, leaf 21/23; mean pass
coverage 66.4% (59 rows at 100%); 144/176 run a seed to an end; op coverage
**51/51** distinct ops in VERIFIED rows (14 new vs w1's 37 — the float set).
Exported 176 bodies / 56,854 ops; the 2 unresolved jumptable records in
`0x6f87cbde` (of 37 BRANCHIND ops / 35 resolved) still pass via the
identical out-of-body dispatcher.

**Float stratum (the headline):** 18 of 27 hinted bodies carry real float
p-code (the other 9 are FLD/FSTP-only x87 movement, lifted binary64 like w1
rows). All 11 float op kinds exercised under exact software fp80 —
FLOAT_ADD/SUB/MULT/DIV/EQUAL/LESS/NAN, INT2FLOAT, FLOAT2FLOAT, ROUND, TRUNC —
**17/18 real-float rows pass**, including BOTH over-400 float bodies
(grDrawVertexArray-class math; 93 float insns in `0x6f877f80`).

**The 7 non-pass rows, all named budget-edge dead-flag (streams identical,
LIFTER.md §11 class):** `0x6f87ae98` (s1, 20,001-insn prefix), `0x6f877700`
(s0), `0x6f87b980` (s0/s3; the 16-table switch twin), `0x6f87c1e6` (s0/s1),
`0x6f87c23c` (s0), `0x6f87d1e0` (s0/s1/s3 + **seed 2 RECORD-ARTIFACT**: the
lifted flag record after `cmp 0x6f87d1e1` is UNSAT for its own operand images
— FLAG_POLICY stale-record class), `0x6f87d810` (s1/s3). Reruns
`d2w2-run2/-run3` == run 1 on all 176 verdicts AND per-seed outcomes.
Doubled-budget probe (7 rows, 8 seeds × prefix 40001, 56 seed pairs): **zero
fail/flags/lift-trap anywhere**, deterministic ×2; the ONLY class movement is
`0x6f87d810` seeds 1/3 UL → record-artifact (`sub 0x6f87d813` UNSAT) — named
for the FLAG_POLICY/DEADFLAG owners.

## Delta vs the canonical corpus

The canonical refresh is CONCURRENT to this lane: at lane time it measured
38 families / 3610 rows (3418 VI / 48 VD / 90 UL / 37 RA / 11 D / 2 INC /
4 UNSUP, already folding d2glide-w1) → +176 = **3786**; by landing it had
folded two more families (40 / 3760) → +176 = **3936**. In both snapshots
d2glide-w2 is NOT yet folded; this lane's exact delta is +169 VI / +7 UL /
0 everything else. D2Glide module corpus 41 → **217 = 100% of the
non-thunk census** (the 59 thunks stay excluded by the family recipe).
Reproduce in `build/glm2-d2glide-widen2/`: `select_widen2.py` →
`scale.py prepare --name d2glide-w2` → `run.py --funcs all --seeds 4
--jobs 3 --cache-dir "" --prefix 20001 --lifter pcodelift_fp80.py`
(runs 1-3) → `scale.py report`; probe `--seeds 8 --prefix 40001`.
