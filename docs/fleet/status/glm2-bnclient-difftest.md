# status — glm2-bnclient-difftest (wave 44, bench)

Lane: point the module-agnostic difftest harness at Bnclient.dll (the
roster's fourteenth module family, the corpus's 12th distinct PE) —
Blizzard's Battle.net client module (the C++ `BNGatewayAccess`
gateway/realm-list surface plus COM `QueryInterface`). LANDED.

1. **Corpus `bnclient-w1`: 54 new rows** on the real Bnclient.dll 1.14b
   PC-100x (sandbox reflink, sha256 `e72b6065…` == priv, 118,841 B) —
   module facts: image base 0x6ff20000, **ordinal base 1 (the corpus's
   first)**, 23 export slots, zero empty, **23 named CODE exports** (the
   mangled `BNGatewayAccess` method set + `QueryInterface`; the mirror
   image of Fog's named-DATA-only table), 23 unique code VAs (zero
   aliases), zero census-missing ordinals / float-hinted rows / computed
   jumps, 1 ordinal (21 `UpdateGatewaysFromIni`) over the 400-insn bound.
   The eligible export surface is FULLY selected: ord_leaf = ALL 7
   census-leaf ordinals, ord_call = ALL 15 eligible non-leaf rows (banded,
   pool exhausted), plus small/medium/nonleaf 12+12+8. Census 347
   functions / 47 thunks / 65 leaves (Ghidra persistent project
   `bnclient114b-b44`). Prepared: 54 bodies / 18,463 ops / 38 distinct
   ops; zero BRANCHIND; 141 imports validated.
2. **Verdicts: 52 VERIFIED-IDENTICAL (96.3%) / 2 UNTRIAGED-LIVENESS
   (named) / 0 RECORD-ARTIFACT / 0 INCONCLUSIVE / 0 DIVERGED /
   0 UNSUPPORTED-OPS.** Per stratum: ord_leaf 7/7, small 12/12, nonleaf
   8/8, ord_call 14/15, medium 11/12. Op-type coverage 100% (38/38
   distinct ops in VERIFIED rows); mean pass coverage 68.4% (15 rows at
   100%); 46/54 run a seed to function end. Export surface 21/22 selected
   ordinals verified (`Load`/`Unload`, `DNS`/`Name`/`Nth`/`Realm`,
   `CurGateway`/`SetCurGateway`/`NumGateways`, the three list builders,
   `GetSystemTimeZone`/`GMT`, `FindKey`/`FindSection`, `SkipEOL`/
   `SkipToEOL`, `WriteDefaultGatewayList`, `operator=`, `QueryInterface`).
   Static-CRT `__aulldiv`/`__aullrem`/`_strchr`/`_strlen`/`_strrchr`
   verified.
3. **The 2 non-pass rows, both named budget-edge dead-flag rows
   (LIFTER.md §11), one seed each:** `0x6ff247b0` (`PickClosestZone`,
   ord 15, seed 0; 19,444-insn prefix) and `0x6ff2beb0` (`_strncpy`,
   medium, seed 2 — the SAME static-CRT body D2Win/D2Client/D2Gdi/Fog saw
   budget-edge). Reruns run2/run3 == run1 on all 54 verdicts AND per-seed
   outcomes. **Doubled-budget probe (2 rows × 8 seeds × prefix 40001):**
   `_strncpy` stays in-class (2/8 UL); `PickClosestZone` seed 0 EXITS its
   class — a defined `imul -> OF` image divergence after `0x6ff247da`
   (reference OF=1, lifted 0; the pc/register/memory stream stays
   identical; the dead-flag witness cannot re-converge the OF image
   inside 40,001 insns) — named site, single seed, zero flags/lift-trap
   seeds anywhere. Honest reading: the §11 elision class can reach a
   DEFINED image at 2× budget; the recipe-budget verdict table stands.
4. **1.14d provenance (pre-run, pinned):** no Bnclient.dll MANIFEST row;
   both 1.14d patch installers carry zero Bnclient patch.lst targets
   (intake.py scan: 1153 + 215 lines, 0 bad) — a 1.14d install runs the
   base-install 1.14b PC-100x bytes verified here (the carryover finding:
   storm, d2game, d2common, d2win, d2client, d2cmp, d2net, d2gdi, fog,
   now Bnclient).
5. **Delta vs the canonical combined corpus:** canonical 2678 (25
   families, CANONICAL_CORPUS_REPORT.md) + fog-w1 96 + d2client-widen2 64
   (landed post-canonical) = 2838 combined before; +54 → **2892 combined
   after** (2759 V / 47 VD / 54 UL / 28 RA / 2 D classified / 2 INC / 0
   UNSUP). Bnclient module corpus 0 → 54; 12 distinct PEs in the corpus.
   canonical-refresh-3 was in flight at lane time and is NOT folded.
6. **Gates:** suite 17/17 OK; harness regression 23/23 OK (no shared
   tool touched); `make poc test runtime` exit 0;
   `python3 tools/repo_guard.py tree` clean (sandbox bytes gitignored).

NEXT: a `bnclient-widen2` if the family continues: the 202 non-leaf census
bodies ≤ 200 insns beyond the 8 banded picks, the over-bound ordinal 21
`UpdateGatewaysFromIni` (a two-part lift or the --insn-limit raise), and
the remaining ~280 census bodies (module total 347 fns; only 54 sampled).
