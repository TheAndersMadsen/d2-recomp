# status — glm2-d2cmp-difftest (wave 44, delegated ninth-family slot)

Lane: point the module-agnostic difftest harness at a NINTH module —
D2CMP.dll, the animation/CEngine module, directly adjacent to the
cof-firing-path-re question (which side drives event-frame firing) and
the cof/animdata data lanes. LANDED.

1. **Corpus `d2cmp-w1`: 67 new rows** on the real D2CMP.dll 1.14b
   PC-100x (sandbox reflink, sha256 `08535bef41b2…` == priv, 159,798 B)
   — module fact: **107 export slots** (ordinal base 10000, ALL
   code-bearing, zero named exports, zero empty slots), 105 unique code
   VAs (one 3-way alias: ords 10103/10104/10106 -> `0x6fe1ef50`;
   pools deduped lowest-ordinal-wins before banding). Five strata,
   frozen pre-run, no priors (first D2CMP selection; d2win-w1 recipe
   plus one documented extension: the no-float rule extends to the
   ordinal strata — 1 float-hinted ordinal `0x6fe19640`, 87 float
   insns, excluded): ord_leaf = ALL 20 census-leaf ordinals; ord_call =
   15 banded non-leaf ordinals; small 12 (≤48 insns) / medium 12 (≤200)
   / nonleaf 8 (≤200; no float, no computed jump). Excluded by the
   census-backed filter: 5 ordinals without a Ghidra function entry
   (10015/10057/10066/10068/10075 — the storm ord-561 class) and 1
   over-400 ordinal (`0x6fe1b7a0`). Census 523 functions / 28 thunks /
   116 leaves. Prepared: 67 bodies / 29,696 ops / 39 distinct ops; 3
   BRANCHIND all resolved; 94 imports validated.
2. **Verdicts: 57 VERIFIED-IDENTICAL (85.1%) / 6 UNTRIAGED-LIVENESS
   (named) / 4 RECORD-ARTIFACT (named) / 0 DIVERGED / 0
   UNSUPPORTED-OPS.** Per stratum: small 12/12, ord_leaf 18/20,
   nonleaf 7/8, ord_call 12/15, medium 8/12. Op-type coverage 100%
   (39/39 distinct ops in VERIFIED rows); mean pass coverage 63.9%
   (18 rows at 100%); 39/67 rows run a seed to function end;
   static-CRT `_strrchr`/`_strcmp`/`_strlen`/`__aulldiv`/`__aullrem`
   verified; biggest verified rows `FUN_6fe1c370` (1,059 B / 1,531
   ops) and `FUN_6fe17b10` (1,494 ops).
3. **Every non-pass row is classified and named with seed pins** (the
   two standard budget-edge classes; zero DIVERGED anywhere):
   RECORD-ARTIFACT (FLAG_POLICY.md — lifted flag record UNSAT for its
   own operand images, zero stream differences): `0x6fe1f650` ord_call
   seed 1 (sub @ self, CF/OF/PF/SF), `0x6fe208f0` ord_call seeds 1+2
   (sub @ self), `0x6fe20adb` medium seeds 0+1 (sub @ `0x6fe20ade`),
   `0x6fe1ea00` nonleaf seed 1 (xor @ `0x6fe1ea50`, PF/ZF).
   UNTRIAGED-LIVENESS (no trace divergence — LIFTER.md §11 dead-flag
   prefix): `0x6fe1b120` ord_leaf seed 0; `0x6fe1b1a0` ord_leaf seed 0
   (+ RA seed 3, xor @ `0x6fe1b1a7`); `0x6fe1fa70` ord_call seed 0
   (748 B / 1,371 ops); `0x6fe16d50` medium seeds 2+3 (+ RA seed 1,
   sub @ self); `0x6fe194c0` medium seeds 0/1/3; `_strncpy
   0x6fe27580` medium seed 2 (the recurring static-CRT row).
4. **Rerun stability x2**: d2m1-run2 + d2m1-run3 (fresh workdirs) ==
   run1 on all 67 verdicts AND per-seed outcomes
   (test_rerun_stable_x2).
