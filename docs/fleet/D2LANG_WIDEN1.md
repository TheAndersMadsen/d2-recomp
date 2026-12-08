# D2LANG_WIDEN1 — the D2Lang.dll widen round

**Lane:** glm2-d2lang-widen1 (flash, native; launched 2026-10-09; root
late-flush landing after the lane went quiet post-run pre-write).

**Provenance:** D2Lang.dll reflink sandbox under
`build/glm2-d2lang-widen1/sandbox/`; prepared corpus + census reused
from `build/glm2-d2lang-difftest/` (the w1 lane's frozen artifacts);
selection frozen pre-run with chained `--exclude` over ALL 79 w1
entries — zero overlap, asserted in the suite. Generation lifter
`0c082b8abd186a3b…` (pre-repair; the live lifter is now `7d15b2ff…`
the shr-record + SHL-twin succession).

## Result (d2l2-run1..3, prefix 20001, seeds 4, x3 verdict-identical)

| category | rows |
|---|
| VERIFIED-IDENTICAL | 131 |
| UNTRIAGED-LIVENESS | 8 |
| CLASSIFIED DIVERGED | 1 |
| **total** | **140** |

Zero lift-trap / zero UNSUPPORTED-OPS / zero RECORD-ARTIFACT.

## Named non-pass rows

- **0x6fc45f80 (DIVERGED, seed 3):** ZF/OF diverge after `0x6fc45f87`
  (`add eax, ebx` — the ZF/OF record uses a count-independent mux that
  differs from the oracle's result-based computation). The generation
  lifter `0c082b8a…` predates the shr-record repair; a rerun with the
  current lifter `7d15b2ff…` may resolve this row.
- **8 UL rows** (§11 budget-edge prefix class): 0x6fc419a0, 0x6fc43ee0,
  0x6fc44bf0, 0x6fc45f4f, 0x6fc47ba0, 0x6fc4a240, 0x6fc488dd,
  0x6fc419a0.

## Canonical fold

refresh-15 (root): D2LANG_WIDEN1 folds as the 54th family — canonical
5,564 → **5,704 rows / 54 families / 22 PEs**.

## refresh-24 succession (root, 2026-10-10): the UL rows re-witnessed at 3× prefix

The 8 §11 UL rows re-run at prefix 60001 (merged successor
`d2l2-run5/6-succ`, x2 stable, current lifter): **0x6fc419a0 upgrades
UNTRIAGED-LIVENESS → VERIFIED-IDENTICAL** (3 seeds ok/ok + 1
oracle-limit inconclusive). The other 7 keep their UL row verdicts
but with per-seed pass majorities at 60001 (each 3 pass / 1 UL except
0x6fc44bf0 at 1/3). The 0x6fc45f80 fail row is unchanged (pre-repair
generation defect, classification stands). Canonical re-cited to the
successor: 140 rows = 132 V + 7 UL + 1 classified DIVERGED.
