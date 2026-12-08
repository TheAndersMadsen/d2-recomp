# COVERAGE_MAP.md — per-module census vs canonical corpus (wave-44, integr-B)

## Method

- **Census** = `build/glm2-<lane>/<module>_census*.json`; the denominator is the module's
  full non-thunk body set (`functions` with `thunk=false`; equals `function_count − thunk_count`).
  Duplicate census files per module agree except D2Common (2012 → 2028: newest w3 census used)
  and D2sound (252 → 258: the w2 census used — the one the corpus closed against).
- **Corpus** = `tests/glm_wave2/canonical_corpus_report_test.py` imported read-only
  (importlib): `FAMILIES` (64 families) → `load_family()` → `canonical()` first-verifier
  partition = 5,924 unique rows; the computed combined table equals `CANONICAL_TOTALS` exactly.
- **Matching**: each family's entry-address set is contained in exactly one census's non-thunk
  set (max-overlap match). Pinned exceptions: `dsetup` is Dsetup.dll (its report meta names
  `DSETUP-src.dll` as the PE; no census file exists); fog-w3 carries 2 ordinal VAs outside the
  census (of its 109 rows). `animdata-w1` is a Game.exe family (report meta PE = Game.exe).
- **Verified rows** = pass-class verdicts: VERIFIED-IDENTICAL + VERIFIED-DEADFLAG +
  ORACLE-REPLEAK. **Non-pass** = UNTRIAGED-LIVENESS (UL) / RECORD-ARTIFACT (RA) /
  DIVERGED (D) / INCONCLUSIVE (INC); UNSUPPORTED-OPS is 0 corpus-wide.
  **verified %** = verified rows / census bodies.

## Per-module table

| module | census bodies | corpus rows | verified | verified % | UL | RA | D | INC | notes |
|---|---|---|---|---|---|---|---|---|---|
| Game.exe | 12962 | 728 | 716 | 5.52% | 1 | 11 | 0 | 0 | 10 fams incl. animdata-w1; gated sweep 102 rows = 101 V + 1 §11 UL (0x4f6830) |
| Storm.dll | 800 | 181 | 174 | 21.75% | 6 | 1 | 0 | 0 | 6 fams; gated probe: 2 CJ bodies V, 0x6ffdf230 non-pass (RA + UL seeds) |
| Fog.dll | 563 | 259 | 238 | 42.27% | 15 | 5 | 0 | 1 | family CLOSED 96+54+109 (206/211 ordinal VAs); 2 w3 VAs outside census; INC = HL-003 0x6ff6d130 |
| D2Client.dll | 1971 | 134 | 127 | 6.44% | 7 | 0 | 0 | 0 | w1 + widen2 (disjoint) + gated 6 V |
| D2Win.dll | 459 | 227 | 218 | 47.49% | 7 | 2 | 0 | 0 | widen2's 17 w1-overlap rows owned by w1, verdicts agree |
| D2gfx.dll | 278 | 277 | 269 | 96.76% | 6 | 2 | 0 | 0 | w1 + widen2 + w3 (over-200 bodies) + gated 13 V; 277/278 bodies carry rows |
| D2Lang.dll | 223 | 219 | 210 | 94.17% | 8 | 1 | 0 | 0 | w1 at its verified generation (0 UL there, 2 VD) + widen1 |
| D2Common.dll | 2028 | 1257 | 1237 | 61.00% | 17 | 3 | 0 | 0 | w1 + w2; d2common-w3 UNFOLDED (evidence pruned, not in FAMILIES) |
| D2CMP.dll | 495 | 414 | 381 | 76.97% | 29 | 4 | 0 | 0 | w1 + widen2 (float stratum + census non-leaf) + gated 4 V |
| D2Game.dll | 2068 | 118 | 115 | 5.56% | 0 | 2 | 0 | 1 | w1 + widen2 + gated (clean slice + the 114B hold-out via --cases) |
| D2Launch.dll | 233 | 233 | 221 | 94.85% | 10 | 2 | 0 | 0 | FULLY CLOSED 233/233 incl. CJ probe 0x6fa71ba0 (1 row V) |
| D2Gdi.dll | 114 | 114 | 109 | 95.61% | 5 | 0 | 0 | 0 | census CLOSED 114/114 with w1 + widen2 |
| D2Net.dll | 136 | 136 | 131 | 96.32% | 5 | 0 | 0 | 0 | census CLOSED 136/136 with w1 + widen2 |
| D2sound.dll | 258 | 258 | 248 | 96.12% | 9 | 1 | 0 | 0 | census CLOSED 258/258; w2 = first end-to-end closed census (fp80 path) |
| D2Glide.dll | 217 | 217 | 207 | 95.39% | 10 | 0 | 0 | 0 | census CLOSED 217/217 with w1 + widen2 |
| D2DDraw.dll | 166 | 163 | 158 | 95.18% | 5 | 0 | 0 | 0 | widen2 carries 4 VD; 3 bodies without corpus rows |
| D2Direct3D.dll | 218 | 218 | 207 | 94.95% | 11 | 0 | 0 | 0 | census CLOSED 218/218 = every non-thunk body |
| Bnclient.dll | 300 | 290 | 287 | 95.67% | 2 | 1 | 0 | 0 | ordinal base 1; widen2 verified-deadflag succession adds 6 VD |
| D2MCPClient.dll | 162 | 162 | 157 | 96.91% | 4 | 1 | 0 | 0 | FULLY CLOSED 162/162 incl. IAT probe; all 8 corpus ORACLE-REPLEAK rows live here |
| D2Multi.dll | 202 | 41 | 39 | 19.31% | 2 | 0 | 0 | 0 | one family: COM QueryInterface leaf pool (ordinal base 1, ONE export slot) |
| D2VidTst.exe | 250 | 238 | 232 | 92.80% | 4 | 1 | 0 | 1 | zero-export 1.14b EXE, census strata only; w1 + widen2 + gated 4 V |
| Dsetup.dll | — | 40 | 40 | n/a | 0 | 0 | 0 | 0 | no census file; 40 rows all pass-class (39 V + 1 VD __chkstk) |
| **total** | **24103** | **5924** | **5721** | **23.74%** | **163** | **37** | **0** | **3** | 21 censused PEs; Dsetup's 40 rows have no census denominator |

