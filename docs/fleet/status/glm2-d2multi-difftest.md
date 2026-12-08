# status — glm2-d2multi-difftest (wave 44 bench, r2 finalize)

Lane: point the module-agnostic difftest harness at D2Multi.dll — the
multiplayer module (session / realm-list / chat-routing helpers behind a
COM-style export shell), a first D2Multi selection. History: the delegated
first instance landed docs/fleet/D2MULTI_MODULE_DIFFTEST.md but died before
suite/status/outbox (restart churn, roster line "PARTIAL ... Requeue"); this
r2 verified every prior artifact independently, added a fresh run4, fixed
the doc's delta fold, and landed the missing three files. LANDED.

1. **Corpus `d2multi-w1`: 41 new rows** on the real D2Multi.dll 1.14b
   PC-100x (sandbox reflink, sha256 `a5d7baf947a9ae47…` == priv, 151,608 B
   — the corpus's 19th distinct PE at the doc's fold scope). Five strata,
   frozen pre-run: ord_leaf = the module's ONE export ordinal
   (`QueryInterface` ord 1 → `0x6fa0e7b0`, a 2-insn census leaf — ordinal
   base 1, NOT the family-typical 10000); ord_call empty (exhaustive
   ordinal surface at 1 row); small 12 / medium 12 census leaves; nonleaf
   16 (raised 8 → 16: a 1-ordinal module clears the ≥40-row bar only with
   the deeper census stratum). Census 324 fns / 122 import thunks / 31
   non-thunk leaves; prepared 41 / 16,159 ops / 37 distinct ops; 1
   BRANCHIND resolved; 213 imports (121 `Ordinal_*` — D2Multi orchestrates
   D2Win + D2MCPClient by ordinal).
2. **Verdicts: 39 VERIFIED-IDENTICAL (95.1%) / 2 UNTRIAGED-LIVENESS
   (named) / 0 row-level RECORD-ARTIFACT / 0 DIVERGED / 0
   UNSUPPORTED-OPS.** Per stratum: ord_leaf 1/1 — the module's entire
   export surface verified; small 10/12, medium 12/12, nonleaf 16/16. Mean
   pass coverage 62.6% (8 rows at 100%), op coverage 37/37, 32/41 run a
   seed to function end. Static-CRT verified: `_strncat`/`_strncpy`/
   `_strrchr`/`_strchr`/`__aulldiv`/`__aullrem`/`_strlen`/`_strncmp` —
   `_strncpy`, budget-edge in five other modules, verifies clean here.
3. **Every non-pass row is classified.** `_memset 0x6fa16310` (seeds 0/2,
   37/33-insn dead-flag prefixes — the static-CRT `_memset` budget-edge
   class, now eight modules wide) and `FUN_6fa12ce0` (seed 0
   RECORD-ARTIFACT: lifted `cmp` record at its own entry `0x6fa12ce1`
   UNSAT for its own PF/SF images, FLAG_POLICY.md class; seed 1 the
   2,562-insn prefix; seeds 2/3 pass). Doubled-budget probe (16 pairs,
   `--seeds 8 --prefix 40001`): zero fail/flags/lift-trap; the record
   seeds (0/4) name the SAME producer. Reruns run2/run3 == run1 on all 41
   verdicts AND per-seed outcomes; fresh independent run4 (this lane) ==
   run1 likewise.
4. **1.14d provenance pinned honestly.** `priv/game/1.14d/` ships no
   D2Multi.dll and both 1.14d patch installers' patch.lst (1153 + 215
   lines, 0 bad) carry ZERO D2Multi targets — a 1.14d install runs the
   base-install D2Multi.dll, the exact bytes verified here (the
   base-install carryover finding, re-proven for this module).
5. **Selection reproducibility.** Re-running `select_d2multi.py` over the
   census + sandbox regenerates selection.json + all five strata files
   byte-identically (sha256-checked); the tracked suite re-derives the
   frozen strata in memory (`test_recipe_reproduces_frozen_selection`).

## Corpus after the lane

Canonical combined corpus 3226 → **3267 unique rows** (3107 VERIFIED / 47
VERIFIED-DEADFLAG / 79 UNTRIAGED-LIVENESS / 30 RECORD-ARTIFACT / 2
classified DIVERGED / 2 INCONCLUSIVE / 0 UNSUPPORTED-OPS; base = canonical
refresh-3 2838 + the seven post-refresh-3 w1 families 388 — d2sound/d2gfx/
d2glide/d2ddraw/d2direct3d/d2launch/bnclient; d2lang/d2mcpclient landed
after the fold moment, NOT folded — the canonical refresh owns the union).
D2Multi module corpus 0 → **41 rows**. Full table:
`build/glm2-d2multi-difftest/d2mu1_tables.md`.

## Verification (all green, see outbox)

- `python3 tests/glm_wave2/d2multi_difftest_test.py` → 20 tests OK
- `python3 tools/recomp/difftest/test_difftest.py` → harness OK (untouched)
- `make poc test` → exit 0; `make runtime` → exit 0 (no C touched)
- `python3 tools/repo_guard.py tree` → clean (sandbox bytes gitignored)

No git writes, no boot, priv/ read-only; run artifacts under
build/glm2-d2multi-difftest/ (gitignored, unique per-run dirs). Tool state
== the frozen wave-44 chain every family ran under, re-verified at r2
(run `20180a04…`, compare `bc4146d6…`, scale `3096995e…`, pcodelift
`fc227259…`, export_pcode `a30aa813…`).
