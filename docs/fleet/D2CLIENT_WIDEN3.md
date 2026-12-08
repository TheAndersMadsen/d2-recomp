# D2CLIENT_WIDEN3 — the largest clean slice, deeper band

Lane glm2-d2client-widen3 (wave-44 scale-D2Client): the d2client-widen2
NEXT — the largest clean slice of the remainder by the strata rules,
now at the DEEPER non-leaf band (`scale.select_candidates
--max-insns 400`; the census leaf rule keeps every leaf <= 200 insns,
so the leaf stratum is unchanged while the non-leaf pool gains the
201-400 insn bodies), chained `--exclude` over ALL landed D2Client
rows: 64 w1 + 64 widen2 + 6 canonical gated = 134 excluded, no float,
no computed jump = **112 NEW rows** (`d2client-widen3`), 24 leaf + 88
non-leaf, **56 in the new depth band**, zero overlap asserted.
Sandbox reflink (sha256 `f9cb265e6bda…` == priv; 1.14d base-install
provenance carries over, suite re-asserted). Selection frozen
pre-run: 258 leaves / 134 excluded / 107 bands. Reuse honored: frozen
w1 census; the persistent Ghidra project `d2client114b-w2` REUSED —
filtered export 10 s wall (widen2's forced re-analysis was 88 s).
Prepared: 112 / 89,441 ops / 39 distinct ops / 36 BRANCHIND /
1,146 imports.

## Result

| category | rows |
|---|---|
| VERIFIED-IDENTICAL | **111 (99.1%)** |
| UNTRIAGED-LIVENESS (named) | 1 |
| RECORD-ARTIFACT | 0 |
| DIVERGED | **0** |
| UNSUPPORTED-OPS | 0 |

Per stratum: leaf **24/24**, nonleaf **87/88**, deep 201-400 band
**55/56** (the one non-pass row IS a deep-band body); mean pass
coverage 47.1% (12 rows at 100%); 91/112 rows run a seed to its
sentinel; biggest verified `FUN_6fad4e40` (2,299 ops); op coverage
**39/39 distinct ops inside VERIFIED rows** — widen2's INT_DIV/
INT_REM gap closed by this slice's CRT helpers (`__aullrem`
`0x6fb9f7c0` et al.); rerun run2 == run1 (verdicts AND per-seed).

**The one non-pass row, classified (zero unexplained).**
`0x6fb09500` (216 insns, 988 ops): run1 seed 0 is the standard §11
dead-flag elision UL (CF/PF/SF/ZF; pc/register/write/call identical
throughout, images constant to re-convergence), seeds 1-3 pass. The
doubled-budget probe (`--seeds 8 --prefix 40001`) UPGRADES seed 0 to
a **proven RECORD-ARTIFACT**: the lifted flag record after
`0x6fb09531` (add) is UNSAT for its own operand images (PF: image
requires 0, record claims 1; FLAG_POLICY.md) — the deeper prefix
resolves the stale record as the policy predicts; seeds 1-7 pass.
The landed-policy x8 probe (`--prefix 20001`): ALL 8 seeds {pass,
UL} — zero fail at any seed, any prefix; run1's zero-DIVERGED stands.

## Delta vs the canonical corpus

| scope | rows | V | VD | OR | UL | RA | D | INC | UO |
|---|---|---|---|---|---|---|---|---|---|
| canonical (64 families, CANONICAL_TOTALS) | 5924 | 5643 | 70 | 8 | 169 | 31 | 0 | 3 | 0 |
| d2client-widen3 (this lane) | +112 | +111 | 0 | 0 | +1 | 0 | 0 | 0 | 0 |
| combined after | **6036** | 5754 | 70 | 8 | 170 | 31 | 0 | 3 | 0 |

(COVERAGE_MAP.md cites the same totals with an older UL/RA split,
163/37 — the canonical test's per-row partition is the machine
truth; totals agree: 5,721 verified / 203 non-pass / 0 D.)
D2Client module: 134 -> 246 rows, verified 127 -> 238 = **12.08%** of
the 1,971-body census (from 6.44%). Zero overlap possible: this lane
excludes all 134 landed D2Client entries (suite-asserted).
Reproduce: `build/glm2-d2client-widen3/` — select -> export (project
`d2client114b-w2` reused) -> prepare -> `run.py --seeds 4
--seed-base 0 --prefix 20001` x2, probes, `scale.py report`,
`provenance.json`. Limits: isolated stub-policy bodies, not a
whole-module claim. Gates: suite (15 tests) + `make poc`/`make test`
exit 0 + `make runtime` exit 0 (transiently red mid-lane from the
concurrent rsrc lane's WIP, fixed by them) + `repo_guard tree` clean.