## Boot-critical call-outs

- **Storm.dll** (loader/provider): 181/800 bodies carry corpus rows, 174 verified — **21.75%**.
  Non-pass 7 (6 UL, 1 RA); the shr-record-repair and deadflag successions hold here.
- **Fog.dll**: 259/563 rows, 238 verified — **42.27%**. Non-pass 21 (15 UL, 5 RA, 1 INC).
- **D2Client.dll**: 134/1971 rows, 127 verified — **6.44%**. Non-pass 7 UL. Zero DIVERGED.
- **D2Win.dll**: 227/459 rows, 218 verified — **47.49%**. Non-pass 9 (7 UL, 2 RA).
- **D2gfx.dll**: 277/278 rows, 269 verified — **96.76%** (near-closed; 1 body untouched).
- **D2Lang.dll**: 219/223 rows, 210 verified — **94.17%**. Non-pass 9 (8 UL, 1 RA).
- **D2Common.dll**: 1257/2028 rows, 1237 verified — **61.00%**. Non-pass 20 (17 UL, 3 RA).
- **D2CMP.dll**: 414/495 rows, 381 verified — **76.97%**. Non-pass 33 (29 UL, 4 RA).
- **D2Game.dll**: 118/2068 rows, 115 verified — **5.56%**. Non-pass 3 (2 RA, 1 INC), 3 VD.
- **D2Launch.dll**: 233/233 rows, 221 verified — **94.85%**, **FULLY CLOSED** (CJ probe closed
  the last BRANCHIND gap). Non-pass 12 (10 UL, 2 RA).
- **Game.exe**: 728/12962 rows, 716 verified — **5.52%**. Non-pass 12 (1 UL, 11 RA); the 102-row
  gated sweep covers every census-gated computed_jump body but the census is 12,962 bodies.

## Aggregate

- Corpus anchor (canonical, reconciled exactly): **5,924 unique rows / 64 families / 22 PEs**;
  5,643 VERIFIED-IDENTICAL + 70 VERIFIED-DEADFLAG + 8 ORACLE-REPLEAK = **5,721 pass-class**;
  non-pass 203 = 163 UL + 37 RA + **0 DIVERGED** + 3 INC (UNSUPPORTED-OPS 0).
- Census denominator: **24,103 non-thunk bodies** across the 21 PEs with census files;
  verified = **23.74%** of census. Corpus rows = 5,924 = 24.6% of census.
- **7 modules FULLY CLOSED** (corpus row set == census non-thunk set): D2Launch 233/233,
  D2MCPClient 162/162, D2Gdi 114/114, D2Net 136/136, D2sound 258/258, D2Glide 217/217,
  D2Direct3D 218/218. 12 modules sit ≥90% verified-of-census.
- The aggregate % is denominator-driven: Game.exe + D2Game + D2Common + D2Client together are
  19,029 of 24,103 bodies (78.9%) and are the four shallowest modules (5.5/5.6/61/6.4%);
  every small/medium DLL is ≥92% or fully closed.

## What "verified" means here (honest statement)

Every number above is **isolated-body difftest evidence under the stub policy**: one function
body at a time, lifted by pcodelift and executed in the harness against a Unicorn oracle over
fixed seeds (generations re-rerun x2/x3 per the family docs), with callees, adapters and
interrupts stubbed. It is **corpus evidence, not integration evidence** — no boot, no
cross-module call graph, no real MPQ/data flow is exercised by these rows. VERIFIED-DEADFLAG
rows pass under the opt-in dead-flag policy; ORACLE-REPLEAK rows pass with the harness oracle's
`rep movsb` flag leak witnessed and frozen as data. UL rows are prefix-budget/liveness-untriaged
(not divergences); RA rows are harness record artifacts; INC rows are no-evidence fault-esp
inputs. Zero DIVERGED and zero UNSUPPORTED-OPS rows survive corpus-wide. Boot-readiness claims
must cite BOOT-* integration docs, not this map.
