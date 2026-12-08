# D2CLIENT_WIDEN4 — both named successor strata in one slice

Lane glm2-d2client-widen4 (wave-44 scale-D2Client): the d2client-widen3
NEXT — the largest clean slice of the remainder, combining BOTH named
successor strata in one frozen selection: the FLOAT strata (`--float-count
7` / `--nonleaf-float 23` — the only untried clean D2Client strata, the
d2common-w2 recipe) + deep-band round 2 (`--nonleaf 88 --max-insns 400`),
chained `--exclude` over ALL landed D2Client rows: 64 w1 + 64 widen2 +
112 widen3 + 6 canonical gated = 246 excluded, no computed jump =
**135 NEW rows** (`d2client-widen4`), 17 leaf + 7 leaf-float + 88
non-leaf + 23 non-leaf-float, 41 plain non-leaves in the deep 201-400
band, zero overlap asserted. Sandbox reflink (sha256 `f9cb265e6bda…` ==
priv); selection frozen pre-run (pools 234 leaves / 7 leaf-float /
23 non-leaf-float / 108 bands). Reuse honored: frozen w1 census; the
persistent Ghidra project `d2client114b-w2` REUSED — filtered export
8 s wall. Prepared: 135 / 86,432 ops / 51 distinct ops / 19 BRANCHIND
all resolved / 1,146 imports. Float rows lift through a private lifter
wrapper (byte-identical to the proven d2common-w2 artifact): float-op
functions x87=`fp80-standalone`, everything else binary64 — control
rows lift exactly like the established corpus. No `--stub` pins needed.

## Result

| category | rows |
|---|---|
| VERIFIED-IDENTICAL | **126 (93.3%)** |
| UNTRIAGED-LIVENESS (named) | 8 |
| RECORD-ARTIFACT (named) | 1 |
| DIVERGED | **0** |
| UNSUPPORTED-OPS | 0 |

Per stratum: leaf 15/17, **leaf-float 7/7**, nonleaf 81/88,
**nonleaf-float 23/23** — the float strata verifies 30/30, zero stub
pins; deep 201-400 band 39/41. Mean pass coverage 50.8% (19 rows at
100%); 110/135 rows run a seed to its sentinel; biggest verified
`FUN_6fba01e1` (1,844 ops); op coverage **51/51 distinct ops inside
VERIFIED rows** (all 12 float-class ops, completing widen3's 39-op set).
Rerun run2 == run1 (verdicts AND per-seed).

**The nine non-pass rows, classified (zero unexplained).** All eight UL
rows carry the standard §11 dead-flag elision signature (pc/register/
write/call identical throughout, images constant to re-convergence).
The one RA at the landed policy: `0x6fae72e0` (212 insns) seed 2 — the
lifted flag record after `0x6fae72e0` (sub) is UNSAT for its own operand
images (CF/OF/PF/SF/ZF; FLAG_POLICY.md); s0/s1/s3 pass. Probe result:
`0x6fadc0a0` (132 insns) is UL at the landed policy but the doubled-
budget probe (`--seeds 8 --prefix 40001`) UPGRADES seeds 0 AND 5 to
**proven RECORD-ARTIFACT** — record after `0x6fadc0b5` (sub) UNSAT: OF
image requires 0, record claims 1 — the mechanical UL->RA upgrade
widen3 PROPOSALS 3 predicted, now witnessed twice. The landed-policy x8
probe: all 64 seeds across the 8 UL rows in {pass, UL, inconclusive} —
zero fail at any seed, any prefix. `0x6fb84050` s1/s2 are inconclusive
(unequal write/call log lengths at the prefix boundary; UL rests on
qualifying s0/s3); leaf ULs: `_memset` (0x6fba1d50), `0x6fadc890`.

## Delta vs the canonical corpus

| scope | rows | V | VD | OR | UL | RA | D | INC | UO |
|---|---|---|---|---|---|---|---|---|---|
| canonical (refresh-37, CANONICAL_TOTALS) | 6099 | 5813 | 70 | 8 | 174 | 31 | 0 | 3 | 0 |
| d2client-widen4 (this lane) | +135 | +126 | 0 | 0 | +8 | +1 | 0 | 0 | 0 |
| combined after | **6234** | 5939 | 70 | 8 | 182 | 32 | 0 | 3 | 0 |

D2Client module: 246 -> **381 rows**, verified 238 -> 364 = **18.47%**
of the 1,971-body census (from 12.08%); zero overlap (all 246 landed
D2Client entries excluded, suite-asserted). Reproduce:
`build/glm2-d2client-widen4/` — select -> export (project reused) ->
prepare -> `run.py --seeds 4 --seed-base 0 --prefix 20001
--lifter pcodelift_fp80.py` x2, probes, tables, `provenance.json`.
Limits: isolated stub-policy bodies, not a whole-module claim. Gates:
suite (18 tests) + make poc/test/runtime exit 0 + `repo_guard tree` clean.