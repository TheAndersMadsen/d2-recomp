# ANIMDATA_CONSUMER_DIFFTEST — the AnimData consumer chain in the corpus

Lane glm2-animdata-consumer-difftest (wave-44 bench #37), taking
NTH_SEMANTICS_RE.md PROPOSAL 3: the pinned consumer chain enters the
differential corpus as the 5th Game.exe selection (`animdata-w1`,
**22 new rows**, combined corpus 784 -> **806**). Proven recipe
(STORM_MODULE_DIFFTEST.md / D2GAME_MODULE_DIFFTEST.md): real PE reflinked
under `build/glm2-animdata-consumer-difftest/sandbox/` (sha256
`631066c1649c…` == priv), seeds 0-3, jobs 3, no cache, `--prefix 20001`.
Selection frozen pre-run from census `gameexe_census.json`. Stratum A:
the closed consumer chain, all 10 functions the census supports — lookup
0x66a8f0, duration gate 0x62a710, compose wrapper 0x66a9b0, query
0x66aa80, speed writer 0x66aa20, table getter 0x611d20, loader 0x66a770,
unit record cache 0x620f00, monstats precompute 0x650f00, Units.cpp apply
0x623f50. Stratum B: the 12 smallest census-qualifying neighbors
(insns, entry order) of the chain windows 0x66a600-0x66b000 /
0x62a400-0x62b000 / 0x611c00-0x611e00. Gates: non-thunk, no computed
jump, <= 400 insns, no float hint; disjoint from all 604 landed Game.exe
corpus entries. Prepared: 22 fns / 4,966 ops / 37 distinct ops; 2
BRANCHIND both resolved; 7 p-code leaves; 371 imports validated (3
known IJL11 label diffs, VAs agree).

## Result — 22/22 VERIFIED-IDENTICAL, x3 reruns identical

| verdict | rows |
|---|---|
| VERIFIED-IDENTICAL | **22 (100%)** |
| everything else | **0** |

Mean oracle instruction coverage 74.0%; 8 functions 100% covered; 16 of
22 have a seed running to the function's end. Zero DIVERGED, so the
default flag policy closed everything (no witness upgrades needed).
Op-type coverage 100% (37/37 distinct ops). Denominator: 22 of 13,048
census functions — a pinned-chain lane, not a module claim.

## Data-driven tier — the oracle drives real table bytes

`--cases` mem overlays + `--stub` pins put a REAL AnimData table image —
loader-shaped (NTH_SEMANTICS_RE.md): header+default record page, 256
bucket pointers, the real 160-byte records verbatim (2,563 records,
sha256-pinned) — into lazily mapped pages, with the getter stub pinned to
the table VA and the in-body strlen stub pinned to 8 (passing both fatal
gates AnimTbls.cpp 217/218). Fixtures are emitted by the lane test
(`--emit-fixtures`) from `data\global\AnimData.d2` via the landed parser
conventions; runs `dd-66a8f0` (4 authored names: duplicate first-match,
unique hit, lowercase uppercased in place, miss), `dd-66aa80-hit/-miss`,
`dd-62a710` (45-on-miss + the type assert) and `dd-66a9b0-miss`
all pass on every seed, stub pins + cases sha256 pinned in each report
meta, reruns identical. Builder-vs-shipped-parser agreement: an embedded
C harness on runtime/src/animdata.c (gcc AND clang) + the Python reader.

## Delta vs the combined corpus

| scope | rows | VERIFIED |
|---|---|---|
| combined corpus before (d2game-widen2 roll-up) | 784 | all non-pass classified |
| animdata-w1 (this lane) | +22 | +22 |
| combined roll-up after | **806** | |

Reproduce: `build/glm2-animdata-consumer-difftest/` — sandbox reflink +
selection.json (`all_entries.txt`), filtered Ghidra export, `scale.py
prepare --meta-json build/glm2-gameexe-corpus/gameexe_meta_raw.json`,
`run.py --funcs all --seeds 4 --jobs 3 --cache-dir "" --prefix 20001`
(runs 1-3), the five `dd-*` runs (case files + stub pins per
manifest.json), `tests/glm_wave2/animdata_consumer_difftest_test.py`.
Limitations: isolated bodies under the harness stub policy — the wrapper
and query see the lookup only as a pinned stub; the gate's division tail
is control-flow-dead in isolation (its frames local is body-zeroed, and a
stub can never write it), so the formula is pinned at the mirrors +
NTH_SEMANTICS_RE level. Not boot/gameplay evidence; suite/gates green.
