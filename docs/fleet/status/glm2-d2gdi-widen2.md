# status — glm2-d2gdi-widen2 (wave 44, bench: rate-limit requeue)

Lane: extend the landed D2Gdi twelfth-module corpus (`d2gdi-w1`, 42
rows) into the CENSUS-BODY pool — same recipe + gates, ≥40 new rows.
LANDED.

1. **Corpus `d2gdi-w2`: 72 new rows** on the real D2Gdi.dll 1.14b
   PC-100x (sandbox reflink, sha256 `8a630729…` == priv, 53,302 B;
   1.14d carryover re-proven live: MANIFEST no D2Gdi.dll, patch
   installers 1153+215 lines / 0 bad / zero D2Gdi targets). The
   chained `--exclude` over ALL 42 w1 entries leaves exactly 72
   non-thunk census bodies and the frozen selection takes ALL of them
   — three exhaustive remainder strata: float_cen 2 (ALL remaining
   float-hinted), cen_leaf 3 (ALL remaining non-float leaves, incl.
   the two 231-insn leaves w1's ≤200 bound excluded), cen_nonleaf 67
   (ALL remaining non-float non-leaves, 3..275 insns). **Non-thunk
   census closure: 114/114 with w1**; the 18 thunks excluded by
   design (fog-w3/d2sound-widen2 convention). Fresh census (project
   `d2gdi114b-w2`) reproduces the w1 facts exactly: 132 / 18 / 30.
   Prepared: 72 / 17,160 ops / 36 distinct ops; 34 BRANCHIND, 32
   resolved (both unresolved in `0x6f8946e8`, a PASS row); 95 imports.
2. **Verdicts: 70 VERIFIED-IDENTICAL (97.2%) / 2 UNTRIAGED-LIVENESS
   (named) / 0 RECORD-ARTIFACT / 0 DIVERGED / 0 UNSUPPORTED-OPS / 0
   lift-traps of any kind.** Per stratum: float_cen 2/2, cen_nonleaf
   67/67, cen_leaf 1/3. Mean pass coverage 70.4% (26 rows at 100%);
   op coverage 36/36; 63/72 rows run a seed to function end; biggest
   verified `0x6f8950c2` (1,844 ops) and `0x6f8953eb` (1,737) — both
   >200-insn tail bodies PASS.
3. **Float question CLOSED conclusive:** zero FLOAT_\* p-code ops
   module-wide (this lane's 72 AND w1's 42) — the census float hint
   is mnemonic-conservative (x87 control/status class); both hinted
   rows verify byte-identical on all 4 seeds. No fp80 arithmetic
   exists in D2Gdi's census pool to lift.
4. **The two non-pass rows, both named budget-edge** (census-leaf
   231-insn bodies; zero trace divergence, both carry passing seeds):
   `0x6f894930` (seeds 0/3 untriaged — 21/19-instruction agreeing
   prefixes except PF/SF/ZF and CF/OF/SF/ZF images elided as dead
   flag writes, LIFTER.md §11; seeds 1/2 pass), `0x6f8967f0` (seed 0
   untriaged — 19-instruction prefix except CF/OF/PF/SF/ZF; seeds 1-3
   pass). Reruns run2/run3 == run1 on all 72 verdicts AND per-seed
   outcomes. Probe (both rows × 8 seeds, `--prefix 40001`): zero
   seeds on a semantic class; run-1 seeds 0-3 byte-stable; `0x6f8967f0`
   gains seeds 4/7 in the SAME class — placement, not semantics.
5. **Delta vs the canonical combined corpus:** canonical 3760 (40
   families / 21 PEs) + 72 → **3832 combined** (V 3634 / VD 48 / UNTRI
   95 / RA 38 / D 11 / INC 2 / UNSUP 4). D2Gdi module corpus 42 → 114;
   zero w1 overlap (frozen chained exclude, asserted in the suite).
6. **Gates:** suite 22/22 OK; `make poc test runtime` exit 0;
   `python3 tools/repo_guard.py tree` clean. No shared file touched:
   scale.py/run.py/compare.py/pcodelift.py/export_pcode.py read-only
   all lane (one tool state — the frozen wave-44 state, lifter
   `a1eff3f044d9`).

NEXT: the D2Gdi family is CLOSED at the census level (114/114
non-thunk bodies carry rows; 109 V / 5 named budget-edge / 0 DIVERGED
union). Only optional residue: the 18 import thunks (a named
out-of-scope class unless a lane wants import-stub dispatch coverage)
and a canonical-refresh fold of d2gdi-w2 (family delta table above
carries it until then).
