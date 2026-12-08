# status — glm2-bnclient-widen2 (wave 44, bench)

Lane: the first Bnclient.dll widen round — the census remainder as
`bnclient-w2`, same recipe + gates as the other widen2 lanes (the last
queued widen round; successor to glm2-bnclient-difftest, `bnclient-w1`,
54 rows). LANDED.

1. **Corpus `bnclient-w2`: 236 new rows** on the real Bnclient.dll
   1.14b PC-100x (sandbox reflink, sha256 `e72b6065…` == priv == the
   w1 sandbox, 118,841 B). Selection FROZEN pre-run: the chained
   `--exclude` over ALL 54 w1 entries (zero overlap, suite-asserted),
   band EXHAUSTION over the remainder — `float` = ALL 3 float-hinted
   census bodies, `cen_leaf` = ALL 33 remaining clean leaves <= 400
   insns, `cen_nonleaf` = ALL 200 remaining clean non-leaves. Out of
   scope: `0x6ff30e24` (unresolved BRANCHIND x2, the pre-run p-code
   exclusion), 9 over-400 non-thunk bodies, 47 thunks. Census 347 fns
   / 47 thunks / 65 leaves REUSED (persistent project
   `bnclient114b-b44`; candidate + final p-code and meta exports
   against the live project). Prepared: 236 bodies / 53,481 ops / 38
   distinct / 141 imports; 34/34 BRANCHIND resolved.
2. **Verdicts: 229 VERIFIED-IDENTICAL (97.0%) / 7 UNTRIAGED-LIVENESS
   (named) / 0 RECORD-ARTIFACT / 0 INCONCLUSIVE / 0 DIVERGED /
   0 UNSUPPORTED-OPS** at `--prefix 20001`, seeds 4, jobs 3. Per
   stratum: float 3/3, cen_leaf 30/33, cen_nonleaf 196/200; mean pass
   coverage 72.8% (94 rows at 100%); 207/236 run a seed to function
   end; op-type coverage 38/38 distinct ops in VERIFIED rows. Reruns
   `bnc2-run2`/`-run3` == run 1 on all 236 verdicts AND per-seed
   outcomes.
3. **The 7 non-pass rows, all the §11 budget-edge dead-flag class**
   (LIFTER.md §11; pc/register/memory/call streams identical, constant
   flag images re-converge): `0x6ff21f90`, `0x6ff2acd0`, `0x6ff2b240`,
   `0x6ff2d8c2`, `0x6ff2ef29`, `0x6ff2fd50` (`_memset` — joins w1's
   `_strncpy` as the static-CRT budget-edge body class),
   `0x6ff31180`. One folded RA seed at recipe budget: `0x6ff2b240`
   seed 3 (FLAG_POLICY stale dead-write image at `cmp` `0x6ff2b241`;
   row stays UL on its liveness-witnessed seeds). **Probe** (7 rows x
   8 seeds, prefix 40001): EVERY row stays in-class — zero exits,
   zero new fail/flags/lift-trap seeds; `0x6ff2b240` gains RA seeds
   4/6 at the same site (probe evidence, not folded).
4. **Float question CLOSED conclusive:** the 3 float-hinted bodies all
   VERIFIED under the lane-local `pcodelift_fp80.py` wrapper (live
   lifter `7610c85fe06bfbf1`, the shr-record-repair succession) — and
   carry ZERO float-arithmetic p-code ops (the census mnemonic hint is
   x87 environment shuffling lowered to COPY/LOAD/STORE/INT ops; the
   wrapper's p-code-truth rule lifted them binary64). Zero
   FLOAT_*/INT2FLOAT/TRUNC/ROUND ops in any sampled body module-wide
   (w1's 38 op types + w2's differ only by BRANCHIND/CALLOTHER vs the
   w1-only INT_DIV/INT_REM static-CRT div bodies).
5. **Delta vs the canonical corpus:** canonical refresh-11 = 5,140
   rows / 50 families / 22 PEs; +236 (229 V / 7 UL) -> **5,376 rows /
   51 families pre-fold**; Bnclient family corpus 54 -> 290 of the
   module's 300 non-thunk census bodies (the eligible surface,
   exhaustively — w1's eligible ordinals + w2's clean remainder).
6. **Gates:** suite 20/20 OK; `make poc test runtime` exit 0;
   `python3 tools/repo_guard.py tree` clean (no shared tool touched;
   harness regression covered by the gate).

NEXT: with the clean remainder exhausted, the only Bnclient surface
left is the 9 over-400 non-thunk bodies (max 1,037 insns; a
--insn-limit raise or per-body split, the d2vidtst-widen2 shape) and
`0x6ff30e24` (unresolved BRANCHIND — needs Ghidra jump-table
disambiguation first). The family is otherwise closed at 290/300.

## canonical fold (root, 2026-10-09)

refresh-12 folds this family as the canonical's 51st (rows 5,140 ->
5,376): 229 V + 7 UL. Bnclient census: 290/300 non-thunk bodies; the
eligible export surface fully verified by w1.

## verified-deadflag succession (root, 2026-10-09)

The gameexe verified-deadflag sweep wrapper re-run at prefix 20001:
`bnc2-ver-20001`/`bnc2-ver2-20001` (79... 236 rows — 229 V + 6 VD + 1 RA
+ 0 UL/FAIL; rerun x2 identical): **6 of the 7 UL rows verify
pass-deadflag** (0x6ff21f90, 0x6ff2acd0, 0x6ff2d8c2, 0x6ff2ef29,
0x6ff2fd50, 0x6ff31180) and 0x6ff2b240 classifies proven
RECORD-ARTIFACT — exactly as the probe predicted (RA seeds 4/6 at the
cmp 0x6ff2b241 FLAG_POLICY site). 11 witness rows frozen as data in
witness_data.jsonl. Canonical cites ver-20001; VD 53 -> 59, RA 41 ->
42, UL 153 -> 146 corpus-wide.

## canonical fold (root, 2026-10-09)

refresh-13 folds the verified-deadflag succession: canonical VD 49 -> 59,
RA 41 -> 42, UL 153 -> 146. The 0x6ff2b240 RA classification is the
proven-UNSAT record the probe predicted.
