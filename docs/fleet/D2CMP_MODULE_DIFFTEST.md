# D2CMP_MODULE_DIFFTEST — D2CMP.dll as the difftest corpus's ninth module

Lane glm2-d2cmp-difftest (wave-44, the delegated ninth-family slot): the
module-agnostic differential harness pointed at D2CMP.dll — the
animation/CEngine module — beyond Game.exe, DSETUP (40), Storm (179
across w1-w3), D2Game (114), D2Common (1257), D2Win (70), D2Client (64):
**67 new rows** (`d2cmp-w1`), a first D2CMP stratum; sandbox reflink
(sha256 `08535bef41b2…` == priv). D2CMP is the corpus's **8th PE**.

**1.14d provenance.** `priv/game/1.14d/` ships no D2CMP.dll (no MANIFEST
row) and both 1.14d patch installers carry zero D2CMP patch.lst targets
(tools/intake.py scan: 1153 + 215 lines, 0 bad) — a 1.14d install runs
the base-install 1.14b bytes verified here (sixth DLL wide).

**Selection (frozen pre-run; d2win-w1 recipe + one documented
extension).** D2CMP.dll 1.14b: image base 0x6fe10000, ordinal base
10000, 107 export slots — ALL code-bearing, zero named, zero empty; 105
unique VAs (one 3-way alias: ords 10103/10104/10106 -> `0x6fe1ef50`,
deduped lowest-ordinal-wins); 5 ordinals lack a Ghidra function entry
(storm ord-561 class, census filter excludes); 1 over the 400-insn
bound; **1 float-hinted ordinal** (`0x6fe19640`, 87 float insns,
non-leaf) — the no-float rule the w1 census strata always apply extends
to the ordinal strata here. Census 523 fns / 28 thunks / 116 leaves.
Strata (67 bodies): ord_leaf ALL 20 census-leaf ordinals, ord_call 15 banded
non-leaf, small/medium/nonleaf 12+12+8. Prepared: 67 / 29,696
ops / 39 distinct ops; 3 BRANCHIND resolved; 94 imports.

## Result
| category | rows |
|---|---|
| VERIFIED-IDENTICAL | **57 (85.1%)** |
| UNTRIAGED-LIVENESS (named) | 6 |
| RECORD-ARTIFACT (named) | 4 |
| DIVERGED | **0** |
| UNSUPPORTED-OPS | 0 |

Per stratum: small **12/12**, ord_leaf **18/20**, nonleaf **7/8**,
ord_call 12/15, medium 8/12; mean pass coverage 63.9% (18 rows at 100%),
op coverage 39/39, 39/67 run a seed to end. Static-CRT
`_strrchr`/`_strcmp`/`_strlen`/`__aulldiv`/`__aullrem` verified; biggest
verified rows `FUN_6fe1c370` (1,059 B / 1,531 ops), `FUN_6fe17b10` (1,494 ops).
The state-heavy reputation did NOT materialize as divergences:
zero fail/flags/lift-trap — module state reads are deterministic lazy
pages under the stub policy.

**Ten non-pass rows, all classified** (seed pins: outbox + suite).
RECORD-ARTIFACT (FLAG_POLICY: lifted flag record UNSAT for its own
operand images, zero stream differences): `0x6fe1f650` s1, `0x6fe208f0`
s1+s2 (sub @ self), `0x6fe20adb` s0+s1 (sub @ `0x6fe20ade`), `0x6fe1ea00`
s1 (xor @ `0x6fe1ea50`). UNTRIAGED-LIVENESS (no trace divergence —
LIFTER.md §11 dead-flag prefix): `0x6fe1b120` s0, `0x6fe1b1a0` s0
(+RA s3), `0x6fe1fa70` s0, `0x6fe16d50` s2+s3 (+RA s1), `0x6fe194c0`
s0/s1/s3, `_strncpy 0x6fe27580` s2. Reruns run2/run3 == run1 (+ per-seed
outcomes). Probe (`--seeds 8 --prefix 40001`, 80 pairs): zero seeds exit
{pass, UL, RA}; every RA seed keeps its run1 producer site; 3 seeds drift
between adjacent classified buckets — placement, not semantics.

## Delta vs the canonical combined corpus
| scope | rows | VERIFIED | VD | UNTRI | RA | DIV | INC | U-OPS |
|---|---|---|---|---|---|---|---|---|
| canonical (21 families) | 2349 | 2257 | 22 | 51 | 16 | 2 | 1 | 0 |
| d2cmp-w1 (this lane) | +67 | +57 | 0 | +6 | +4 | 0 | 0 | 0 |
| combined after | **2416** | 2314 | 22 | 57 | 20 | 2 | 1 | 0 |

Reproduce: `build/glm2-d2cmp-difftest/` — census (project `d2cmp114b-b44`),
`select_d2cmp.py`, `scale.py prepare --name d2cmp`, `run.py --funcs all
--seeds 4 --jobs 3 --cache-dir "" --prefix 20001` (runs 1-3),
`probe-seeds8`, `scale.py report`. Isolated bodies under the stub policy;
a first stratum, not a whole-module claim; does NOT answer cof-firing-path-re.
Gates: suite (19 tests) + `make poc test runtime` + `repo_guard tree` green.
