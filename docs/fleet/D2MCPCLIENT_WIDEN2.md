# D2MCPCLIENT_WIDEN2 — the D2MCPClient.dll widen round (wave-44 bench)

**Lane:** glm2-d2mcpclient-widen2 (flash, native; launched 2026-10-10;
guard v2 cleared). **Provenance:** D2MCPClient.dll reflink sandbox under
`build/glm2-d2mcpclient-widen2/sandbox/` (sha256 `7d759347355e3f25…` ==
priv == the w1 sandbox, 49,212 B — a 1.14d install runs these
base-install 1.14b bytes, zero patch.lst targets). Census + persistent
project `d2mcpclient114b-b44` reused from `build/glm2-d2mcpclient-difftest/`;
selection frozen pre-run, chained exclusion over ALL 79 w1 entries, zero
overlap (suite-asserted). Wrapper: lane-local `pcodelift_fp80.py` (x87
pick by p-code truth). Lifespan lifter: live `7d15b2ff9b3a98da…` (SHR/SHL
twin flag-record repair; scan-vs-pinned equivalence proven on all 82 rows).

## Result (d2m2-run1..3, prefix 20001, seeds 4, x3 verdict-identical)

| category | rows |
|---|
| VERIFIED-IDENTICAL | 79 |
| ORACLE-REPLEAK (witnessed, classified) | 2 |
| UNTRIAGED-LIVENESS | 1 |
| **total** | **82** |

Zero fail / lift-trap / lift-error / RECORD-ARTIFACT / inconclusive /
UNSUPPORTED-OPS. Mean pass coverage 70.0% (29 rows at 100%); 72/82 run a
seed to function end; op coverage 36/36 in VERIFIED rows. Per stratum:
float **2/2**, cen_nonleaf **78/78**, cen_leaf **1/2**.

**The float question closes CONCLUSIVE module-wide:** the census hint
(2 x87-mnemonic bodies, `0x6fa540eb` 6 + `0x6fa54315` 3 insns) reduces
to ZERO float p-code ops in the candidate export — the wrapper's
p-code-truth rule lifts both binary64 and both verify (the d2gdi-widen2
shape; the fp80 path is prepared but exercised by no row).

**The 2 ORACLE-REPLEAK rows** (`0x6fa51fe0` s0-2, `0x6fa520b0` s0-3) are
the w1-named `EMU-REP-FLAG-LEAK` oracle class under the landed comparator
rule (`--oracle-repleak verified`): first divergence at the MSVC inline
block-copy tail `cmp edx,0xffff / rep movsb / jb`, witnessed at jb sites
`0x6fa52070` / `0x6fa52124` — byte-identical `81 FA / F3 A4 / 72` in the
REAL bytes at site−8 (suite-asserted); 8 of the module's 10 tail copies
are now pinned across w1+w2.

**The 1 UL row** `0x6fa544e0` (cen_leaf): the §11 budget-edge dead-flag
prefix class — stream identical, differing images are elided dead flag
writes; holds UL at 8 seeds / 40001 (4 seeds close outright, 4 stay).

## Selection + delta

Census remainder after excluding all 79 w1 rows: the largest clean
slice, exhausted (not banded) — float 2, cen_nonleaf 78, cen_leaf 2. Out
of scope: 18 thunks and the ONE unresolved-BRANCHIND body `0x6fa54298`
(a guaranteed loud lift-trap row); zero over-400 / computed-jump remain.

| scope | rows | V | O-REPLEAK | UL | D | UO |
|---|---|---|---|---|---|---|
| canonical refresh-15 | 5704 | — | — | — | — | — |
| d2mcpclient-w2 (this lane) | +82 | +79 | +2 | +1 | 0 | 0 |
| combined after (pre-fold) | **5786** | — | — | — | — | — |

D2MCPClient family corpus 79 → **161 non-thunk bodies of 162** — census
CLOSED except the single named unresolved-BRANCHIND gap `0x6fa54298`
(the d2launch-widen2 CJ-gap shape; closing it needs harness jump-table
support, not a re-run). Refresh successor folds the 55th family.

## Gates

`python3 tests/glm_wave2/d2mcpclient_widen2_test.py` (11 tests OK);
`make poc test runtime` (exit 0); `python3 tools/repo_guard.py tree`
(clean). Reproduce: `build/glm2-d2mcpclient-widen2/` — `select_widen2.py`,
`d2m2_pcode_cand.json`, prepared `d2m2/`, `d2m2-run1{,b-realenv,2,3}/`,
`probe-seeds8/`, `d2m2_tables.md`, `provenance.json`.

## SUPERSEDED (2026-10-10, root BRANCHIND closure): `0x6fa54298` verifies

The named gap above was a selection-policy artifact: the body was
ALREADY in the module export — only the selection skipped it. Probed
as-is: pass 4/4 seeds (emu=ok, lifted=ok), x2 stable, on lifter
7d15b2ff. The two BRANCHINDs are IAT tail-jumps
(`jmp [0x6fa570f4]` / `jmp [0x6fa570f0]`). **D2MCPClient census:
162/162 FULLY CLOSED**; the proposed jump-table harness capability
lane is unnecessary. Evidence: docs/fleet/BRANCHIND_CLOSURE.md;
canonical refresh-18 (d2mcpclient-iat).
