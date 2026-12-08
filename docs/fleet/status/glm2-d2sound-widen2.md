# status — glm2-d2sound-widen2 (wave 44, bench)

Lane: the d2sound-difftest NEXT — widen D2sound.dll into the
float-hinted ordinal stratum (fp80), the census-missing ordinals
(Ghidra re-creation) and the 109-row census non-leaf pool, closing the
module's ENTIRE census. LANDED.

1. **Corpus `d2sound-w2`: 172 new rows** on the real D2sound.dll 1.14b
   PC-100x (sandbox reflink, sha256 `2c2625b5…` == priv) — the module
   census is CLOSED: 252/252 non-thunk census bodies covered by
   w1+w2 (86+166), 70/70 unique export code VAs witnessed, 22 thunks
   out of scope by module convention. Five strata, frozen pre-run on
   w1's frozen census (project `d2sound114b-b44`, reused; all 86 w1
   entries excluded): float_ord 10 float-hinted ordinals + float_cen
   36 other float-hinted bodies (fp80 path); cen_leaf 15 remaining
   no-float leaves; cen_nonleaf 105 remaining no-float non-leaves
   (the 109-row w1 pool minus its 8 picks, plus the 4 heavy
   >200-insn bodies its bound excluded — no bound); ord_missing = the
   6 UNIQUE census-missing ordinal VAs (7 rows 10017/10029/10031/
   10034/10064/10067/10068 — 10067/10068 alias one VA), bodies
   RE-CREATED via tools/ghidra/seed_functions.py in the persistent
   project before the export (seed_failed empty; post-seed census
   280 fns / 258 non-thunk / 71 leaves). Prepared: 172 bodies /
   47,718 ops / 54 distinct ops / 0 PCODEFAIL. Float p-code lifts
   with x87="fp80-standalone" (exact software fp80; the tracked
   wrapper template), the rest binary64.
2. **Verdicts: 161 VERIFIED-IDENTICAL (93.6%) / 6 UNTRIAGED-LIVENESS
   (named) / 1 RECORD-ARTIFACT (FLAG_POLICY, named) / 4
   UNSUPPORTED-OPS (the documented fp80 transcendental gap, named) /
   0 DIVERGED / 0 INCONCLUSIVE.** Per stratum: float_ord 8/10,
   float_cen 33/36, cen_leaf 12/15, cen_nonleaf 103/105,
   ord_missing 5/6 — the re-created ordinal bodies verify.
   Coverage mean 70.7% (56 rows at 100%); 153/172 run a seed to
   function end; op coverage 51/54 distinct ops in VERIFIED rows.
3. **The 11 non-pass rows, all named classes.** RECORD-ARTIFACT
   `0x6f9e3770` (cen_nonleaf): seed 2, shr @ 0x6f9e37eb, lifted
   record UNSAT for its own PF/ZF images — the FLAG_POLICY.md class
   (7/8 seeds pass at doubled budget, same shape). UNTRIAGED-LIVENESS
   (budget-edge dead-flag): `0x6f9e4580` (ord_missing; the re-created
   ord 10029), `0x6f9e7f40`, `0x6f9e85c0`, `0x6f9e9f10`,
   `0x6f9ea600`, `0x6f9ebabb`. UNSUPPORTED-OPS: CALLOTHER `log2` ×3
   (`0x6f9e5b32`/`0x6f9e5200`/`0x6f9e4fe0`) + `f2xm1` ×1
   (`0x6f9e6c50`) — DIFFTEST_FLOAT.md's documented fp80 gap; traps
   are seed-path dependent. Reruns run2/run3 == run1 on all 172
   verdicts AND per-seed outcomes — executed by BOTH same-lane
   instances independently (this agent + the late-flushing prior
   instance), identical. Doubled-budget probe (11 rows × 8 seeds ×
   prefix 40001, 88 pairs): zero fail/flags/lift-error seeds; no seed
   exits its class. Honest note: `0x6f9e9cc0` (PASS 4/4) carries two
   0-target BRANCHIND records — both in the 40% of its body no seed
   reaches.
4. **Delta vs the canonical combined corpus:** canonical refresh-3
   2838 + the seven landed post-refresh families (d2sound-w1 86,
   d2gfx-w1 71, d2glide-w1 41, d2ddraw-w1 54, bnclient-w1 54,
   fog-widen2 54, d2direct3d-w1 41) = 3239 combined before; +172 →
   **3411 combined after**. D2sound module corpus 86 → 258.
5. **Dual-instance reconciliation (honest):** the lane was relaunched
   as r2 after a reported rate-limit death; the prior instance
   late-flushed a complete selection+seed+prepare+run1 (11:03–11:09)
   and re-ran selection/runs/probe (11:59–12:02) under the final
   strata labels (ord_missing scheme) while this instance worked.
   Both instances' runs agree on all 172 verdicts and per-seed
   outcomes; the on-disk selection.json + strata files (final labels)
   are the landed record; one earlier generation's strata files were
   removed as stale.
6. **Gates:** lane suite 18/18 OK; `make poc test runtime` exit 0;
   `python3 tools/repo_guard.py tree` clean (sandbox bytes
   gitignored); shared tools untouched (frozen wave-44 state).

NEXT: D2sound needs nothing further — the census is closed. A
canonical refresh folding this lane (+3411 pin) is the only roll-up
debt; lifter succession for the 4 fp80 transcendental rows (fp80
log2/f2xm1 primitives) is the only path beyond 161/172.

## fp80 transcendental succession rerun (root, 2026-10-09)

Post fda19f0 (pcodelift 086f5d1e: d2r_x87_f2xm1_x/log2_x, oracle-scoped
fp80->binary64->libm->fp80 per docs/reversing/FP80.md), this lane's four
lift-trap rows (log2 0x6f9e4fe0/0x6f9e5200/0x6f9e5b32, f2xm1 0x6f9e6c50)
were re-run in full-corpus succession runs `d2w2-run5-succ`/`d2w2-run6-succ`
(same recipe: `--seeds 4 --jobs 3 --prefix 20001`, the lane's
pcodelift_fp80.py wrapper which imports the live lifter): **165 pass / 6 UL
/ 1 RA / 0 lift-traps** (was 161/6/1/4), rerun x2 verdict-identical, all
other 168 rows keep their run3 verdicts exactly. The 4 transcendental rows
VERIFY against the oracle; UNSUPPORTED-OPS is now 0 corpus-wide (canonical
4468 rows / V 4236). The canonical family cites run5-succ; the frozen run3
generation remains as pre-succession evidence.
