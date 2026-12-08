# status — glm2-d2mcpclient-widen2 (wave 44, bench; the first widen round)

Lane: take the largest clean slice of the D2MCPClient census remainder —
chained `--exclude` over ALL 79 w1 entries, zero overlap — same recipe +
gates as the other widen2 lanes (D2CMP_WIDEN2 / D2DDRAW_WIDEN2 shape).
LANDED: all four owned deliverables on disk, all gates green.

1. **Corpus `d2mcpclient-w2`: 82 new rows** on the real D2MCPClient.dll
   1.14b PC-100x base install (sandbox reflink, sha256 `7d759347355e3f25…`
   == priv == the w1 sandbox, 49,212 B). Three exhausted strata, frozen
   pre-run: float 2 (ALL float-hinted census bodies not in w1),
   cen_nonleaf 78 (ALL remaining census non-leaves <=400 insns),
   cen_leaf 2. Out of scope: 18 thunks + the ONE unresolved-BRANCHIND
   body `0x6fa54298` (pre-run exclusion — a guaranteed loud lift-trap
   row); zero over-400 / computed-jump bodies remain. Chained exclusion
   over all 79 w1 entries; zero overlap asserted in the suite.
2. **Verdicts: 79 VERIFIED-IDENTICAL / 2 ORACLE-REPLEAK (witnessed,
   classified) / 1 UNTRIAGED-LIVENESS / zero fail, lift-trap,
   lift-error, record-artifact, inconclusive, unsupported-ops.** Per
   stratum: float 2/2, cen_nonleaf 78/78, cen_leaf 1/2. Mean pass
   coverage 70.0% (29 rows at 100%); 72/82 run a seed to function end;
   op coverage 36/36 distinct ops in VERIFIED rows. Runs
   d2m2-run1/-run1b-realenv/-run2/-run3 all verdict- AND per-seed
   identical (x4); probe `probe-seeds8` (1 non-pass row x 8 seeds,
   prefix 40001) keeps the row UL.
3. **Zero unexplained anything.** The 2 ORACLE-REPLEAK rows
   (`0x6fa51fe0` s0-2, `0x6fa520b0` s0-3) are the w1-named
   EMU-REP-FLAG-LEAK oracle class under the landed comparator rule
   (`--oracle-repleak verified`): first divergence at the MSVC inline
   block-copy tail `cmp edx,0xffff / rep movsb / jb`, witnessed at jb
   sites `0x6fa52070` / `0x6fa52124`; the 9-byte tails are
   byte-identical (`81 FA / F3 A4 / 72`) in the REAL bytes at site−8,
   pinned by the suite. The 1 UL row `0x6fa544e0` (cen_leaf) is the
   LIFTER.md §11 budget-edge dead-flag prefix class (stream identical,
   differing images are elided dead flag writes); at 8 seeds / 40001
   four of its seeds' intervals close outright, four stay the class.
4. **The module-wide float question closes CONCLUSIVE:** the census
   float hint (2 x87-mnemonic bodies) reduces to ZERO float p-code ops
   in the candidate export — the lane-local `pcodelift_fp80` wrapper's
   p-code-truth rule lifts both binary64 and both verify. The fp80 path
   is prepared wrapper-side but exercised by no row (the d2gdi-widen2
   zero-float shape). Lifespan lifter: live `7d15b2ff9b3a98da…` (the
   SHR/SHL twin flag-record repair), cited in provenance; scan-vs-pinned
   equivalence proven (run1 scan == env-pinned rerun on all 82 rows).

## Corpus after the lane

D2MCPClient family corpus 79 → **161 non-thunk bodies of 162** — the
census stands CLOSED except the single named unresolved-BRANCHIND gap
`0x6fa54298` (the d2launch-widen2 CJ-gap shape; closing it needs harness
jump-table support, not a re-run). Canonical delta: refresh-15's 5704 →
**5786 rows pre-fold** (+79 V / +2 ORACLE-REPLEAK / +1 UL / zero VD, RA,
D, INC, UO); the refresh successor folds the 55th family. Full tables:
`build/glm2-d2mcpclient-widen2/d2m2_tables.md`.

## Verification (all green, see outbox)

- `python3 tests/glm_wave2/d2mcpclient_widen2_test.py` → 11 tests OK
- `make poc test runtime` → exit 0
- `python3 tools/repo_guard.py tree` → clean (sandbox bytes gitignored)

No git writes, no boot, priv/ read-only; run artifacts under
build/glm2-d2mcpclient-widen2/ (unique per-run dirs; the w1 evidence
tree reused read-only). Shared tools untouched: scale.py/run.py/
compare.py/pcodelift.py/export_pcode.py all read-only; the only lifter
code in play is the lane-local wrapper copy.
