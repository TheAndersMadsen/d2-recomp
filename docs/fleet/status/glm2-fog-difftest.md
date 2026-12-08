# status — glm2-fog-difftest (wave 44, bench #62 r2)

Lane: point the module-agnostic difftest harness at Fog.dll (the
roster's thirteenth module family, the corpus's 11th distinct PE) —
Blizzard's utility layer (file/registry/mpq-adjacent helpers).
Relaunch r2: the first instance (bench #61) died to the GLM rate limiter
before writing anything. LANDED.

1. **Corpus `fog-w1`: 96 new rows** on the real Fog.dll 1.14b PC-100x
   (sandbox reflink, sha256 `896f09a2…` == priv, 176,180 B) — module
   facts: 237 export slots, zero empty; **228 code-bearing ordinals**
   (10000-10227 contiguous) + **9 named DATA exports** (ords 10228-10236,
   .rdata globals — the first family whose only export names are data
   symbols; zero named CODE exports); 211 unique code VAs (17 surplus
   rows are intra-table aliases: one VA under 13 ords, two under 3, one
   under 2); 3 census-missing ordinals (10134/10207/10214, the storm
   ord-561 class); 4 float-hinted ordinal rows; zero computed jumps; 1
   over the 400-insn bound. Five strata, frozen pre-run, no priors (the
   d2win-w1 recipe plus the d2cmp/d2net no-float extension of the
   ordinal strata): ord_leaf = ALL 51 unique census-leaf ordinal VAs
   (68 leaf rows, aliases re-pick), ord_call 15 banded non-leaf,
   small 12 / medium 12 / nonleaf 8. Census 599 functions / 36 thunks /
   125 leaves (Ghidra persistent project `fog114b-b44`). Prepared: 96
   bodies / 35,884 ops / 40 distinct ops; 3 BRANCHIND all resolved;
   163 imports validated.
2. **Verdicts: 83 VERIFIED-IDENTICAL (86.5%) / 11 UNTRIAGED-LIVENESS
   (named) / 1 RECORD-ARTIFACT (FLAG_POLICY, named) / 1 INCONCLUSIVE
   (HL-003, named) / 0 DIVERGED / 0 UNSUPPORTED-OPS.** Per stratum:
   ord_leaf 41/49, ord_call 13/15, small 11/12, medium 11/12, nonleaf
   7/8. Op-type coverage 100% (40/40 distinct ops in VERIFIED rows);
   mean pass coverage 71.3% (36 rows at 100%); 69/96 run a seed to
   function end. Static-CRT verified: `__alldiv`/`__allrem`/
   `__aulldiv`/`__aullrem`/`_strrchr`/`_strlen`/`_strchr`.
3. **The 13 non-pass rows, all named classes.** RECORD-ARTIFACT
   `0x6ff62b60` (ord 10149): seed 3's lifted `sub` record after the
   function's own entry UNSAT for its own operand images (CF/OF/PF),
   stream identical; seeds 0-2 pass. INCONCLUSIVE `0x6ff6d130` (ord
   10052): all 4 seeds the deterministic HL-003 oracle `fault-esp @
   0x6ff6d629` (the d2win class, here on every seed). The 11
   UNTRIAGED-LIVENESS rows are the budget-edge dead-flag class (1-3
   seeds each), including static-CRT `_strncpy` (medium) and `_memset`
   (small, 24-insn prefix) — the same CRT pair D2Win saw budget-edge.
   Doubled-budget probe (13 rows x 8 seeds x prefix 40001 = 104 pairs):
   ZERO fail/flags/lift-trap seeds; `0x6ff71880` (ord 10189) flips UL →
   the record class at 8 seeds (7/8 UNSAT `sub` records at its OWN
   entry, the d2common `0x6fdc8ed0` shape); `0x6ff70990` gains passing
   seeds. Reruns run2/run3 == run1 on all 96 verdicts AND per-seed
   outcomes.
4. **1.14d provenance (pre-run, pinned):** no Fog.dll MANIFEST row;
   both 1.14d patch installers carry zero Fog patch.lst targets
   (intake.py scan: 1153 + 215 lines, 0 bad) — a 1.14d install runs
   the base-install 1.14b PC-100x bytes verified here (the carryover
   finding: storm, d2game, d2common, d2win, d2client, d2cmp, d2net,
   d2gdi, now Fog).
5. **Delta vs the canonical combined corpus:** canonical 2349 (21
   families) + d2cmp-w1 67 + d2net-w1 63 + d2gdi-w1 42 = 2521 combined
   before; +96 → **2617 combined after** (2496 V / 47 VD / 43 UNTRI /
   27 RA / 2 D classified / 2 INC / 0 UNSUP). Fog module corpus 0 → 96.
   d2common-w3 was in flight at lane time and is NOT folded.
6. **Gates:** suite 18/18 OK; harness regression 23/23 OK (no shared
   tool touched); `make poc test runtime` exit 0;
   `python3 tools/repo_guard.py tree` clean (sandbox bytes gitignored).

NEXT: a `fog-widen2` if the family continues: the 4 float-hinted
ordinal rows through the fp80 path (d2common-widen2 recipe), the 3
census-missing ordinals via Ghidra re-creation, and the 152-row
non-leaf ordinal pool beyond the 15 banded picks.
