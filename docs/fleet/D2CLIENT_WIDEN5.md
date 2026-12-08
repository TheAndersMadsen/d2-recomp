# D2CLIENT_WIDEN5 — both named successor strata, each drained

Lane glm2-d2client-widen5 (wave-44 scale-D2Client): the d2client-widen4
NEXT — the largest clean slice of the remainder, BOTH named successor
strata in one frozen selection, each DRAINED to its pool: the wider leaf
band (`--count` over the pool — every remaining qualifying census leaf
<= 400 insns, 217 rows) + deep-band round 3 (every remaining no-float
no-computed-jump non-leaf body in the 201-400 band, 36 rows), chained
`--exclude` over ALL 381 landed D2Client rows (64 w1 + 64 widen2 +
112 widen3 + 135 widen4 + 6 gated; the FLOAT strata EXHAUSTED in
widen4 — `--float-count 0`, so no `--stub` pins) = **253 NEW rows**
(`d2client-widen5`), zero overlap asserted. Sandbox reflink
(`f9cb265e6bda…` == priv); frozen pre-run selection (217-leaf /
0-float pools, 381 excluded, 78 bands; 1,280 shallow non-leaves
0-200 insns remain for a future round). Reuse honored: frozen w1
census; persistent project `d2client114b-w2` REUSED (export 5 s).
Prepared: 253 fns / 42,367 ops / 39 distinct / 11 BRANCHIND resolved /
1,146 imports; fp80 wrapper (byte-identical to the proven d2common-w2
artifact) unchanged; ZERO float-op rows (has_float 0/253).

## Result

| category | rows |
|---|---|
| VERIFIED-IDENTICAL | **246 (97.2%)** |
| UNTRIAGED-LIVENESS (named) | 5 |
| RECORD-ARTIFACT (named) | 1 |
| INCONCLUSIVE (named, HL-003) | 1 |
| DIVERGED | **0** |
| UNSUPPORTED-OPS | 0 |

Per stratum: leaf 215/217, deep 201-400 band 31/36. Mean pass coverage
79.3% (155 rows at 100%); 223/246 passing rows run a seed to its
sentinel; op coverage **39/39 distinct ops inside VERIFIED rows** —
the complete integer set (widen3's exactly; zero float-class ops);
rerun run2 == run1 (verdicts AND per-seed). **The seven non-pass
rows, classified (zero unexplained).** Proven RECORD-ARTIFACT
witnesses (FLAG_POLICY.md): `0x6fad5540` s3 — record after the entry
`sub` UNSAT (ZF requires 0, claims 1), stable x8 @20001; `0x6fb56920` s2 — record after
`0x6fb56986` (xor) UNSAT (PF requires 1 claims 0; ZF requires 1
claims 0), stable x8 at BOTH prefixes (row verdict UL — seeds 1/3 are
§11; verdict = first non-pass seed). Other UL seeds: standard §11
dead-flag elision; two prefix-boundary inconclusives. `0x6fb21640`
(1-insn leaf, one flag-setting `sub esp,0x808`) is INC everywhere —
HL-003: the ORACLE dies (`fault-esp @ 0x6fb21646`) before a usable
reference. Probes: doubled budget (x8 @40001) surfaces **one fail** —
`0x6fb86df0` s3, "prefix divergence: after `0x6fb86e4b`: PF: expected
0 got 1; SF: expected 0 got 1" — producer a MEMORY-form `sub
ecx,[esp+0x2c]`, UNCOVERED in FLAG_POLICY.md ("the policy is inert,
never wrong"): the guard keeps the plain fail; at the landed policy
the same seed is §11 UL — the stale-image window that re-converged
within 20001 insns stops re-converging by 40001. Landed-policy x8:
all 56 seeds in {pass, UL, RA, inconclusive} — **zero fail**.

## Delta vs the canonical corpus

| scope | rows | V | VD | OR | UL | RA | D | INC | UO |
|---|---|---|---|---|---|---|---|---|---|
| canonical (refresh-39, CANONICAL_TOTALS) | 6294 | 5997 | 70 | 8 | 184 | 32 | 0 | 3 | 0 |
| d2client-widen5 (this lane) | +253 | +246 | 0 | 0 | +5 | +1 | 0 | +1 | 0 |
| combined after | **6547** | 6243 | 70 | 8 | 189 | 33 | 0 | 4 | 0 |

D2Client module: 381 -> **634 rows**, verified 364 -> 610 = **30.95%**
of the 1,971-body census (from 18.47%); zero overlap (all 381 landed
D2Client entries excluded, suite-asserted). Reproduce:
`build/glm2-d2client-widen5/` (select -> export -> prepare ->
`run.py --funcs all --seeds 4 --seed-base 0 --prefix 20001 --lifter
pcodelift_fp80.py` x2, probes, tables, `provenance.json`). Limits:
isolated stub-policy bodies, not a whole-module claim. Gates: suite
(18 tests) + make poc/test/runtime exit 0 + `repo_guard tree` clean.
