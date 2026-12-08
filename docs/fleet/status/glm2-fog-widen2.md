# status — glm2-fog-widen2 (wave-44 bench)

Lane: same-recipe succession to glm2-fog-difftest — extend the Fog.dll
corpus into the two pools its predecessor named: the non-leaf ordinal
band and the non-leaf census-body pool. Frozen w1 census reused (no
Ghidra re-census); sandbox reflink sha256 `896f09a2…` == priv.

1. **Corpus `fog-widen2`: 54 new rows** (ord_call2 30 + nonleaf2 24,
   zero w1 overlap asserted): non-leaf ordinal pool 150 eligible /
   15 w1 picks / 133 remaining → 30 banded; census non-leaf pool 370
   after all 96 w1 exclusions → 24 banded. (The brief's "152 + 379"
   prose rounds over alias/float/400-bound edge rows; exact frozen
   census walk: 150/370.) Prepared 54 bodies / 23,681 ops / 39
   distinct ops / 0 BRANCHIND; 163 imports validated.
2. **Verdicts (runs 1-3, seeds 4, prefix 20001): 44 VERIFIED-IDENTICAL
   (81.5%) / 5 UNTRIAGED-LIVENESS / 4 RECORD-ARTIFACT / 1 DIVERGED
   (classified) / 0 INCONCLUSIVE / 0 UNSUPPORTED-OPS.** Per stratum:
   ord_call2 25/30, nonleaf2 19/24. Mean pass coverage 56.0%, op
   coverage 39/39 over VERIFIED rows. Reruns run2/run3 == run1 on all
   54 verdicts AND per-seed outcomes.
3. **The classified DIVERGED row: `0x6ff66330` (ord 10188, ord_call2),
   seed 3, `shr ecx,2` @ `0x6ff66369`.** Dissected to C level: the
   lifted TU computes the shr's full PF mux, then the liveness pass
   ELIDES the PF store (reg 0x202) — the write is architecturally dead
   (`rep movsd` + `mov ecx,edx` touch no flags; `and ecx,3` rewrites
   PF before any reader; LIFTER.md §11, the elider working as
   designed). The oracle CPU defines PF=1 anyway; one pre-state
   carries the shl's stale PF=0. Observable stream byte-identical
   (21-entry collapsed pc sequence, all GPR pre-states, 19,988 writes,
   1 stub call). The comparator's automatic dead-flag witness needs
   the interval to close inside the prefix; it stays open at the last
   collapsed index at ANY budget — the rep copies 0x768f990 dwords
   (497 MB, ~124M iterations), so the 7.8M-insn probe ends at the
   oracle's PAGE cap mid-rep. NOT a semantic divergence; recorded as
   the corpus's third DIVERGED row, all named-mechanism.
4. **Probe (10 non-pass rows × 8 seeds × prefix 40001 = 80 pairs):**
   zero fail/flags/lift-trap seeds on the 9 UL/RA rows (several gain
   passing seeds; `0x6ff7d51e` seed 3 = budget-edge oracle-stop
   inconclusive, "unequal write/call log lengths at the prefix
   boundary"); `0x6ff66330` seed 3 keeps the single dead PF image at
   20001/40001/7.8M-page-cap, seeds 4-7 draw pass/pass-prefix/RA.
5. **Delta vs the combined corpus:** canonical refresh-3 2838 (27
   families / 11 PEs) + landed post-refresh-3 (d2sound-w1 86 +
   d2gfx-w1 71 + d2glide-w1 41 + d2ddraw-w1 54 + bnclient-w1 54 =
   306) = 3144 combined before; +54 → **3198 combined after**
   (3040 V / 47 VD / 72 UL / 34 RA / 3 D all classified / 2 INC /
   0 UNSUP). Fog module corpus 96 → 150. In flight and NOT folded:
   d2sound-widen2, d2direct3d, d2lang r2, d2launch.
6. **Gates:** suite 17/17 OK (tests/glm_wave2/fog_widen2_test.py);
   `make poc test runtime` exit 0; `python3 tools/repo_guard.py tree`
   clean. Shared tools byte-unchanged across every invocation (run
   `20180a04…`, compare `bc4146d6…`, scale `3096995e…`, pcodelift
   `fc227259…`, export `a30aa813…`) — one frozen wave-44 tool state.

NEXT: `fog-w3` could close the remaining 103 non-leaf ordinal rows
(133 − 30) and the 4 float-hinted ordinal rows through an explicit
fp80 stratum (d2common-widen2 recipe), plus the 3 census-missing
ordinals via Ghidra re-creation; the comparator-side dead-flag
witness extension (status §3) is a deadflag-comparator-rule
succession PROPOSAL, not this lane's edit.

## static-deadflag succession (root, 2026-10-09)

Wrapper build/glm2-fog-widen2/static_deadflag_sweep.py (wraps compare.prefix_check —
zero shared-tool edits): when a flag-only interval never re-converges inside the
compared window and a static p-code scan proves no READER between the store and
its unconditional rewrite, the stale image is unobservable and the seed verifies
pass-deadflag. Succession runs `fog2-run4-sdead`/`fog2-run5-sdead` (54 rows —
44 V + 4 VD + 2 UL + 4 RA + 0 DIVERGED; rerun x2 identical): 0x6ff66330 (the
former DIVERGED — statically proven: zero PF readers downstream, first touch =
the `and ecx,3` write; replayed seed 3 shows oracle PF persisting across the
whole rep loop) plus three UL rows upgrade; the 4 RA rows PRESERVED via
static_dead_exclude.json (an UNSAT record is a lifter defect worth documenting).
Canonical cites run4-sdead; VD 48 -> 52, DIVERGED 10 -> 9 corpus-wide.