5. **Doubled-budget probe** (`--seeds 8 --prefix 40001`, all 10
   non-pass rows = 80 seed-pairs): zero seeds land on a
   semantic-divergence class (everything stays pass /
   untriaged-liveness / record-artifact); every record-artifact seed
   keeps its run1 producer site; 3 seeds drift between the two
   adjacent classified buckets — budget-edge placement, not semantics.
6. **Delta vs the canonical combined corpus** (CANONICAL_CORPUS_REPORT.md
   refreshed 21-family table): 2349 -> **2416 rows** (VERIFIED 2257 ->
   2314; VD 22; UNTRI 51 -> 57; RA 16 -> 20; DIVERGED 2; INCON 1;
   U-OPS 0). Zero overlap possible: D2CMP is a distinct PE — the
   corpus's **8th** (Game.exe, DSETUP, Storm, D2Game, D2Common, D2Win,
   D2Client, D2CMP).
7. **1.14d provenance**: priv/game/1.14d MANIFEST has no D2CMP.dll;
   patch.lst scan (tools/intake.py parser): D2Patch_114d.exe 1153
   lines + LODPatch_114d.exe 215 lines, 0 bad, 0 d2cmp targets — the
   sandbox's 1.14b D2CMP.dll IS the D2CMP.dll a 1.14d install runs
   (base-install reuse, now proven for six DLLs; sha256 pinned).
8. **State-heavy honesty**: the mission flagged D2CMP as state-heavy
   (unit animation contexts). Functions did NOT resist: zero
   fail/flags/lift-trap rows; module state reads are deterministic
   lazy pages under the harness stub policy. The pass rate (85.1%) is
   lower than d2win/d2client only because the classified budget-edge
   classes caught 10 rows here vs 2-4 there — bigger ordinal strata,
   same classes.
9. **Adjacency honesty**: this lane verifies D2CMP bodies in isolation;
   it does NOT answer cof-firing-path-re (which side drives event-frame
   firing). It does add the module surface such a RE lane can lean on,
   and pins `0x6fe19640` (368 insns, 87 float insns, 19 calls, non-
   leaf) as the natural first D2CMP fp80-widening target.
10. **Restart-gap provenance**: the corpus ran in one continuous
   session (Oct 8 22:47-23:01, all artifacts timestamped and mutually
   consistent). The server restart killed the lane mid-finalization;
   root committed the on-disk module doc + this suite as PARTIALS
   (e49fc4c) and queued the relaunch — this continued thread is that
   relaunch: doc finished (70 lines), status/outbox written, suite
   re-proven 19/19 and all gates re-run green post-commit (the test
   file on disk is byte-identical to the committed one).

VERIFY:
- python3 tests/glm_wave2/d2cmp_difftest_test.py  (19 tests, OK)
- python3 tools/recomp/difftest/test_difftest.py  (harness untouched)
- make poc test && make runtime  (exit 0)
- python3 tools/repo_guard.py tree  (clean)
- run1/report.json verdict table (57/6/4/0, prefix 20001, seeds 4)

STATUS: done. Evidence bar met: 67 new rows (>= 40), verdict table,
delta vs the 2349-row canonical corpus, rerun stable x2, zero
unexplained DIVERGED (zero DIVERGED at all; all 10 non-pass rows named
with seed-level pins + a doubled-budget probe).

NEXT: `d2cmp-widen2` on the remaining 63 non-leaf ordinal band (78-15)
+ ~344 census non-leaves ≤200 (same recipe, chained --exclude), or the
fp80 float stratum starting at `0x6fe19640`; remaining 1.14b DLLs for
the module graph: D2Net.dll, Fog.dll, D2Gdi.dll, D2Lang.dll,
D2Launch.dll, D2sound.dll, D2gfx.dll, D2Direct3D.dll, D2DDraw.dll,
D2Glide.dll, Bnclient.dll, D2MCPClient.dll, D2Multi.dll.
