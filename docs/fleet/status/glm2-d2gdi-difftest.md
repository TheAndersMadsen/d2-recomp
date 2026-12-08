# status — glm2-d2gdi-difftest (wave 44, bench #60)

Lane: point the module-agnostic difftest harness at a TWELFTH module —
D2Gdi.dll, the graphics-abstraction module (palette/surface/clip
helpers), directly adjacent to the landed render vertical. LANDED.

1. **Corpus `d2gdi-w1`: 42 new rows** on the real D2Gdi.dll 1.14b
   PC-100x (sandbox reflink, sha256 `8a630729…` == priv, 53,302 B) —
   module fact: exactly **4 export slots** (ordinal base 10000, ALL
   code-bearing, zero named exports, zero empty slots, zero aliases),
   ALL 4 ordinals census-backed (zero census-missing / float-hinted /
   computed-jump / over-400). Five strata, frozen pre-run, no priors
   (first D2Gdi selection; d2win-w1/d2cmp-w1 recipe plus one documented
   sizing extension: nonleaf raised 8 → 14 because a 4-ordinal module
   clears the lane's ≥40-row evidence bar only with a deeper nonleaf
   stratum): ord_leaf = ALL 2 census-leaf ordinals, ord_call = ALL 2
   remaining ordinals (the COMPLETE export surface), small 12 (≤48) /
   medium 12 (≤200) / nonleaf 14 (≤200; no float, no computed jump).
   Census 132 functions / 18 thunks / 30 leaves. Prepared: 42 bodies /
   14,842 ops / 40 distinct ops; 2 BRANCHIND both resolved; 95 imports
   validated.
2. **Verdicts: 39 VERIFIED-IDENTICAL (92.9%) / 3 UNTRIAGED-LIVENESS
   (named) / 0 RECORD-ARTIFACT (function-level) / 0 DIVERGED / 0
   UNSUPPORTED-OPS.** Per stratum: ord_leaf 2/2, ord_call 2/2 (export
   surface 4/4), nonleaf 14/14, small 11/12, medium 10/12. Op-type
   coverage 100% (40/40 distinct ops in VERIFIED rows); mean pass
   coverage 57.8% (8 rows at 100%); 32/42 rows run a seed to function
   end; biggest verified `FUN_6f891c00` (1,286 ops).
3. **The three non-pass rows, all named budget-edge** (zero trace
   divergence): `0x6f896240` (small, 24-insn prefix dead-flag class,
   seeds 0/2/3), `0x6f895020` (medium, 86 ops — seeds 0/2/3
   record-artifact, ALL naming the SAME `cmp` @ `0x6f895021` producer;
   seed 1 runs a 2,562-insn agreeing prefix), `0x6f895f50` (medium,
   604 ops — seed 2 record-artifact `shr` @ `0x6f895f6d`, seed 3
   prefix class, seeds 0/1 pass). Reruns run2/run3 == run1 on all 42
   verdicts AND per-seed outcomes. Probe (`--seeds 8 --prefix 40001`,
   24 pairs): zero seeds land on a semantic-divergence class; every
   record seed keeps its run1 producer site; `0x6f896240`'s seeds 0-3
   byte-stable; one seed (`0x6f895f50` s2) drifts record-artifact →
   untriaged-liveness (placement between adjacent classified buckets,
   not semantics — d2cmp precedent).
4. **1.14d provenance (pre-run, pinned):** no D2Gdi.dll MANIFEST row;
   both 1.14d patch installers carry zero D2Gdi patch.lst targets
   (intake.py scan: 1153 + 215 lines, 0 bad) — a 1.14d install runs
   the base-install 1.14b PC-100x bytes verified here (carryover
   finding now seven DLLs wide).
5. **Delta vs the canonical combined corpus:** canonical 2349 (21
   families) + d2cmp-w1 67 = 2416 combined before; +42 → **2458
   combined after** (2353 V / 22 VD / 60 UNTRI / 20 RA / 2 D
   classified / 1 INC / 0 UNSUP). D2Gdi module corpus 0 → 42.
6. **Gates:** suite 18/18 OK; `make poc test runtime` exit 0;
   `python3 tools/repo_guard.py tree` clean. No shared file touched:
   scale.py/run.py/compare.py/pcodelift.py/export_pcode.py read-only
   all lane (one tool state across runs — the frozen wave-44 state).

NEXT: d2gdi-w2 candidates if the family continues: the 2 float-hinted
non-thunk census bodies (excluded here by the no-float rule) through
the fp80 path, and the remaining 72 census bodies ≥200 insns (max 275).
