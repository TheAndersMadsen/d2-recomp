# BNCLIENT_MODULE_DIFFTEST — Bnclient.dll as the difftest corpus's fourteenth module

Lane glm2-bnclient-difftest (wave-44 bench): the module-agnostic differential
harness pointed at Bnclient.dll — the Battle.net client module (the C++
`BNGatewayAccess` gateway/realm-list surface plus COM `QueryInterface`) —
beyond Game.exe, DSETUP, Storm, D2Game, D2Common, D2Win, D2Client, D2CMP,
D2Net, D2Gdi and Fog: **54 new rows** (`bnclient-w1`); real PE reflinked
under `build/glm2-bnclient-difftest/sandbox/` (sha256 `e72b6065ae0a6e72…`
== priv, 118,841 B).
**1.14d provenance.** `priv/game/1.14d/` ships no Bnclient.dll (no MANIFEST
row) and both 1.14d patch installers carry zero Bnclient patch.lst targets
(tools/intake.py scan: classic 1153 + LoD 215 lines, 0 bad) — a 1.14d install
runs the base-install 1.14b PC-100x bytes verified here (carryover, 11 wide).

**Selection (frozen pre-run; the d2win-w1/fog-w1 recipe, no priors).**
Bnclient.dll 1.14b: image base 0x6ff20000, **ordinal base 1 — the corpus's
first** — 23 export slots, zero empty: **23 named CODE exports** (the
mangled `BNGatewayAccess` methods + `QueryInterface`; the mirror image of
Fog's named-DATA-only table), 23 unique VAs; zero census-missing ordinals,
float-hinted rows, computed jumps, or aliases; 1 ordinal (21
`UpdateGatewaysFromIni`) over the 400-insn bound. The eligible export
surface is FULLY selected: ord_leaf ALL 7 census-leaf ordinals; ord_call
ALL 15 eligible non-leaf rows. Census 347 fns / 47 thunks / 65 leaves
(Ghidra project `bnclient114b-b44`). Strata (54 bodies): 7+15+12+12+8.
Prepared: 54 / 18,463 ops / 38 distinct; zero BRANCHIND; 141 imports.

## Result

| category | rows |
|---|---|
| VERIFIED-IDENTICAL | **52 (96.3%)** |
| UNTRIAGED-LIVENESS (named) | 2 |
| RECORD-ARTIFACT / INCONCLUSIVE | 0 / 0 |
| DIVERGED | **0** |
| UNSUPPORTED-OPS | 0 |

Per stratum: ord_leaf **7/7**, small **12/12**, nonleaf **8/8**, ord_call
14/15, medium 11/12; mean pass coverage 68.4% (15 rows at 100%), op-type
coverage 38/38 distinct ops in VERIFIED rows, 46/54 run a seed to function
end. Export surface: 21/22 selected ordinals VERIFIED — `Load`/`Unload`,
`DNS`/`Name`/`Nth`/`Realm`, `CurGateway`/`SetCurGateway`/`NumGateways`,
`GetGatewayList`/`GetBattlenetGatewayList`/`GetBattlenetRealmsList`,
`GetSystemTimeZone`/`GMT`, `FindKey`/`FindSection`/`SkipEOL`/`SkipToEOL`,
`WriteDefaultGatewayList`, `operator=`, `QueryInterface`. Static-CRT
`__aulldiv`/`__aullrem`/`_strchr`/`_strlen`/`_strrchr` verified.
**The two non-pass rows** are the budget-edge dead-flag class (LIFTER.md
§11), one seed each: `0x6ff247b0` (`PickClosestZone`, ord 15; seed 0) and
`0x6ff2beb0` (`_strncpy`, medium; seed 2 — the SAME static-CRT body D2Win/
D2Client/D2Gdi/Fog saw budget-edge). Reruns `bnclient1-run2/-run3` == run 1
on all 54 verdicts AND per-seed outcomes. **Doubled-budget probe** (2 rows ×
8 seeds, prefix 40001): `_strncpy` stays in-class; `PickClosestZone` seed 0
EXITS its class — a defined `imul -> OF` image divergence after `0x6ff247da`
(reference OF=1, lifted 0; pc/register/memory stream identical; the dead-flag
witness cannot re-converge inside 40,001 insns) — named, single-seed, §11
elision reaching a defined image at 2× budget; zero flags/lift-trap seeds.
## Delta vs the canonical combined corpus

| scope | rows | V | VD | UL | RA | D | INC | UO |
|---|---|---|---|---|---|---|---|---|
| canonical 25-family table (CANONICAL_CORPUS_REPORT.md) | 2678 | 2565 | 47 | 36 | 27 | 2 | 1 | 0 |
| fog-w1 + d2client-widen2 (landed post-canonical) | +160 | +142 | 0 | +16 | +1 | 0 | +1 | 0 |
| combined before | 2838 | 2707 | 47 | 52 | 28 | 2 | 2 | 0 |
| bnclient-w1 (this lane) | +54 | +52 | 0 | +2 | 0 | 0 | 0 | 0 |
| combined after | **2892** | 2759 | 47 | 54 | 28 | 2 | 2 | 0 |

The two DIVERGED stay the classified pair (storm ord 492, d2common ord
10621); canonical-refresh-3 was in flight and is NOT folded. Reproduce:
`build/glm2-bnclient-difftest/` — census, `select_bnclient.py` -> filtered
export, `scale.py prepare --name bnclient`, `run.py --funcs all --seeds 4
--jobs 3 --cache-dir "" --prefix 20001` (runs 1-3), `scale.py report`.
Gates: `make poc test runtime` exit 0, `repo_guard tree` clean.