# D2WIN_WIDEN2 — the D2Win.dll non-leaf ordinal band, exhausted

Lane glm2-d2win-widen2 (wave-44 bench #52b): the d2win-difftest NEXT —
take the w1 `ord_call` POOL whole instead of sampling 15 of it: ALL
code-bearing export ordinals whose body is census-backed, non-thunk, no
computed jump, <= 400 insns and NON-leaf. **178 ordinal rows -> 174
unique bodies = 157 NEW rows** (`d2win-widen2`); the 17 rows that
overlap w1 re-verify its independent run. Sandbox reflink under
`build/glm2-d2win-widen2/sandbox/` (sha256 `5db1c83b1f57dbfc…` == priv;
the 1.14d base-install provenance carries over).

**Alias quirk pinned.** All 4 surplus rows of D2Win's 206->202
slot/VA collapse live in this band: `0x6f910900` (3 insns) carries
ordinals 10064/10085/10092/10103/10181. Corpus is keyed by unique body
VA (178 rows run as 174); the alias body passes 4/4 seeds, 100% cov.
Selection frozen pre-run (`select/select_widen2.py`, no banding — the
rule IS the stratum): zero float rows, 5 BRANCHIND resolved; prepared
174 / 33,886 ops / 37 distinct ops / 203 imports; persistent project
`d2win114b-b44` reused (export wall 10 s, no re-analysis).

## Result

| category | rows |
|---|---|
| VERIFIED-IDENTICAL | **167 (96.0%)** |
| UNTRIAGED-LIVENESS (named) | 5 |
| RECORD-ARTIFACT (FLAG_POLICY, named) | 2 |
| DIVERGED | **0** |
| UNSUPPORTED-OPS | 0 |

157 NEW rows: 152 VERIFIED-IDENTICAL (96.8%) + 4 UNTRIAGED-LIVENESS +
1 RECORD-ARTIFACT. Mean pass coverage 71.2% (52 rows at 100%); 126/174
run a seed to function end; op coverage 37/37 in VERIFIED rows. Reruns
`d2w2-run2/-run3` == run 1 on all 174 verdicts AND per-seed outcomes;
the 17 overlap rows == w1 `d2u1-run1` likewise.

**The seven non-pass rows, all classified (zero unexplained).**
RECORD-ARTIFACT (stale dead-write flag records, stream identical —
FLAG_POLICY.md): `0x6f90c380` seeds 0/1 — the SAME row AND producer w1
named (`add @ 0x6f90c3b5`), reproduced; NEW `0x6f90d220` seed 1 (`test
@ 0x6f90d27c`). UNTRIAGED-LIVENESS (budget-edge elided dead-flag
prefixes, LIFTER.md §11): `0x6f90cd40` (0), `0x6f90e8d0` (0/2/3),
`0x6f90cf20` (3), `0x6f913c70` (1), `0x6f90f5d0` (0/2); its seeds 1/3
are the documented HL-003 oracle class — `fault-esp @ 0x6f90f760`, the
exact recurring site w1 recorded; named, not re-litigated. Probe
(`--seeds 8 --prefix 40001`): no seed exits its class; every RA names
the SAME two producers; the HL-003 site is unchanged (1/3/7, oracle).

## Delta vs the combined corpus

| scope | rows | VERIFIED | VD | UNTRI | RA | DIV | INC | U-OPS |
|---|---|---|---|---|---|---|---|---|
| canonical (17 families) | 958 | 892 | 22 | 31 | 11 | 1 | 1 | 0 |
| d2common-w1 + d2common-w2 | +1257 | +1237 | 0 | +15 | +4 | +1 | 0 | 0 |
| d2win-w1 + d2client-w1 | +134 | +128 | 0 | +5 | +1 | 0 | 0 | 0 |
| combined before | **2349** | 2257 | 22 | 51 | 16 | 2 | 1 | 0 |
| d2win-widen2 NEW (this lane) | +157 | +152 | 0 | +4 | +1 | 0 | 0 | 0 |
| combined after | **2506** | 2409 | 22 | 55 | 17 | 2 | 1 | 0 |

(Combined-before == the landed canonical refresh: 2349 / 21 families, same split; lane 22.)

**Ordinal closure.** 23 leaf ordinals (w1) + 178 non-leaf rows (this
lane) = 201 of 206 slots witnessed; the 5 unseen are 2 census-missing
(10056/10059), 1 thunk, 2 over-400 bodies — nothing cheap remains.

Reproduce: `build/glm2-d2win-widen2/` — `select_widen2.py` ->
`d2w2_pcode.json`, `scale.py prepare --name d2win`, `run.py --funcs
all --seeds 4 --jobs 3 --cache-dir "" --prefix 20001` (runs 1–3),
`probe-seeds8/`, `scale.py report` -> `d2w2_tables.md`, `provenance.json`
(frozen wave-44 tool state). Limits: isolated stub-policy bodies. Gates: suite + make poc test runtime + repo_guard tree.
