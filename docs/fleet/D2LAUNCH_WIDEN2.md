# D2LAUNCH_WIDEN2 — the D2Launch non-thunk census CLOSES (232/233)

Lane glm2-d2launch-widen2 (wave-44 bench): same-family successor to the
landed widen1 round ([D2LAUNCH_WIDEN1.md](D2LAUNCH_WIDEN1.md),
`d2launch-w2`, 169 rows). Second widen round, corpus `d2launch-w3`
(family-round convention): **22 new rows — the ENTIRE named 23-body
remainder**, taken by a chained `--exclude` over ALL 210 landed entries
(w1's 41 + w2's 169; zero overlap, suite-asserted). The one exception
is honest and named: the computed-jump body **`0x6fa71ba0`** — its
single BRANCHIND (`0x6fa71bde`) is **UNRESOLVED** in the p-code export
(`jumptables targets=[] resolved=false`): no witnessable flow, so the
lifter cannot recover the dispatch. **The module's non-thunk census
closes at 232/233**; `0x6fa71ba0` is the permanent named gap. Real PE
reflinked under `build/glm2-d2launch-widen2/sandbox/` (sha256
`292ed20df036d6bb…` == priv); 1.14d carryover re-proven live
(MANIFEST no D2Launch.dll; both patch installers zero D2Launch targets).

**Selection (frozen pre-run; the fresh census from persistent project
`d2launch114b-b44` is byte-identical to w1's frozen one, sha256
`f867450be370cd8a…`):** `band_201_400` = ALL 15 non-leaf bodies in the
201..400-insn band; `over_400` = ALL 7 bodies over the standing
400-insn bound; `cj` = the computed-jump body, gated on BRANCHIND
resolution (verdict: UNRESOLVED → excluded, named). 111 thunks out by
design. Prepared: 22 / 34,423 ops / 37 distinct ops / 251 imports;
**zero FLOAT_\* p-code ops** (the float question stays closed); the
corpus's 8 jumptables carry 53 resolved targets — the big bodies'
switch dispatchers lift and verify.

## Result (seeds 0–3, jobs 3, `--prefix 20001`; fp80 wrapper, lifter 086f5d1e)

| category | rows |
|---|---|
| VERIFIED-IDENTICAL | **21 (95.5%)** |
| UNTRIAGED-LIVENESS (named, zero trace divergence) | 1 |
| DIVERGED / UNSUPPORTED-OPS / RECORD-ARTIFACT | **0 / 0 / 0** |

Per stratum: band_201_400 **14/15** (the UL row `0x6fa7cfc0`), over_400
**7/7**. Mean pass coverage 38.6%; 15/22 run a seed to end; op coverage
37/37 over VERIFIED rows. The module's largest census body
**`0x6fa86734` (906 insns, 5,050 ops) verifies outright**, as do all
seven over-400 bodies and every jumptable-carrying body's dispatch.
**The ONE non-pass row** `0x6fa7cfc0` (307 insns; seeds 2+3) agrees for
17,502 instructions except the CF/PF/SF/ZF images the lifted TU elides
as dead flag writes — pc stream, registers, memory and calls identical
throughout (LIFTER.md §11 / FLAG_POLICY, zero trace divergence). Reruns
run2/run3 == run1 on all 22 verdicts AND per-seed outcomes AND
why-strings. Doubled-budget probe (`0x6fa7cfc0` × 8 seeds @ 40001):
seeds 0/1/4/5/7 **pass outright**; seeds 2/3/6 stay UNTRIAGED-LIVENESS
(35,002 / 35,002 / 35,716-insn agreement, same dead-flag class); the
80001 witness probe classifies IDENTICALLY — never fail / RA / flags /
trap at any cut.

## Delta vs the canonical combined corpus

| scope | rows | V | VD | UNTRI | RA | D | INC | U-OPS |
|---|---|---|---|---|---|---|---|---|
| canonical (refresh-7) | 4637 | 4395 | 48 | 137 | 39 | 16 | 2 | 0 |
| d2launch-w3 (this lane) | +22 | +21 | 0 | +1 | 0 | 0 | 0 | 0 |
| combined after | **4659** | 4416 | 48 | 138 | 39 | 16 | 2 | 0 |

D2Launch family 210 → **232** (non-thunk rows **232/233**; named gap 1
= the CJ body). Reproduce: `build/glm2-d2launch-widen2/` —
`select_d2launch_w3.py` + frozen `selection.json` (incl. the `cj_gap`
gate), `d2lw3_census.json` (fresh, byte-identical), `d2lw3_pcode.json`
(all 23; the BRANCHIND evidence) + `d2lw3_pcode_corpus.json` (the 22
picked), `scale.py prepare --name d2launchw3`, runs 1-3 +
`probe-seeds8` @40001 + `probe-p80001` witness, `pcodelift_fp80.py`
(lane-local wrapper; the REAL tools/recomp/pcodelift.py untouched, live
sha `086f5d1e…` cited in `provenance.json`). Gates: suite + `make poc
test runtime` + `repo_guard.py tree` green.

## SUPERSEDED (2026-10-10, root BRANCHIND closure): `0x6fa71ba0` verifies

The "permanent named gap" above was a census-policy artifact, not a
harness limit. Probed as-is (via the --supplement merge path): pass
4/4 seeds (emu=ok, lifted=ok), x2 stable, on lifter 7d15b2ff. The
BRANCHIND is a vtable tail-jump `jmp dword [eax+0x10]` — the runtime
d2r_dispatch resolves it identically on both sides. **D2Launch
non-thunk census: 233/233 FULLY CLOSED.** Evidence:
docs/fleet/BRANCHIND_CLOSURE.md; canonical refresh-18 (d2launch-cj).
