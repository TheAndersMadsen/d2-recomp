# FOG_WIDEN2 — Fog.dll's non-leaf ordinal band + census-body pool

Lane glm2-fog-widen2 (wave-44 bench): same-recipe succession to
glm2-fog-difftest — the difftest harness pointed at Fog.dll 1.14b
PC-100x again, into the two untouched pools its predecessor named —
**54 new rows** (`fog-widen2`), Fog module corpus 96 → 150. Sandbox
reflink (sha256 `896f09a25a4f…` == priv); frozen w1 census REUSED.

**Selection (frozen pre-run; w1 filters, chained excludes).** Pools as
w1 defined them, minus ALL 96 w1 entries (zero w1 overlap, asserted in
the suite): the non-leaf ordinal band holds 150 eligible rows (≤400
insns, no computed jump, no float hint, in census, non-thunk), 15 taken
by w1 → **133 remaining, 30 banded picks** (`ord_call2`, one at 216
insns in the 201-400 band); the census non-leaf body pool (≤200 insns,
same filters) holds 370 after the w1 exclusions → **24 banded picks**
(`nonleaf2`). (w1's outbox prose "152 ordinal rows + 379 census bodies"
rounds over alias/float/bound edge rows; exact walk: 150/370.)

## Result (runs 1-3, `--seeds 4 --prefix 20001`, fresh workdirs)

| category | rows |
|---|---|
| VERIFIED-IDENTICAL | **44 (81.5%)** |
| UNTRIAGED-LIVENESS (named) | 5 |
| RECORD-ARTIFACT (FLAG_POLICY, named) | 4 |
| DIVERGED (classified, named) | **1** |
| INCONCLUSIVE / UNSUPPORTED-OPS | 0 / 0 |

Per stratum: ord_call2 25/30 (+3 RA +1 UL +1 D), nonleaf2 19/24 (+4 UL
+1 RA); mean pass coverage 56.0%, op coverage 39/39 distinct ops in
VERIFIED rows; reruns `fog2-run2/-run3` == run 1 on all 54 verdicts AND
per-seed outcomes. **The 10 non-pass rows, all named.** 5 UL
(budget-edge dead-flag prefix class, LIFTER.md §11): `0x6ff61390`,
`0x6ff621b0`, `0x6ff68780`, `0x6ff70770`, `0x6ff7d51e`. 4 RA
(FLAG_POLICY UNSAT record class, as in w1): `0x6ff620f0` (ord 10128),
`0x6ff62a50` (ord 10141), `0x6ff6c480` (ord 10064), `0x6ff67360`
(census body).

**The classified DIVERGED — `0x6ff66330` (ord 10188), seed 3.** The
lifted TU computes `shr ecx,2`'s PF mux at `0x6ff66369` then ELIDES the
PF store: architecturally dead (`rep movsd`/`mov` touch no flags;
`and ecx,3` rewrites PF before any reader — LIFTER.md §11, the elider
working as designed). The oracle defines PF=1 anyway; one pre-state
carries the shl's stale PF=0; everything observable is byte-identical
(21-entry pc stream, GPRs, 19,988 writes, 1 stub call). The automatic
witness needs the interval to close inside the prefix; it stays open at
the last index at ANY budget — the rep copies 0x768f990 dwords (497 MB,
~124M iterations), so even the 7.8M-insn probe ends at the page cap
mid-rep. Probe (80 pairs = 10 rows × 8 seeds × prefix 40001): zero
fail/flags/lift-trap seeds on the 9 UL/RA rows; seed 3 keeps the single
dead PF image at 20001/40001/7.8M, seeds 4-7 pass/pass-prefix/RA.
Pinned.

## Delta vs the combined corpus

| scope | rows | V | VD | UL | RA | D | INC | UO |
|---|---|---|---|---|---|---|---|---|
| canonical refresh-3 (2838) + landed post-refresh-3 (d2sound-w1 86, d2gfx-w1 71, d2glide-w1 41, d2ddraw-w1 54, bnclient-w1 54) | 3144 | 2996 | 47 | 67 | 30 | 2 | 2 | 0 |
| fog-widen2 (this lane) | +54 | +44 | 0 | +5 | +4 | +1 (classified) | 0 | 0 |
| combined after | **3198** | 3040 | 47 | 72 | 34 | 3 (all classified) | 2 | 0 |

In flight, NOT folded: d2sound-widen2, d2direct3d, d2lang r2, d2launch.
Corpus DIVERGED 2 → 3, all named-mechanism; no new semantic divergence.
Reproduce: `build/glm2-fog-widen2/` — `select_fog_w2.py` →
`run_headless.sh -k fog114b-b44 … export_pcode.py fog2_pcode.json <54
entries>` → `scale.py prepare --name fog` → `run.py --funcs all --seeds 4
--jobs 3 --cache-dir '' --prefix 20001` (runs 1-3) → report; probe
`--seeds 8 --prefix 40001`. Shared tools byte-unchanged (`20180a04…`/
`bc4146d6…`/`3096995e…`/`fc227259…`); gates `make poc test runtime`
exit 0, `repo_guard` clean.
