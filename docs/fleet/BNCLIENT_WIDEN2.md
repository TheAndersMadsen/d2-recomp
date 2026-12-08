# BNCLIENT_WIDEN2 — the Bnclient.dll widen round (wave-44 bench)

**Lane:** glm2-bnclient-widen2 (flash, native; 2026-10-09; the last
queued widen round — successor to [BNCLIENT_MODULE_DIFFTEST.md](BNCLIENT_MODULE_DIFFTEST.md),
`bnclient-w1`, 54 rows).

**Provenance:** Bnclient.dll reflink sandbox under
`build/glm2-bnclient-widen2/sandbox/` (sha256 `e72b6065ae0a6e72…` ==
priv == the w1 sandbox, 118,841 B); w1's frozen census + persistent
Ghidra project `bnclient114b-b44` reused for this lane's exports;
selection frozen pre-run with the chained `--exclude` over ALL 54 w1
entries — zero overlap, suite-asserted. Wrapper: the lane-local
`pcodelift_fp80.py` pattern (live lifter `7610c85fe06bfbf1…`,
shr-record-repair).

## Result (bnc2-run1..3, prefix 20001, seeds 4, x3 verdict+seed identical)

| category | rows |
|---|
| VERIFIED-IDENTICAL | 229 |
| UNTRIAGED-LIVENESS | 7 |
| **total** | **236** |

Zero fail / flags / lift-trap / UNSUPPORTED-OPS / RECORD-ARTIFACT /
INCONCLUSIVE at the recipe budget. Per stratum: float **3/3**, cen_leaf
**30/33**, cen_nonleaf **196/200**; mean pass coverage 72.8% (94 rows
at 100%); 207/236 run a seed to end; op coverage 38/38 in VERIFIED rows.

**Float question CLOSED conclusive:** all 3 float-hinted bodies
(`0x6ff2bb54`, `0x6ff30c77`, `0x6ff30ea1`) VERIFIED — and carry ZERO
float-arithmetic p-code ops: the census mnemonic hint is x87
environment shuffling lowered to COPY/LOAD/STORE/INT ops (the
wrapper's p-code-truth rule lifted them binary64). Zero
FLOAT_*/INT2FLOAT/TRUNC/ROUND ops module-wide — float-closed like
D2Gdi/D2Launch/D2gfx.

**Selection** (frozen pre-run): census remainder after excluding all
54 w1 rows; band EXHAUSTION — `float` = ALL 3 float-hinted bodies not
in w1, `cen_leaf` = ALL 33 remaining clean leaves <= 400 insns,
`cen_nonleaf` = ALL 200 remaining clean non-leaves; out of scope:
`0x6ff30e24` (unresolved BRANCHIND x2), the 9 over-400 non-thunk
bodies, 47 thunks. The eligible export surface is exhausted by w1
(ALL 7 census-leaf + ALL 15 eligible non-leaf ordinals; ord 21 over
the 400-insn bound stays out, as in w1).

## The 7 named UL rows (§11 budget-edge liveness, no trace divergence)

`0x6ff21f90` / `0x6ff2acd0` / `0x6ff2b240` / `0x6ff2d8c2` /
`0x6ff2ef29` / `0x6ff2fd50` (`_memset`) / `0x6ff31180` — every
differing seed is the §11 dead-flag prefix class (identical pc/
register/memory/call streams; constant flag images re-converge);
`_memset` joins w1's `_strncpy` as the static-CRT budget-edge body
class. One folded RA seed at recipe budget: `0x6ff2b240` seed 3
(FLAG_POLICY stale dead-write image at `cmp` `0x6ff2b241`; row stays
UL on its liveness-witnessed seeds). Probe (7 rows x 8 seeds, prefix
40001): EVERY row stays in-class — zero exits, zero new machinery
seeds; `0x6ff2b240` gains RA seeds 4/6 at the same site (probe
evidence, not folded).

## Canonical fold

refresh-11 base (50 families) = 5,140 rows (4885 V + 53 VD + 6
ORACLE-REPLEAK + 146 UL + 41 RA + 6 D + 3 INC). bnclient-w2 folds
+236 (229 V / 7 UL) -> **5,376 rows / 51 families** pre-fold; Bnclient
family corpus 54 -> 290 of the module's 300 non-thunk census bodies.

## Gates

`python3 tests/glm_wave2/bnclient_widen2_test.py` — OK (20 tests);
`make poc test runtime` — exit 0; `python3 tools/repo_guard.py tree` — clean.
