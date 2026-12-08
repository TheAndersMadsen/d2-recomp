# status — glm2-fog-w3 (wave-44)

Lane: Fog.dll family closure — same-recipe succession to fog-w1 +
fog-widen2. Frozen w1 census reused (no re-census); sandbox reflink
sha256 `896f09a2…` == priv. The three widen2-named pools exhausted, plus
the w1-named over-400 ordinal as a named budget raise.

1. **Corpus `fog-w3`: 109 new rows** (ord_call3 102 + float4 4 +
   missing3 3 − 1 named gate skip + ord_over400 1): the brief's "103
   non-leaf ordinal rows" is pre-widen2 arithmetic — the exact
   frozen-census walk gives 102 (`0x6ff6f670` was already taken by
   widen2's nonleaf2 pick; pinned in selection.json). Census-missing
   ords 10134/10207/10214 re-created in the persistent project
   fog114b-b44 via tools/ghidra/seed_functions.py (created 3,
   failed 0; project 599 → 763 fns). Gate (widen3 recipe): the
   re-created ord 10207 (2,024 insns) exports 2 UNRESOLVED
   0-target-BRANCHIND records → excluded, named. Prepared 109 bodies /
   15,733 ops / 44 distinct ops; fp80 wrapper lifter
   (d2common-widen2 recipe).
2. **Verdicts (runs 1-3, seeds 4, prefix 20001): 107 VERIFIED-IDENTICAL
   (98.2%) / 1 UNTRIAGED-LIVENESS / 1 RECORD-ARTIFACT / 0 DIVERGED /
   0 INCONCLUSIVE / 0 UNSUPPORTED-OPS.** Per stratum: ord_call3 101/102,
   float4 3/4, missing3 2/2 (the re-created bodies verify),
   ord_over400 1/1. Mean pass coverage 80.7% (53 rows at 100%);
   100/109 run a seed to function end; op coverage 42/44 over VERIFIED
   rows (FLOAT_DIV/FLOAT_SUB live solely in the RA row's passing
   seeds). Reruns run2/run3 == run1 on all 109 verdicts AND per-seed
   outcomes.
3. **The 2 non-pass rows, all named.** RA `0x6ff61b40` (ord 10198,
   float4): seed 0 lifted `and` record @ `0x6ff61b43` UNSAT for its own
   CF/OF/PF images (FLAG_POLICY.md class); seeds 1-3 pass
   byte-identical incl. all 71 float ops under exact fp80 — zero
   float-arithmetic divergence (three modules wide now). UL
   `0x6ff6fc80` (ord 10206): seed 0 = the same FLAG_POLICY class
   (`xor` @ `0x6ff6fc91`), seed 3 = budget-edge dead-flag prefix
   (LIFTER.md §11). Probe (2 × 8 seeds × prefix 40001 = 16 pairs):
   zero fail/flags/lift-trap/lift-error seeds; both rows stay in
   class.
4. **Family closure:** 206 of 211 unique code ordinal VAs carry a
   differential row; the 5-VA residue is named — 4 census-thunk
   aliases (1-insn jmp; by-design exclusion in every corpus lane) +
   ord 10207 (re-created, then the unresolved-BRANCHIND gate skip;
   the d2sound-widen2 ord_missing 5/6 precedent). Ordinal-slot
   surface: 228 slots, 219 covered by rows pre-w3, +105 here.
5. **Delta vs the combined corpus:** canonical refresh-3 2838 + the
   twelve landed post-refresh-3 families (+813: d2sound-w1 86 +
   d2gfx-w1 71 + d2glide-w1 41 + d2ddraw-w1 54 + bnclient-w1 54 +
   fog-widen2 54 + d2direct3d-w1 41 + d2launch-w1 41 + d2multi-w1 41 +
   d2mcpclient-w1 79 + d2lang-w1 79 + d2sound-widen2 172) = 3651
   combined before; +109 → **3760 combined after** (3564 V / 47 VD /
   95 UL / 38 RA / 10 D all classified / 2 INC / 4 UO). Fog module
   corpus 96 → 150 → 259. Zero new semantic divergence.
6. **Gates:** suite 18/18 OK (tests/glm_wave2/fog_w3_test.py);
   harness regression 23/23 OK; `make poc test runtime` exit 0;
   `python3 tools/repo_guard.py tree` clean. Shared tools
   byte-unchanged across every invocation (run `20180a04…`, compare
   `bc4146d6…`, scale `3096995e…`, pcodelift `fc227259…`, export
   `a30aa813…`).

NEXT: Fog is closed at the ordinal surface; the only named residuals
are cross-lane successions — (a) ord 10207 needs a comparator/lifter
decision on unresolved-BRANCHIND bodies (seed the jumptable from the
switch dispatcher, or a documented trap-row class), (b) the corpus-wide
canonical refresh should fold the twelve post-refresh-3 families
(this lane's delta table carries the exact rows, 3760 = 2838 + 813 +
109), (c) the FLAG_POLICY record class now has specimens in six
modules — comparator succession, not a fog lane.

VERIFICATION PASS (2026-10-09, independent duplicate requeue — the
lane was already landed at 87febd9/fa49cf5; no re-work performed):
suite 18/18 OK; harness 23/23 OK; raw run artifacts re-read —
runs 1/2/3 each 109 fns, verdicts 107 pass / 1 RA / 1 UL, per-function
AND all 436 per-seed outcomes identical across all three runs,
non-pass = exactly {0x6ff61b40, 0x6ff6fc80}; sandbox Fog.dll sha256
`896f09a25a4fdcc3…` == priv/game/1.14b/PC-100x/Fog.dll; shared tools
byte-match the frozen pins (run `20180a04…`, compare `bc4146d6…`,
scale `3096995e…`, pcodelift `fc227259…`, export `a30aa813…`);
`make poc test runtime` exit 0; `repo_guard tree` clean. Landed work
confirmed — lane permanently closed.
