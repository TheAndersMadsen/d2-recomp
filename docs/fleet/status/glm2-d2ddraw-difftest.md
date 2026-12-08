# status — glm2-d2ddraw-difftest (wave 44, bench)

Lane: point the module-agnostic difftest harness at D2DDraw.dll (the
DirectDraw wrapper module — surface management, blit, display-mode
helpers) as the FOURTEENTH module family / the corpus's 12th distinct
PE. First instance; no prior artifacts existed (the roster's earlier
"d2ddraw live" line predates any output — nothing was stashed).
LANDED.

1. **Provenance first (pre-run, pinned):** sandbox reflink of
   `priv/game/1.14b/PC-100x/D2DDraw.dll` (sha256
   `718754ff75cd81f506ede297cf0fb96aa95d663952464f467c2e66a7c49104c4`,
   81,976 B, sandbox == priv). The 1.14d MANIFEST lists no D2DDraw.dll
   and BOTH 1.14d patch installers carry zero D2DDraw patch.lst targets
   (tools/intake.py live scan: D2Patch_114d.exe 1153 lines + LODPatch_
   114d.exe 215 lines, 0 bad) — a 1.14d install runs the base-install
   1.14b PC-100x bytes verified here (the carryover finding, now twelve
   DLLs wide).
2. **Module fact that reshapes the recipe:** D2DDraw.dll 1.14b exports
   exactly ONE slot — ordinal 10000 → VA `0x6f8e1000` (2-insn census
   leaf), zero named exports — the `GetProcAddress(module, 10000)`
   video-driver dispatch surface (docs/research/prior-art/
   render-wrappers.md); the PE entry point `0x6f8e5249` is a SEPARATE
   73-insn body. The proven ordinal-leaf/ordinal-call strata collapse to
   the complete eligible export surface (1 row; d2gdi/d2net "complete
   export surface" pattern). Census (Ghidra persistent project
   `d2ddraw114b-b44`): 193 functions / 27 thunks / 42 leaves; 14
   float-hinted bodies excluded everywhere; zero computed jumps; 2
   census bodies over the 400-insn bound.
3. **Frozen selection `d2ddraw-w1`: 54 unique bodies** in three strata —
   ordinal 1 + leaf ALL 38 eligible census leaves + nonleaf 15 banded
   (the band picks the PE entry point). Prepared: 54 / 27,415 ops / 39
   distinct ops; 34 BRANCHIND all resolved; 114 imports validated.
4. **Verdicts: 49 VERIFIED-IDENTICAL (90.7%) / 5 UNTRIAGED-LIVENESS
   (named) / 0 RECORD-ARTIFACT / 0 INCONCLUSIVE / 0 DIVERGED / 0
   UNSUPPORTED-OPS.** Per stratum: ordinal 1/1, leaf 34/38, nonleaf
   14/15; mean pass coverage 66.0%; op-type coverage 39/39 distinct ops
   over VERIFIED rows; 43/54 run a seed to function end. The five
   non-pass rows are all the budget-edge dead-flag class (LIFTER.md
   §11): `0x6f8e3a40`, `0x6f8e8ac0`, `0x6f8e98b0`, `0x6f8e9970` (leaves),
   `0x6f8ea95a` (nonleaf); `0x6f8e98b0` seed 1 carries a lifted flag
   record after the `cmp` @ `0x6f8e98b1` UNSAT for its own operand
   images (FLAG_POLICY class at seed level). Doubled probe (5 rows x 8
   seeds x prefix 40001 = 40 pairs): zero fail/flags/lift-trap; record
   seeds keep the SAME producers (`sub` @ `0x6f8e3a42`, `cmp` @
   `0x6f8e98b1`); one `0x6f8ea95a` seed hits the prefix-boundary
   inconclusive (log truncation, not divergence). Reruns run2/run3 ==
   run1 on all 54 verdicts AND per-seed outcomes.
5. **Delta:** canonical 2678 (25 families) + fog-w1 96 (landed
   post-canonical) = 2774 combined before; +54 → **2828 combined after**
   (2697 V / 47 VD / 52 UNTRI / 28 RA / 2 D classified / 2 INC / 0
   UNSUP). D2DDraw module corpus 0 → 54. d2sound/d2gfx/d2glide/
   bnclient sibling lanes were IN FLIGHT at lane time and are NOT
   folded.
6. **Gates:** suite 18/18 OK; harness regression 23/23 OK (no shared
   tool touched — scale/run/compare/pcodelift/export_pcode all read-only,
   one tool state `20180a04…`/`bc4146d6…`/`3096995e…`/`fc227259…`/
   `a30aa813…`, the frozen wave-44 state); `make poc test runtime`
   exit 0; `python3 tools/repo_guard.py tree` clean.

NEXT: a `d2ddraw-widen2` if the family continues: the 111-15=96
non-leaf census pool beyond the 15 banded picks (rows are cheap — 54
rows cost ~6 s of emu wall; export+prepare is the only fixed cost), the
14 float-hinted census bodies through the fp80 path (d2common-widen2
recipe), and the 2 over-400 census bodies. Also open: WHAT the single
export `0x6f8e1000` forwards to (a 2-insn body — dispatch-table
pointer?) is a one-hour RE question that would name the whole module's
entry convention.
