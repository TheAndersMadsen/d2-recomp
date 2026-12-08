# D2CLIENT_WIDEN2 — the D2Client.dll wide non-leaf band

Lane glm2-d2client-widen2 (wave-44 bench #62b): the d2client-difftest
NEXT — a wide NON-LEAF census band via `scale.select_candidates` (the
gameexe-widen recipe) over the frozen w1 census, chained `--exclude`
over the w1 corpus: 12 leaf + 52 non-leaf rows <= 200 insns, no float,
no computed jump = **64 NEW rows** (`d2client-widen2`), disjoint from
w1 (zero overlap asserted). Sandbox reflink under
`build/glm2-d2client-widen2/sandbox/` (sha256 `f9cb265e6bda…` == priv;
1.14d base-install provenance carries over, suite re-asserted).
Selection frozen pre-run: 270 qualifying leaves, 64 w1 entries
excluded, non-leaf pool 1,423 (the NEXT's "biggest pool"); the wiped
/tmp project forced one re-analysis (`d2client114b-w2`, 88 s). Prepared:
64 / 38,831 ops / 39 distinct ops / 8 BRANCHIND resolved / 1,146 imports.

## Result

| category | rows |
|---|---|
| VERIFIED-IDENTICAL | **59 (92.2%)** |
| UNTRIAGED-LIVENESS (named) | 5 |
| RECORD-ARTIFACT | 0 |
| DIVERGED | **0** |
| UNSUPPORTED-OPS | 0 |

Per stratum: leaf **12/12**, nonleaf **47/52**; mean pass coverage
51.6% (5 rows at 100%); op coverage 37/39 distinct ops inside VERIFIED
rows (INT_DIV/INT_REM live only in classified-UL bodies — 39/39
corpus-wide); 52/64 rows run a seed to its sentinel; reruns run2/run3
== run1 (verdicts AND per-seed outcomes; flag-image pins in the suite).

**The five non-pass rows, all classified (zero unexplained).** Four
standard budget-edge elided dead-flag prefixes (LIFTER.md §11; zero
pc/register/write/call differences): `0x6fb61770`, `0x6fb00b60`,
`0x6fadc940`, `0x6fb70cd0` — per-seed pins in the suite. Fifth
`0x6fb83e70` carries run1 s1/s2 INCONCLUSIVE — the documented HL-003
budget-edge class (unequal write/call log lengths at the prefix
boundary; d2game-widen2 `0x6fc680b0` flavor, d2win fault-esp sibling)
— named, not re-litigated: at doubled budget ALL 8 seeds are
untriaged-liveness, both INCONCLUSIVE seeds resolve clean.

**Probe discipline (the honest surprise).** The `--seeds 8 --prefix
40001` probe surfaced ONE fail: `0x6fadc940` s5, "prefix divergence
after `0x6fadc956`: PF expected 1 got 0" (first cmp's PF-bit
derivation, `INT_EQUAL(INT_AND(x,1),0)`). Boundary probes at
40000/40002 show a PLACEMENT artifact — the astra `0x4b7180` pattern:
s5 is classified UL at both, the fail exists ONLY at exactly 40001;
the 40002 run flips s3 to fail and s1 to record-artifact the same way.
Under the LANDED policy ALL 8 seeds are {pass, untriaged-liveness} —
zero fail at any seed; run1's zero-DIVERGED stands; every probe
verdict named and budget-placed.
## Delta vs the combined corpus

| scope | rows | VERIFIED | VD | UNTRI | RA | DIV | INC | U-OPS |
|---|---|---|---|---|---|---|---|---|
| canonical (21 families) | 2349 | 2257 | 47 | 20 | 22 | 2 | 1 | 0 |
| d2win-widen2 NEW | +157 | +152 | 0 | +4 | +1 | 0 | 0 | 0 |
| d2cmp-w1 | +67 | +57 | 0 | +6 | +4 | 0 | 0 | 0 |
| combined before | **2573** | 2466 | 47 | 30 | 27 | 2 | 1 | 0 |
| d2client-widen2 (this lane) | +64 | +59 | 0 | +5 | 0 | 0 | 0 | 0 |
| combined after | **2637** | 2525 | 47 | 35 | 27 | 2 | 1 | 0 |

Zero overlap possible (distinct module/selection per family; this lane
excludes all 64 w1 entries). Reproduce: `build/glm2-d2client-widen2/`
— `select_widen2.py` -> `d2l2_pcode.json` (`d2client114b-w2`),
`scale.py prepare --name d2client`, `run.py --funcs all --seeds 4
--jobs 3 --cache-dir "" --prefix 20001` (runs 1-3), probes, `scale.py
report`, `provenance.json`. Limits: isolated stub-policy bodies — a
second stratum, not a whole-module claim. Gates: suite (15 tests) +
`make poc test runtime` + `repo_guard tree` — green.