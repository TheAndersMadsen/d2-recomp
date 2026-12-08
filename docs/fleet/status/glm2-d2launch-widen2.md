# status — glm2-d2launch-widen2 (wave 44, bench)

Lane: the D2Launch family's second widen round — corpus `d2launch-w3`
takes the ENTIRE named 23-body remainder (chained `--exclude` over ALL
210 landed entries) and CLOSES the module's non-thunk census at
**232/233** with one honest named gap: the computed-jump body
`0x6fa71ba0`, excluded because its BRANCHIND does not resolve.
LANDED.

1. **Corpus `d2launch-w3`: 22 new rows** (15× 201..400 band + 7×
   over-400) on the real D2Launch.dll 1.14b PC-100x (reflink sandbox,
   sha256 `292ed20df036d6bb…` == priv). Fresh census from persistent
   project `d2launch114b-b44` byte-identical to the frozen one
   (`f867450be370cd8a…`). **Named gap:** `0x6fa71ba0`'s single
   BRANCHIND (`0x6fa71bde`) carries no resolved targets in the p-code
   export — no witnessable flow; the module closes 232/233. Thunks
   (111) out by design; the corpus's 8 jumptables carry 53 resolved
   targets and every one lifts + verifies.
2. **Lifter: live tools/recomp/pcodelift.py sha256 `086f5d1e…`** (the
   fp80 transcendental succession bump; docs/reversing/FP80.md), cited
   in `provenance.json` alongside the lane-local `pcodelift_fp80.py`
   wrapper (sha `3006113e…`; runtime hash `af1cd1bf1699` — moved from
   widen1's `74ee73d9fb69` because other runtime sources landed since;
   the wrapper pin is unchanged). Zero FLOAT_\* p-code ops in the
   corpus — the float question stays closed.
3. **Verdicts: 21 VERIFIED-IDENTICAL (95.5%) / 1 UNTRIAGED-LIVENESS /
   0 DIVERGED / 0 lift-trap / 0 UNSUPPORTED-OPS / 0 RECORD-ARTIFACT.**
   Per stratum: band 14/15, over-400 7/7. The module's largest census
   body `0x6fa86734` (906 insns / 5,050 ops) verifies outright; op
   coverage 37/37 over VERIFIED rows; mean pass coverage 38.6%; 15/22
   run a seed to end. The ONE non-pass row `0x6fa7cfc0` (seeds 2+3)
   agrees 17,502 instructions except elided dead-flag images — the
   LIFTER.md §11 / FLAG_POLICY zero-trace-divergence class. Reruns
   `d2lw3-run2/-run3` == run1 on verdicts AND per-seed outcomes AND
   why-strings.
4. **Probe: `0x6fa7cfc0` × 8 seeds @ prefix 40001** — 5 seeds pass
   outright; seeds 2/3/6 stay UNTRIAGED-LIVENESS (35,002 / 35,002 /
   35,716-insn agreement, same dead-flag class); the 80001 witness
   classifies identically. No fail / RA / flags / lift-trap at any
   cut: budget-edge stable, nothing unexplained.
5. **1.14d provenance re-proven live** (tools/intake.py patch.lst
   parse): classic 1153 + LoD 215 lines, 0 bad, zero D2Launch targets;
   MANIFEST lists no D2Launch.dll — a 1.14d install runs the
   base-install 1.14b bytes verified here.

## Corpus after the lane

| scope | rows | V | VD | UNTRI | RA | D | INC | U |
|---|---|---|---|---|---|---|---|---|
| canonical (refresh-7) | 4637 | 4395 | 48 | 137 | 39 | 16 | 2 | 0 |
| d2launch-w3 (this lane) | +22 | +21 | 0 | +1 | 0 | 0 | 0 | 0 |
| **combined after** | **4659** | 4416 | 48 | 138 | 39 | 16 | 2 | 0 |

D2Launch family 210 → 232 (non-thunk 232/233).

## Verification (all green, see outbox)

- `python3 tests/glm_wave2/d2launch_widen2_test.py` → 24 tests OK,
  **0 skips** (selection recipe + CJ gate both ways, census facts +
  23-VA remainder pin, lifter-sha pin, zero landed overlap, verdict
  table, per-stratum verdicts, UL seed pins, jumptable recovery,
  op coverage 37/37, rerun x2, probe @40001+@80001, delta + closure)
- fresh corpus runs 1-3 identical recipe (prefix 20001, seeds 4, jobs
  3, cache off, fp80 wrapper) + probe-seeds8 @40001 + witness @80001
- `make poc test runtime` → exit 0
- `python3 tools/repo_guard.py tree` → clean (sandbox bytes gitignored)

No git writes, no boot, priv/ read-only; shared tools untouched
(scale/run/compare/pcodelift/export_pcode read-only; the fp80 wrapper
is a lane-local copy under build/glm2-d2launch-widen2/). Artifacts
under build/glm2-d2launch-widen2/ (gitignored; sandbox is a reflink).
