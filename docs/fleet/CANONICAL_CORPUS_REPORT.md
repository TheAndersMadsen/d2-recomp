# CANONICAL_CORPUS_REPORT — the single citable difftest denominator

One roll-up over ALL landed difftest corpus families, generated and
asserted by `tests/glm_wave2/canonical_corpus_report_test.py` (artifacts
under `build/glm2-canonical-corpus-report/`). Generated 2026-10-08 on the
frozen wave-44 toolchain (sha256 scale.py `3096995e…`, run.py `20180a04…`,
compare.py `bc4146d6…`, pcodelift.py `fc227259…` — the lifter was bumped
to `086f5d1e…` on 2026-10-09 by the fp80 transcendental succession
(f2xm1/log2 oracle-scoped emit; runtime/src/fp80.c `ae515fc5…`); every
family artifact above predates the bump and cites `fc227259…`; each family's row comes
from its NEWEST full rerun (flag-policy for the gameexe base + widen1-3,
deadflag-verify-all verified for widen5/6 + storm/d2game rounds,
fist-recognizer for float, frozen module reports for the module
families). Refreshed same day by glm2-canonical-refresh
(bench #50: +1,391 rows, 17 → 21 families), then by
glm2-gameexe-verified-sweep (bench #56: the 31 gameexe-side untriaged
rows swept under the opt-in verified DEADFLAG policy — 25 unique rows
witnessed VERIFIED-DEADFLAG, 6 honest UNSAT-record refolds; the seven
gameexe family rows now cite that sweep's verified reruns). Refreshed
again 2026-10-09 by glm2-canonical-refresh-2: the four families landed
since fold in — d2win-widen2 (`d2w2-run3`, 174 rows of which 17
re-verify w1 → 157 unique; the finalize lane's `d2w2-verify-r2` runs are
verdict-identical x2), d2cmp-w1 (`d2m1-run3`, 67), d2gdi-w1
(`d2g1-run3`, 42), d2net-w1 (`d2n1-run3`, 63) — +329 rows, 21 → 25
families, 7 → 10 PEs. Refreshed again 2026-10-09 by
glm2-canonical-refresh-3: the two families landed since refresh-2 fold
in — fog-w1 (`fog1-run3`, 96: Fog.dll, the corpus's 11th PE; runs
1-3 verdict-identical) and d2client-widen2 (`d2l2-run3`, 64: the wide
non-leaf band, zero w1 overlap by chained `--exclude`, asserted) —
+160 rows, 25 → 27 families. Refreshed again 2026-10-09 by
glm2-canonical-refresh-4 (the refresh-3 lane's r2 instance): ELEVEN
families landed since refresh-3 fold in — the eight from the first
wave of the beat: d2sound-w1 (`d2s1-run3`, 86: D2sound.dll), d2gfx-w1
(`d2f1-run3`, 71: D2gfx.dll), d2glide-w1 (`d2gl1-run3`, 41:
D2Glide.dll), d2ddraw-w1 (`ddw1-run3`, 54: D2DDraw.dll), d2direct3d-w1
(`d3r1-run3`, 41: D2Direct3D.dll), bnclient-w1 (`bnclient1-run3`, 54:
Bnclient.dll — the corpus's first ordinal-base-1 module, 23 named CODE
exports), fog-widen2 (`fog2-run3`, 54: Fog.dll's non-leaf pools, zero
w1 overlap by chained `--exclude`, asserted) and d2sound-widen2
(`d2w2-run3`, 172: the first module census CLOSED end-to-end — float
strata through the fp80 path plus Ghidra-re-created census-missing
ordinals; zero w1 overlap, asserted) — plus THREE families whose
status docs materialized mid-beat, folded under the same landed-doc +
stable-runs rule: d2lang-w1 (`d2l1-ver4`, 79: D2Lang.dll — cited at
its NEWEST verified-DEADFLAG generation per the deadflag-verify-all
convention; runs 1-5 AND ver1-4 all verdict-identical, asserted
first-hand), d2mcpclient-w1 (`d2m1-run3`, 79: D2MCPClient.dll — six
classified EMU-REP-FLAG-LEAK oracle-side DIVERGED rows) and
d2launch-w1 (`d2l1-run4-r2`, 41: D2Launch.dll — one classified
budget-edge placement FAIL, pinned by the lane's own rule) — +772
rows, nine new PEs, 27 → 38 families, 11 → 20 PEs. Refreshed again
2026-10-09 by glm2-canonical-refresh-4's completing instance (the
lane's succession beat after its first instance died
mid-finalization): the TWO families whose docs materialized after
that eleven-family fold come in — d2multi-w1 (`d2mu1-run3`, 41:
D2Multi.dll, the corpus's 21st PE — ordinal base 1 with ONE named
export, the COM `QueryInterface` 2-insn leaf; runs 1-4
verdict-identical, asserted first-hand) and fog-w3 (`fog3-run3`,
109: the Fog family CLOSED at 96+54+109 = 259 — 206/211 unique code
ordinal VAs carry rows, the 5-VA residue named: 4 census-thunk
ordinal aliases excluded by design + re-created ord 10207
gate-skipped on its 2 unresolved-BRANCHIND jumptable records; runs
1-3 verdict-identical, asserted first-hand) — +150 rows, 38 → 40
families, 20 → 21 PEs. Cite THESE
numbers — not storm-track 749, d2game-track 784, ROUND6 626, DEADFLAG
959, the refresh-era intermediates 2215/1308/1302, the refresh-2-era
family deltas 2416/2479/2506, the refresh-3-era deltas
2521/2617/2573/2637, the refresh-4-era deltas
2924/2909/2879/2828/2892/3185/3198/3239/3318/3569/2920, the
succession-era deltas 3226/3267 (d2multi's seven-family snapshot) and
3651 (fog-w3's combined-before), the refresh-5-era deltas 3936/3832/3833/3804
(d2glide-widen2 / d2gdi-widen2 / d2net-widen2 / d2vidtst-w1, each citing the 3760
base), the refresh-5 denominator 4125 itself, the
refresh-6-era delta 4468-as-proposal (d2cmp-widen2, citing 4125), the
refresh-7-era delta 4637-as-proposal (d2launch-widen1, citing 4468), the
refresh-8-era delta 4659-as-proposal (d2launch-widen2, citing 4637), or the
roster's "D2Client 62 rows" (drift retired below). Refreshed again 2026-10-09 by
glm2-canonical-refresh-5: the FOUR families landed since refresh-4 fold
in — d2glide-widen2 (`d2w2-run3`, 176: the ENTIRE remaining non-thunk
census of D2Glide.dll, 51/51 op coverage, float stratum exact under
software fp80; zero w1 overlap by chained `--exclude`), d2gdi-widen2
(`d2w2-run3`, 72: non-thunk census CLOSED 114/114 with w1), d2net-widen2
(`d2n2-run3`, 73: module census CLOSED 136/136 with w1; its two UL rows
are the same 664-byte CRT jump-table dispatcher duplicated in the binary)
and d2vidtst-w1 (`d2v1-run3`, 44: D2VidTst.exe, the corpus's 22nd
PE — the video-test module ships as a base-install 1.14b EXE with
ZERO exports, so both ordinal strata are empty by construction and
the census strata alone clear the bar) — +365 rows, 40 → 44 families,
21 → 22 PEs; sibling runs 1-3 verdict-identical per family, asserted
first-hand. Refreshed again 2026-10-09 by
glm2-canonical-refresh-6: the ONE family landed since refresh-5 folds in —
d2cmp-widen2 (`d2m2-run3`, 343: the D2CMP float stratum — 18 float-hinted
bodies + the float ordinal — plus the census non-leaf pool; zero w1
overlap by chained `--exclude`; 317 V + 21 UL + 5 classified IE/budget-
edge FAIL rows, all named in D2CMP_WIDEN2.md and first-hand in the suite;
rerun x2) — +343 rows, 44 → 45 families, PEs unchanged at 22; sibling runs
1-3 verdict-identical, asserted first-hand. Refreshed again 2026-10-09 by the
STATIC-DEADFLAG succession (root; wrapper build/glm2-fog-widen2/
static_deadflag_sweep.py wrapping prefix_check — zero shared-tool edits):
fog-widen2 re-cites its `fog2-run4-sdead` generation (54 rows unchanged;
44 V + 4 VD + 2 UL + 4 RA + 0 DIVERGED) where four rows verify
pass-deadflag under the STATIC flag-liveness witness — 0x6ff66330 (the
former DIVERGED: no PF reader between the shr's record @0x6ff66369 and
the `and ecx,3` rewrite @0x6ff66370, so the interval that never closes
dynamically is provably unobservable) plus three UL rows; rerun x2;
the four RA rows PRESERVED via the explicit exclude list (an UNSAT
record is a lifter defect worth documenting). VD 48 -> 52, DIVERGED
10 -> 9. Refreshed again 2026-10-09 by the
fp80 TRANSCENDENTAL SUCCESSION fold (same day as its lifter commit
fda19f0, pcodelift 086f5d1e): d2sound-widen2 re-cites its NEWEST full
rerun `d2w2-run5-succ` (172 rows — the module census unchanged; 165 V + 6 UL
+ 1 RA + 0 UNSUPPORTED), where the four formerly lift-trapped fp80
CALLOTHER rows (log2 0x6f9e4fe0/0x6f9e5200/0x6f9e5b32, f2xm1
0x6f9e6c50 — the D2sound volume/pitch math) VERIFY against the oracle
under d2r_x87_f2xm1_x/log2_x; the other 168 rows keep their frozen run3
verdicts exactly (asserted first-hand), rerun x2 (run5-succ == run6-succ).
The UNSUPPORTED-OPS column is ZERO corpus-wide: no landed family carries a
lift-trap row any more. The frozen run3 generation (161 V / 4 UNSUPPORTED)
remains on disk as the pre-succession evidence. Refreshed again 2026-10-09 by the
SHR-RECORD-REPAIR lifter succession (root; pcodelift.find_shr_of_fixes
widened to the full five-flag record — SF/ZF/PF emitted result-based
for count != 0 with forced stores, const-count candidates accepted,
CF + the OF fallback arms kept; pcodelift 7610c85f): storm-widen1
re-cites its `stormw1-run4-srec` generation (62 rows unchanged; 57 V
+ 5 UL + 0 VD + 0 RA + 0 DIVERGED) — the 0x6ffcd5a0 DIVERGED row and
the 0x6ffcd600 RECORD-ARTIFACT row both verify pass outright (oracle
replays prove the oracle was result-based all along); rerun x2; every
other row keeps its frozen verdict; the ver-1 generation's four
flag-policy VD conversions are SUBSUMED (the repaired record removes
the divergence entirely — VD 52 -> 48, RA 39 -> 37, DIVERGED 9 -> 8,
UL 135 -> 140). Refreshed again 2026-10-09 by the
PLACEMENT succession (root; the gameexe verified-deadflag sweep wrapper
re-run at the 40001 window): d2lang-w1 re-cites its `d2l1-ver5-40001`
generation (79 rows unchanged; 76 V + 2 VD + 1 RA) — the 0x6fc44d40
placement FAIL verifies pass-deadflag exactly as D2LANG_MODULE_DIFFTEST's
doubled-window probe predicted; ver5 == ver6 (rerun x2); every other
row keeps its ver4 verdict. DIVERGED 8 -> 7, VD 48 -> 49. Refreshed again 2026-10-09 by the
d2cmp PLACEMENT succession (root; the lane's own doubled-budget probe
prediction verified at the 40001 window, run5 == run6): d2cmp-widen2
re-cites its `d2m2-run5-40001` generation (343 rows unchanged; 319 V +
18 UL + 3 RA + 3 DIVERGED) — the two budget-edge FAIL rows 0x6fe210fb/
0x6fe2365d classify untriaged-liveness; two UL rows pass outright; three
UL rows upgrade to proven RECORD-ARTIFACT (the FLAG_POLICY xor producers).
DIVERGED 7 -> 5, VD 49, RA 37 -> 40, UL 140 -> 137, V 4418 -> 4420. Refreshed again 2026-10-09 by the
d2gfx PLACEMENT-free widen fold (root; run5==run6 x2, no verdict shifts):
d2gfx-widen2 folds as the 49th family (`d2fw2-run3`, 182 rows — 177 V
+ 4 UL + 1 classified DIVERGED 0x6faa68ac; the D2gfx ORDINAL SURFACE
CLOSES 71/71 with w1; the FLOAT question CLOSES module-wide). Refreshed
again same day by the d2ddraw LATE-FLUSH landing (root; the lane went
quiet post-run pre-write): d2ddraw-widen2 folds as the 50th family
(`ddw2-run3`, 109 rows — 105 V + 4 UL, zero fail/trap/RA; probe-seeds8
classifies 1 row proven-RA at 40001, probe evidence not folded; zero
w1 overlap). Rows 5031 -> 5140, 49 -> 50 families. Refreshed again 2026-10-09 by the
d2launch PLACEMENT succession (the same verified wrapper at the 40001
window, ver7 == ver8): d2launch-w1 re-cites its `d2l1-ver7-40001`
generation (41 rows unchanged; 36 V + 4 VD + 1 RA) — the 0x6fa858d0
placement FAIL verifies pass-deadflag exactly as D2LAUNCH_MODULE_DIFFTEST's
20002/40001 probe predicted; three UL rows upgrade to pass-deadflag and
one to proven RA — the ENTIRE D2Launch export surface verifies.
DIVERGED 5 -> 4, VD 49 -> 53, UL 137 -> 133, RA 40 -> 41. Refreshed again 2026-10-10 by four
more successions/folds (root): the d2gfx fold (182 — ordinal surface CLOSED
71/71, float CLOSED), the d2ddraw late-flush landing (109 — x3 stable),
the d2direct3d-widen2 fold (177 — census CLOSED 218/218), and the
d2lang-widen1 fold (140 — 131 V + 8 UL + 1 classified DIVERGED; the
SHL/flag-record emit defect from the generation lifter 0c082b8a,
pre-repair). Rows 5387 -> 5704, 52 -> 54 families; VD 59 -> 73 (static-deadflag
+ verified-deadflag + bnclient sweeps); RA 42 -> 44; UL 135 -> 149. Refresh-16 (2026-10-10, root): the d2gfx-w3 corpus re-witnessed at prefix 60001 on the current lifter (w3-run4/5-lp, x2 stable) — the 0x6faa1970 prefix-budget fail reclassifies DIVERGED -> UNTRIAGED-LIVENESS (the dead-flag elision is sound; any stale-image read would surface as a pc/register/write/call difference and none exists). DIVERGED 8 -> 7, UL 149 -> 150; rows and families unchanged. Refresh-17 (2026-10-10, lane glm2-d2mcpclient-widen2 landed): d2mcpclient-w2 folds as the 55th family — 82 rows (79 V + 2 pass-oracle-repleak witnessed EMU-REP-FLAG-LEAK + 1 UL), zero DIVERGED, x3 + realenv lifter-pinning equivalence on 7d15b2ff; D2MCPClient census CLOSED 161/162 non-thunk (0x6fa54298 BRANCHIND body gapped pending the jump-table harness capability). Rows 5704 -> 5786; ORACLE-REPLEAK 6 -> 8, V 5424 -> 5503, UL 150 -> 151. Refresh-18 (2026-10-10, root BRANCHIND closure): both named 'permanent' BRANCHIND gaps verify outright — D2Launch 0x6fa71ba0 (vtable tail-jump) and D2MCPClient 0x6fa54298 (IAT tail-jumps) fold as 1-row families, x2 stable, all seeds emu=ok/lifted=ok. An unresolved BRANCHIND in the export is not unliftable: the runtime d2r_dispatch resolves dynamic targets identically on both sides. D2Launch non-thunk census 233/233 and D2MCPClient 162/162 are FULLY CLOSED. Rows 5786 -> 5788, 55 -> 57 families; V 5503 -> 5505. Refresh-19 (2026-10-10, root gated-body sweep): Storm's three census-gated computed_jump bodies probed via per-address Ghidra filtered export + --supplement — 0x6ffb5b60 (739B) and 0x6ffbb320 (644B) verify VERIFIED-IDENTICAL x2; 0x6ffdf230 (45B) non-pass classified (3 seeds record-artifact flag-record UNSAT + 1 seed §11 UL); zero fail/trap. Rows 5788 -> 5791; 57 -> 58 families; V 5505 -> 5507, UL 151 -> 152. Sweep map: 181 gated bodies across the module censuses (docs/fleet/BRANCHIND_CLOSURE.md). Refresh-20 (2026-10-10, root idiom-set sweep): the recurring 45/7/7+114 MSVC idiom set probed in three modules — D2CMP 4/4 VERIFIED-IDENTICAL x2, D2VidTst 4/4 VERIFIED-IDENTICAL x2, D2Game 3/4 VERIFIED-IDENTICAL x2 (the 114B instance 0x6fd209ee is the idiom's one hold-out: oracle fault-esp seeds while the same routine verifies in the other two modules — case work, not semantics). Rows 5791 -> 5802; 58 -> 61 families; V 5507 -> 5518. Refresh-21 (2026-10-10, root gated-body sweep): D2Client's six census-gated bodies all verify VERIFIED-IDENTICAL x2, every seed pass — 0x6fae4fe0 (124B), 0x6fafdc60 (167B, six BRANCHINDs, 2 Ghidra-resolved) and the 45/7/7/114 idiom set. Rows 5802 -> 5808; 61 -> 62 families; V 5518 -> 5524. Refresh-22 (2026-10-10, root gated-body sweep): D2Gfx's thirteen census-gated bodies all verify VERIFIED-IDENTICAL x2 — the 8B jmp-[eax+d] trio, the 20B/19B pair, 102B, 11B, the 42B pair, and the 45/7/7/114 idiom set (a few oracle fault-esp seeds inconclusive — no-evidence inputs). Rows 5808 -> 5821; 62 -> 63 families; V 5524 -> 5537. Refresh-23 (2026-10-10, root gated sweep — the final pool): Game.exe's 102 census-gated computed_jump bodies probed in one filtered export (111 BRANCHINDs, 7 Ghidra-resolved) — 101 VERIFIED-IDENTICAL + 1 §11 UNTRIAGED-LIVENESS 0x4f6830, ZERO fail/trap, x2 stable; mean oracle coverage 85%, 67 bodies at 100%. The 181-body gated program is now fully evidenced. Rows 5821 -> 5923; 63 -> 64 families; V 5537 -> 5638, UL 152 -> 153. Refresh-24 (2026-10-10, root UL re-witness harvest): the d2lang-widen1 family re-cited to the 3x-prefix successor d2l2-run5/6-succ (x2) — 0x6fc419a0 upgrades UNTRIAGED-LIVENESS -> VERIFIED-IDENTICAL; the other 7 UL rows keep per-seed pass majorities at 60001. V 5638 -> 5639, UL 153 -> 152; rows and families unchanged. Refresh-25 (2026-10-10, lane glm2-d2common-w3 landed): the d2common-w2 family re-cited to the full current-lifter re-generation d2w3-run1 (977 rows on 7d15b2ff via the unchanged fp80 wrapper, drift-checked) — ZERO verdict moves, x2 stable, exactly 1 named per-seed move (repair-attributable on 0x6fdd4940 s2); the RA-4 fire only at 60001, generation-invariant. Verdict totals unchanged; the 977-row stratum now stands on the current lifter. Refresh-26 (2026-10-10, root): the d2game 114B hold-out 0x6fd209ee closes via pointer-aware --cases (a coroutine-resume body; scratch pinned in the harness stack region) + the harness sentinel-parity fix (transfer to RET_SENTINEL = clean activation end, mirroring emu.py on_outside; harness suite 24/24) — VERIFIED-IDENTICAL x2, folding as the d2game-gated family's 4th row. The 45/7/7+114 idiom set is verified in ALL THREE modules. Rows 5923 -> 5924; V 5639 -> 5640. Refresh-29 (2026-10-10, root): d2cmp-widen2 re-cited to d2m2-w3-regen3 — the current-lifter re-generation under the sentinel-parity harness (d2r_dispatch/d2r_call_extern treat a transfer to RET_SENTINEL as a clean activation END via bail-longjmp, mirroring emu.py on_outside; plus the alt_seeds supplement and pcodelift 9fbe9f75's alt-entry ALL_FLAGS live-in) — the refresh-28 UNSUPPORTED row 0x6fe20070 verifies outright (320 V, x2), ZERO lift-traps corpus-wide again. V 5640 -> 5641, UNSUPPORTED 1 -> 0; rows/families unchanged. Refresh-30 (2026-10-10, root re-generation sweep): d2game-widen2 re-cited to the verified-deadflag successor d2w2-ver-3/4-succ (57 rows on 9fbe9f75 under the wrapper recipe, x2) — 0x6fc696d0's RA does not reproduce (the named repair win) and the two pass-deadflag rows HOLD under the wrapper recipe; ZERO pass->X. V 5641 -> 5642, RA 44 -> 43; rows/families unchanged. Refresh-38 (2026-10-10, scale-up fleet): d2game-widen4 lands as the 67th family — 60 rows on 9fbe9f75 (58 V + 2 §11 UL with per-seed pins; 0 RA / 0 DIVERGED / 0 fail; ZERO pass->X, x2 stable). Rows 6099 -> 6159; 66 -> 67 families; V 5813 -> 5871, UL 174 -> 176. Refresh-37 (2026-10-10, scale-up fleet): d2game-widen3 lands as the 66th family — 63 rows on 9fbe9f75 (59 V + 4 §11 UL with per-seed pins, each keeping >=1 clean seed); the census-eligible ordinal frontier is CLOSED 49/49 and the 16-body float census is EXHAUSTED; 0 RA / 0 DIVERGED / 0 fail; ZERO pass->X, x2 stable. D2Game verified 177 rows. Rows 6036 -> 6099; 65 -> 66 families; V 5754 -> 5813, UL 170 -> 174. Refresh-36 (2026-10-10, scale-up fleet): d2client-widen3 lands as the 65th family — 112 rows on 9fbe9f75 (111 V + 1 §11 UL 0x6fb09500 whose doubled-budget probe upgrades s0 to a proven RA with zero stream difference; 56 rows in the new 201-400-insn deep band; widen2's INT_DIV/INT_REM gap closed by this slice's CRT helpers; ZERO pass->X, x2 stable). D2Client verified 238/1971 = 12.08%. Rows 5924 -> 6036; 64 -> 65 families; V 5643 -> 5754, UL 169 -> 170. Refresh-41 (2026-10-10, scale-up fleet): d2client-widen6 lands as the 70th family — 1,280 rows via the fp80 wrapper (1,249 V + 28 §11 UL + 2 RA + 1 classified DIVERGED 0x6fb9d08d: the memory-form FLAG_POLICY gap witnessed in D2Client — the same named class impl-parity2 found; FLAG_POLICY.md: the policy is inert, never wrong). The shallow non-leaf stratum (the LAST clean D2Client stratum; leaf and deep bands drained). ZERO pass->X, x2 stable. D2Client verified 1,859/1,971 = 94.3%. Rows 6547 -> 7827; 69 -> 70 families; V 6243 -> 7492. Refresh-39 (2026-10-10, scale-up fleet): d2client-widen4 lands as the 68th family — 135 rows re-verified on the LIVE lifter 9fbe9f75 (126 V + 1 RA + 8 §11 UL; ZERO pass->X, x2 stable; the runs reproduce the old-lifter shape exactly — clean hold; the float strata 30/30 with zero --stub pins; op coverage 51/51 completing widen3's 39-op set; the doubled-budget UL->RA upgrade witnessed again on 0x6fadc0a0). Rows 6159 -> 6294; 67 -> 68 families; V 5871 -> 5997, UL 176 -> 184, RA 37 -> 32 (the gameexe/d2cmp/d2game sweeps' reclassifications netted). Refresh-40 (2026-10-10, scale-up fleet): d2client-widen5 lands as the 69th family — 253 rows via the fp80 wrapper (246 V + 5 UL + 1 RA + 1 INC; ZERO pass->X, x2 stable; D2Client verified 610/1971 = 30.95% from 18.47%). Rows 6294 -> 6547; 68 -> 69 families; V 5997 -> 6243. Refresh-35 (2026-10-10, root, sweep-F fold): the three gameexe widen families re-cited to their current-lifter merges (widen2/3/4-ver-r4-succ, 96 rows each, x2) — six RA rows reclassify §11 (widen2 0x6082e0+0x512930, widen3 0x607480, widen4 0x605280/0x607f60/0x6af315 — the record witnesses no longer reproduce on 9fbe9f75); the VD rows and the holding RAs preserved; ZERO pass->X. UL 163 -> 169, RA 37 -> 31; V/rows/families unchanged. Refresh-34 (2026-10-10, coordinated 3+2-agent sweep fleet): three full-family merges folded — fog-widen2 re-cited to fog2-run6-succ1 (0x6ff6c480 RA reclassifies §11), d2sound-widen2 to d2w2-run7-succ1 (0x6f9e3770 RA -> pass: the UNSAT PF/ZF record after the shr @0x6f9e37eb is gone on 9fbe9f75 — a named repair win), d2cmp-w1 to d2m1-run4-succ1 (three RA rows reclassify §11). Hold batches B/D/E (13 families, ~55 non-pass rows): ZERO movements, x2 stable. ZERO pass->X anywhere. V 5642 -> 5643, UL 159 -> 163, RA 44 -> 37; rows/families unchanged. Sweep COMPLETE (2026-10-10, sweep-F, the final batch): the last 9 stale families re-verified on 9fbe9f75 — 10 RA->UL reclassifications named (gameexe114d-widen2 0x512930/0x6082e0, widen3 0x607480, widen4 0x605280/0x607f60/0x6af315, d2lang-w1 0x6fc49cf0, d2launch-w1 0x6fa85600, bnclient-widen2 0x6ff2b240), zero upgrades, zero red flags; d2mcpclient-w2's UL row already-current-equivalent. Per the frozen-evidence design the cited generations stand (non-pass bucket bookkeeping only); every canonical family with non-pass rows is now current-toolchain-re-verified. Refresh-32 (2026-10-10, root): d2vidtst-widen2 re-cited to the prefix-60000 re-witness d2w2-ver-full (190 rows, x2) — 0x004068c5's classified DIVERGED falls to §11 UL: its test-eax CF/PF stores are elided and never consumed across the whole 60000-instruction window (the 20001-cut witness failed only on image fragmentation). DIVERGED 3 -> 2; UL 156 -> 157; V/rows unchanged. Refresh-31 (2026-10-10, root re-generation sweep): d2common-w1 re-cited to the full current-lifter re-generation d2c1-w3-regen/2 (280 rows on 9fbe9f75, x2) — ord 10621 0x6fd75d10's classified DIVERGED does not reproduce (falls to §11 UL; DIVERGED 4 -> 3 corpus-wide) and 0x6fd6a210's RA reclassifies §11; ZERO pass->X. V unchanged 5642; UL 154 -> 156, RA 43 -> 42; rows/families unchanged. Sweep convergence (2026-10-10, root): the remaining two classified DIVERGED rows — d2vidtst-widen2 0x004068c5 and d2gfx-widen2 0x6faa68ac — REPRODUCE on the current toolchain (d2v2-r4-succ / d2fw2-r4-succ merges, 190 + 182 rows, ZERO movements, lifter 9fbe9f75): they are genuine persistent divergences, the corpus's true defect core. Every old-toolchain artifact across the sweep was fixed or reclassified; nothing regressed. Refresh-27 (2026-10-10, root re-generation sweep): fog-w1 re-cited to the full current-lifter re-generation fog1-w3-regen (96 rows on 7d15b2ff) — ZERO verdict moves, x2. d2game-widen2's plain re-generation delta recorded but NOT folded: 0x6fc696d0's RA does not reproduce on the current lifter (a named repair win), while the two pass-deadflag rows fall back to §11 UL without the wrapper recipe — a wrapper-configured successor is the proper re-citation. Totals unchanged. Refresh-28 (2026-10-10, root re-generation sweep): d2cmp-widen2 re-cited to the full current-lifter re-generation d2m2-w3-regen (343 rows on 7d15b2ff, x2) — the old generation's 3 classified DIVERGED do not reproduce: 2 (0x6fe1a290, 0x6fe1afd0) fall to §11 UL, 1 (0x6fe20070) becomes the corpus's FIRST UNSUPPORTED-OPS row (seed-1 trap: intra-body computed jump 0x6fe2012f without a registered alt entry — a named harness capability gap, not a lifter defect); ZERO pass->X. DIVERGED 4, UL 154, UNSUPPORTED 1; rows/families/V unchanged. Refresh-42 (2026-10-12, root): the unary flag rule lands in run.py (20180a04 -> b5fc6b68 -> 582f3040: dec/inc/neg theorems, result-witnessed; CF deliberately not demanded for dec/inc per SDM — FLAG_POLICY_DIVERGENCE.md, FLAG_POLICY_FIX.md) and the d2client-widen6 family re-cites to the merged successor d2l6-run3-flagfix (33-row non-pass stratum re-classified on the current toolchain pcodelift 9fbe9f75 + run.py 582f3040, seeds 0-3, prefix 20001, x2 identical, 18.7 s/direction) — the last classified DIVERGED 0x6fb9d08d lands the flag_artifact record (register-form dec ebx @0x6fb9d094 whose lifted record claims OF=1/PF=1 UNSAT for its own operand images, stream identical; the old prose's memory-form attribution was imprecise — memory forms are the probe witnesses) and reclassifies RECORD-ARTIFACT; both RAs and all 28 UL hold; ZERO pass->X. Family 1,249 V + 28 UL + 2 RA + 1 DIVERGED -> 1,249 V + 28 UL + 3 RA + 0 DIVERGED. Corpus: **the canonical corpus stands at ZERO DIVERGED** — RA 35 -> 36; rows and families unchanged. Refresh-43 (2026-10-12, root): the w81-untriaged wrapper fold — the 28 d2client-widen6 UL rows re-cited under the verified-deadflag policy via the PROMOTED wrapper tools/recomp/difftest/wrappers/verify_deadflag.py (ROOT-fixed copy of the lane's driver; w82-run3/wrapper-promo, seeds 8, prefix 20001, x2-equivalent to w81-ver-1/2) — 27 rows verify pass-deadflag (witness sets x2 byte-identical) and 0x6fb84940 confirms RECORD-ARTIFACT (proven FLAG_POLICY class: seed-1 xor record UNSAT for its own CF/ZF images, 7/8 seeds pass); ZERO pass->X. Family 1,249 V + 27 VD + 4 RA + 0 UL; corpus UL 217 -> 189, VD 70 -> 97, RA 36 -> 37; rows and families unchanged. Refresh-44 (2026-10-12, root): the d2cmp-widen2 wrapper fold — 19 of its 20 UL rows re-cited under the verified-deadflag policy via the promoted wrapper (w82-run3/d2cmp-wrapper, seeds 8, prefix 20001): 14 verify pass-deadflag and 5 confirm RECORD-ARTIFACT; 0x6fe210fb stays §11 UL as the documented budget-edge placement row (fails seed 0 at 20001, passes all 8 seeds at the 40001 probe, seed 0 pass-deadflag); ZERO pass->X. UL 189 -> 170, VD 97 -> 111, RA 37 -> 42; rows and families unchanged. Refresh-48 (2026-10-12, root): the d2gfx-widen2 wrapper fold — its last UL row 0x6faa68ac (one of the two historical "true defect core" rows) re-cited under the verified-deadflag policy via the promoted wrapper (w82-run3/d2gfx-wrapper-r1/r2, seeds 8, prefix 20001, x2 identical): verifies RECORD-ARTIFACT (the stale-image record explains under the current comparator); ZERO pass->X. Also witnessed: d2vidtst-widen2 0x004068c5 re-probes FAIL at seed 3 / 20001 under the wrapper (the row's documented placement class — it verifies pass at the 60000 window per refresh-32) — stays §11 UL, honestly re-exposed. UL 151 -> 150, RA 44 -> 45; rows and families unchanged. Refresh-49 (2026-10-12, root): the memory-form cmp policy lands in run.py (582f3040 -> 2adbbe26 — the M1/M2 memory branch: operand value witnessed from the oracle page snapshot, base-only dword forms against immediates; w82-memform repro + docs/fleet/MEMFORM_FIX.md) and d2cmp-widen2's 0x6fe210fb — the budget-edge placement row refresh-44 kept as §11 UL — re-cites under it: verifies RECORD-ARTIFACT x2 (the stale CF/PF record after the memory-form cmp @0x6fe21101 is UNSAT for its own operand images; the operand value witnesses from the page snapshot); ZERO pass->X. Family 320 V + 14 VD + 9 RA + 0 UL; corpus UL 150 -> 149, RA 45 -> 46; rows and families unchanged — the corpus stands at ZERO DIVERGED with the memory-form class now COVERED. Refreshed again 2026-10-10 by theRefresh-50 (2026-10-12, root): d2vidtst-widen2's last UL row 0x004068c5 upgrades §11 UL -> VERIFIED-DEADFLAG via the 60000-window wrapper probe (w82-run3/d2vidtst-probe-60000/r2, seeds 8, x2 identical): seeds 3+4 pass-deadflag, the rest pass — the placement row verifies outright at its documented window; ZERO pass->X. UL 150 -> 149, VD 128 -> 129. Refresh-51 (2026-10-12, root): the three w1 families fold — d2cmp-w1 (9 UL: 6 VD + 3 RA), d2gdi-w1 (3 UL: 2 VD + 1 RA), d2net-w1 (3 UL: 2 VD + 1 RA) — all via the promoted wrapper (w83-ulfold/*-r1/r2, seeds 8, prefix 20001, x2 identical), ZERO pass->X. UL 148 -> 133, VD 129 -> 139, RA 46 -> 51; rows and families unchanged. refresh-53b (2026-10-12, root): fog-w1 folds — its 11 UL rows re-cited under the verified-deadflag policy via the promoted wrapper (w83-ulfold/fog-w1-r1/r2, seeds 8, prefix 20001, x2 identical): 11 VD, ZERO pass->X. UL 133 -> 122, VD 139 -> 150; rows and families unchanged. refresh-55 (2026-10-12, root): the three small families fold — d2mcpclient-w1 (3 UL: 2 VD + 1 RA), d2multi-w1 (2 UL: 1 VD + 1 RA), fog-w3 (1 UL: 1 RA) — all via the promoted wrapper, ZERO pass->X. UL 122 -> 91, VD 173 -> 176, RA 53 -> 56; rows and families unchanged. Refresh-50 (2026-10-12, root): d2vidtst-widen2's last UL row 0x004068c5 upgrades §11 UL -> VERIFIED-DEADFLAG via the 60000-window wrapper probe (w82-run3/d2vidtst-probe-60000/r2, seeds 8, x2 identical): seeds 3+4 pass-deadflag, the rest pass — the placement row verifies outright at its documented window; ZERO pass->X. UL 150 -> 149, VD 128 -> 129. Refresh-51 (2026-10-12, root): the three w1 families fold — d2cmp-w1 (9 UL: 6 VD + 3 RA), d2gdi-w1 (3 UL: 2 VD + 1 RA), d2net-w1 (3 UL: 2 VD + 1 RA) — all via the promoted wrapper (w83-ulfold/*-r1/r2, seeds 8, prefix 20001, x2 identical), ZERO pass->X. UL 149 -> 133, VD 129 -> 139, RA 46 -> 51; rows and families unchanged. Refreshed again 2026-10-10 by the Refresh-59 (2026-10-13, root): the d2lang-widen1 wrapper fold — its 8 UL rows re-cited under the verified-deadflag policy via the promoted wrapper (w83-ulfold/d2lang-widen1-r1/r2, seeds 8, prefix 20001, x2 identical): 7 verify pass-deadflag and 0x6fc45f80 confirms RECORD-ARTIFACT (the dec @0x6fc45f87 record UNSAT for its own operand images); ZERO pass->X. UL 67 -> 59, VD 197 -> 204, RA 59 -> 60; rows and families unchanged. Refresh-60 (2026-10-13, root): the d2common-w1 wrapper fold — its 6 UL rows re-cited under the verified-deadflag policy via the promoted wrapper (w83-ulfold/d2common-w1-r1/r2, seeds 8, prefix 20001, x2 identical): 5 verify pass-deadflag (0x6fd75d10's witness set carries one documented inconclusive seed) and 0x6fd6a210 confirms RECORD-ARTIFACT (the add @0x6fd6a21c record UNSAT for its own operand images; the row the refresh-31 sweep had reclassified §11); ZERO pass->X. UL 59 -> 53, VD 204 -> 209, RA 60 -> 61; rows and families unchanged. Refresh-61 (2026-10-13, root): the d2direct3d-widen2 wrapper fold — its 6 UL rows re-cited under the verified-deadflag policy via the promoted wrapper (w83-ulfold/d2direct3d-widen2-r1/r2, seeds 8, prefix 20001, x2 identical): 5 verify pass-deadflag and 0x6f8ad2ad confirms RECORD-ARTIFACT (the xor @0x6f8ad2ce record UNSAT for its own PF/ZF images); ZERO pass->X. UL 53 -> 47, VD 209 -> 214, RA 61 -> 62; rows and families unchanged. Refresh-62 (2026-10-13, root): the storm-widen1 wrapper fold — its 5 UL rows re-cited under the verified-deadflag policy via the promoted wrapper (w83-ulfold/storm-widen1-r1/r2, seeds 8, prefix 20001, x2 identical): 3 verify pass-deadflag and 2 confirm RECORD-ARTIFACT (0x6ffbccb0 seed 7 sub; 0x6ffcbe20 seed 0 add; both UNSAT for their own PF images); ZERO pass->X. UL 47 -> 42, VD 214 -> 217, RA 62 -> 64; rows and families unchanged. Refresh-63 (2026-10-13, root): the d2client-widen5 wrapper fold — its 5 UL rows re-cited under the verified-deadflag policy via the promoted wrapper (w83-ulfold/d2client-widen5-r1/r2, seeds 8, prefix 20001, x2 identical): 4 verify pass-deadflag (0x6fb22280 s0/s6 and 0x6fb65f80 s1 carry documented inconclusive seeds) and 0x6fb56920 confirms RECORD-ARTIFACT (the xor @0x6fb56986 record UNSAT for its own PF/ZF images); ZERO pass->X. UL 42 -> 37, VD 217 -> 221, RA 64 -> 65; rows and families unchanged. Refresh-64 (2026-10-13, root): the d2ddraw-w1 wrapper fold — its 5 UL rows re-cited under the verified-deadflag policy via the promoted wrapper (w83-ulfold/d2ddraw-w1-r1/r2, seeds 8, prefix 20001, x2 identical): 3 verify pass-deadflag and 2 confirm RECORD-ARTIFACT (0x6f8e3a40 seed 4 sub, the CF record UNSAT; 0x6f8e98b0 seeds 1/4/7 cmp, the PF/SF/OF records UNSAT); ZERO pass->X. UL 37 -> 32, VD 221 -> 224, RA 65 -> 67; rows and families unchanged. Refresh-65 (2026-10-13, root): the d2game-widen3 wrapper fold — its 4 UL rows re-cited under the verified-deadflag policy via the promoted wrapper (w83-ulfold/d2game-widen3-r1/r2, seeds 8, prefix 20001, x2 identical): all 4 verify pass-deadflag; ZERO pass->X. UL 32 -> 28, VD 224 -> 228; rows and families unchanged. Refresh-66 (2026-10-13, root): the gameexe114d-widen4 wrapper fold — its 3 UL rows re-cited under the verified-deadflag policy via the promoted wrapper (w83-ulfold/gameexe114d-widen4-r1/r2, seeds 8, prefix 20001, x2 identical): all 3 confirm RECORD-ARTIFACT (0x605280 seed 1, 0x607f60 seed 0, 0x6af315 seed 2 — sub records UNSAT for their own operand images; the rows the refresh-35 sweep had reclassified §11); ZERO pass->X. UL 28 -> 25, RA 67 -> 70; rows and families unchanged. Refresh-67 (2026-10-13, root): the d2sound-w1 wrapper fold — its 3 UL rows re-cited under the verified-deadflag policy via the promoted wrapper (w83-ulfold/d2sound-w1-r1/r2, seeds 8, prefix 20001, x2 identical): all 3 verify pass-deadflag; ZERO pass->X. UL 25 -> 22, VD 228 -> 231; rows and families unchanged. Refresh-68 (2026-10-13, root): the d2gfx-w3 wrapper fold — its 3 UL rows re-cited under the verified-deadflag policy via the promoted wrapper: 0x6faa1d90 + 0x6faaa8e0 verify pass-deadflag at 20001 (d2gfx-w3-r1/r2, seeds 8, x2 identical); 0x6faa1970 — the documented prefix-budget placement row (fails seeds 0/4 at 20001) — verifies pass-deadflag at the 40001 window (probe40001-p1/p2, x2 identical); ZERO pass->X. UL 22 -> 19, VD 231 -> 234; rows and families unchanged. Refresh-69 (2026-10-13, root): the d2vidtst-w1 wrapper fold — its 3 UL rows re-cited under the verified-deadflag policy via the promoted wrapper (w83-ulfold/d2vidtst-w1-r1/r2, seeds 8, prefix 20001, x2 identical): 1 verifies pass-deadflag and 2 confirm RECORD-ARTIFACT (0x406b50 seed 7; 0x40e15a seed 1 — records UNSAT for their own operand images); ZERO pass->X. UL 19 -> 16, VD 234 -> 235, RA 70 -> 72; rows and families unchanged. Refresh-70 (2026-10-13, root): two families fold — gameexe114d-widen2's 2 UL rows re-cite 1 VD + 1 RA via the promoted wrapper (w83-ulfold/gameexe114d-widen2-r1/r2, seeds 8, prefix 20001, x2 identical: 0x512930 confirms RECORD-ARTIFACT, the sub's CF/PF records UNSAT for their own operand images — the row refresh-35 had reclassified §11) and d2game-widen4's 2 UL rows re-cite 2 VD (w83-ulfold/d2game-widen4-r1/r2, x2 identical; 0x6fc7a440 carries one documented inconclusive seed); ZERO pass->X. UL 16 -> 12, VD 235 -> 238, RA 72 -> 73; rows and families unchanged. Refresh-71 (2026-10-13, root): THE FINAL NINE FOLD — the UL-fold campaign COMPLETE. The last 12 UL rows across 9 families re-cited under the verified-deadflag policy via the promoted wrapper (each x2, seeds 8, prefix 20001, ZERO pass->X): gameexe114d-widen3 0x607480 -> RA; d2client-widen3 0x6fb09500 -> VD; d2gfx-w1's 2 -> VD; d2gdi-widen2's 2 -> VD; d2net-widen2's 2 -> VD; d2launch-widen2 0x6fa7cfc0 (the documented budget-edge row) -> VD; d2mcpclient-w2 0x6fa544e0 -> VD; storm-gated 0x6ffdf230 -> RA (with the gated supplement); gameexe-gated 0x4f6830 -> VD on all 8 seeds. **The corpus's UNTRIAGED-LIVENESS column is ZERO**: every one of the 7,827 rows is VERIFIED (7,492), VERIFIED-DEADFLAG (248), RECORD-ARTIFACT (75, documented producers), ORACLE-REPLEAK (8), or INCONCLUSIVE (4) — ZERO DIVERGED, ZERO UNSUPPORTED, ZERO untriaged. Campaign record: UL 217 -> 0 across refreshes 42-71, every fold x2-verified.
d2gfx-w3 ROOT DIRECT landing (the launched lane stalled pre-write; root ran
the corpus from the w2 evidence tree): d2gfx-w3 folds as the 52nd family
(`w3-run1`, 11 rows — the over-200 census bodies; 8 V + 2 UL + 1 classified
DIVERGED 0x6faa1970 [the SHL-record emit defect — the SHL twin of the storm
SHR row]; zero w1/w2 overlap; verified wrapper: both UL rows verify
pass-deadflag). Rows 5376 -> 5387, 51 -> 52 families. Five more successions landed same day (root):
the bnclient verified-deadflag sweep (6 of 7 UL rows verify pass-deadflag,
0x6ff2b240 classifies proven RA as probed; 11 witnesses frozen) and the
three-corpus STATIC-DEADFLAG sweep over d2gfx/d2vidtst/d2ddraw (x2 each):
d2gfx 3 UL -> pass-deadflag + 1 -> proven RA; d2vidtst 4 UL -> pass-deadflag
+ 1 -> proven RA; d2ddraw all 4 UL -> pass-deadflag. Rows 5376 unchanged,
51 families; VD 59 -> 73, UL 146 -> 133, RA 42 -> 45. Three more successions
landed same day (root): the d2gfx fold (182 — ordinal surface CLOSED
71/71, float CLOSED), the d2ddraw late-flush landing (109 — x3 stable),
and the bnclient-widen2 fold + VERIFIED-DEADFLAG succession (236 rows;
6 of 7 UL rows verify pass-deadflag at prefix 20001, 1 classifies proven
RA exactly as the probe predicted; 11 witnesses frozen). Rows 5376,
51 families; VD 49 -> 59, UL 133 -> 146, RA 40 -> 42. Refreshed again 2026-10-09 by three more
successions (root): the d2gfx fold (182 rows — 177 V + 4 UL + 1 classified
DIVERGED; ordinal surface CLOSED 71/71, float question CLOSED), the
d2ddraw late-flush landing (109 rows — 105 V + 4 UL, x3 stable), and the
bnclient-widen2 fold (236 rows — 229 V + 7 UL, float question CLOSED
module-wide; census 290/300). Rows 5140 -> 5376, 50 -> 51 families. Refreshed again 2026-10-09 by the
d2gfx-widen2 fold (root; the lane's report landed same-tick): d2gfx-widen2
folds as the 49th family (`d2fw2-run3`, 182 rows — 177 V + 4 UL + 1
classified DIVERGED 0x6faa68ac [the named stale-dec flag-image class,
§11 prefix at doubled budget]; zero w1 overlap; the D2gfx ORDINAL SURFACE
CLOSES 71/71 with w1 and the FLOAT question CLOSES module-wide — zero
FLOAT_*/conversion ops across 45,343 in both dumps). Rows 4849 -> 5031,
48 -> 49 families. Refreshed again 2026-10-09 by the
d2vidtst-widen2 LATE-FLUSH landing (root; the lane died pre-write after
completing its evidence — five verdict-identical generations on disk):
d2vidtst-widen2 folds as the 48th family (`d2w2-run3`, 190 rows — the
ENTIRE named remainder taken; 183 V + 5 UL + 1 classified DIVERGED 0x4068c5
[a stale cmp-record image, budget-independent: the elider family] + 1
INCONCLUSIVE 0x401b90 [the HL-003 oracle class]; zero w1 overlap;
44 + 190 = 234 of the module's census). Rows 4659 -> 4849, 47 -> 48
families. Refreshed again 2026-10-09 by
glm2-canonical-refresh-7: the ONE family landed since refresh-6 folds
in — d2launch-widen1 (`d2lw2-run3`, 169: the D2Launch non-leaf pool;
zero w1 overlap by chained `--exclude`; 159 V + 9 UL + 1 RA
(0x6fa71ec0, the known stale-flag-record shr class); the leaf census
CLOSES 40/40 with w1 (family 210/233 non-thunk); zero FLOAT_* p-code ops
module-wide — the float question CLOSES, the D2Gdi pattern; first corpus
on the fp80-succession lifter 086f5d1e; probe witnesses 0x6fa85a32's raw
fail seed existing ONLY at prefix 40001 — placement artifact) — +169
rows, 45 → 46 families, PEs unchanged at 22; sibling runs 1-3
verdict-identical, asserted first-hand. Refreshed again 2026-10-09 by the
EMU-REP-FLAG-LEAK comparator succession (rule commit 670fab46,
compare 1c2e0769 / run b5fc6b68 / scale 87a09df9): d2mcpclient-w1
re-cites its `d2m1-run4-repleak` generation (79 rows unchanged) where the
six named oracle-leak rows classify pass-oracle-repleak — the
repleak_witness frozen per-seed as data (tail 81faffff0000f3a472; oracle
CF=1 after the cmp -> CF=0 at the jb across only-rep pre-states; lifted
CF=1; REP MOVS is flag-preserving per SDM Vol 2A) — rerun x2, every other
row's verdict unchanged. DIVERGED drops 16 -> 10 (all classified); the
new ORACLE-REPLEAK column carries the 6. Refreshed again 2026-10-09 by
glm2-canonical-refresh-7: the ONE family landed since refresh-6 folds
in — d2launch-widen1 (`d2lw2-run3`, 169: the D2Launch non-leaf pool;
zero w1 overlap by chained `--exclude`; 159 V + 9 UL + 1 RA
(0x6fa71ec0, the known stale-flag-record shr class); the leaf census
CLOSES 40/40 with w1 (family 210/233 non-thunk); zero FLOAT_* p-code ops
module-wide — the float question CLOSES, the D2Gdi pattern; first corpus
on the fp80-succession lifter 086f5d1e) — +169 rows, 45 → 46 families.
Refreshed again 2026-10-09 by glm2-canonical-refresh-8: the ONE
family landed since refresh-7 folds in — d2launch-widen2 (`d2lw3-run3`,
22: the module-closing remainder; D2Launch's non-thunk census CLOSED
at 232/233 = 41 + 169 + 22 — the CJ body 0x6fa71ba0 permanently
gapped on its unresolved BRANCHIND; 21 V + 1 UL; rerun x2) — +22
rows, 46 → 47 families, PEs unchanged at 22. Deliberately NOT
folded (no landed docs): d2common-w3's build
evidence is gone (pruned) before any doc landed — nothing on disk to
fold.

## Canonical table (unique rows; the families partition the union)

| family | rows | VERIFIED | VERIFIED-DEADFLAG | ORACLE-REPLEAK | UNTRIAGED | RECORD-ARTIFACT | DIVERGED | INCON | UNSUPPORTED |
|---|---|---|---|---|---|---|---|---|---|---|
| dsetup | 40 | 39 | 1 | 0 | 0 | 0 | 0 | 0 | 0 |
| storm | 20 | 20 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| stormcrypto | 17 | 17 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| gameexe114d | 24 | 21 | 3 | 0 | 0 | 0 | 0 | 0 | 0 |
| gameexe114dfloat | 26 | 23 | 3 | 0 | 0 | 0 | 0 | 0 | 0 |
| gameexe114d-widen1 | 74 | 70 | 3 | 0 | 0 | 1 | 0 | 0 | 0 |
| gameexe114d-widen2 | 96 | 89 | 5 | 0 | 0 | 2 | 0 | 0 | 0 |
| gameexe114d-widen3 | 96 | 88 | 5 | 0 | 0 | 3 | 0 | 0 | 0 |
| gameexe114d-widen4 | 96 | 86 | 6 | 0 | 0 | 4 | 0 | 0 | 0 |
| gameexe114d-widen5 | 96 | 89 | 7 | 0 | 0 | 0 | 0 | 0 | 0 |
| gameexe114d-widen6 | 96 | 92 | 4 | 0 | 0 | 0 | 0 | 0 | 0 |
| storm-widen1 | 62 | 57 | 3 | 0 | 0 | 2 | 0 | 0 | 0 |
| storm-widen2 | 67 | 62 | 4 | 0 | 0 | 1 | 0 | 0 | 0 |
| storm-widen3 | 12 | 12 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| d2game-w1 | 57 | 55 | 1 | 0 | 0 | 1 | 0 | 0 | 0 |
| d2game-widen2 | 57 | 53 | 2 | 0 | 0 | 1 | 0 | 1 | 0 |
| d2game-widen3 | 63 | 59 | 4 | 0 | 0 | 0 | 0 | 0 | 0 |
| d2game-widen4 | 60 | 58 | 2 | 0 | 0 | 0 | 0 | 0 | 0 |
| animdata-w1 | 22 | 22 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| d2common-w1 | 280 | 273 | 5 | 0 | 0 | 2 | 0 | 0 | 0 |
| d2common-w2 | 977 | 964 | 9 | 0 | 0 | 4 | 0 | 0 | 0 |
| d2win-w1 | 70 | 66 | 3 | 0 | 0 | 1 | 0 | 0 | 0 |
| d2client-w1 | 64 | 62 | 2 | 0 | 0 | 0 | 0 | 0 | 0 |
| d2cmp-w1 | 67 | 57 | 6 | 0 | 0 | 4 | 0 | 0 | 0 |
| d2gdi-w1 | 42 | 39 | 2 | 0 | 0 | 1 | 0 | 0 | 0 |
| d2net-w1 | 63 | 60 | 2 | 0 | 0 | 1 | 0 | 0 | 0 |
| d2win-widen2 | 157 | 152 | 4 | 0 | 0 | 1 | 0 | 0 | 0 |
| fog-w1 | 96 | 83 | 11 | 0 | 0 | 1 | 0 | 1 | 0 |
| d2client-widen2 | 64 | 59 | 5 | 0 | 0 | 0 | 0 | 0 | 0 |
| d2client-widen3 | 112 | 111 | 1 | 0 | 0 | 0 | 0 | 0 | 0 |
| d2client-widen4 | 135 | 126 | 8 | 0 | 0 | 1 | 0 | 0 | 0 |
| d2client-widen5 | 253 | 246 | 4 | 0 | 0 | 2 | 0 | 1 | 0 |
| d2client-widen6 | 1280 | 1249 | 27 | 0 | 0 | 4 | 0 | 0 | 0 |
| d2sound-w1 | 86 | 82 | 3 | 0 | 0 | 1 | 0 | 0 | 0 |
| d2gfx-w1 | 71 | 68 | 2 | 0 | 0 | 1 | 0 | 0 | 0 |
| d2glide-w1 | 41 | 38 | 3 | 0 | 0 | 0 | 0 | 0 | 0 |
| d2ddraw-w1 | 54 | 49 | 3 | 0 | 0 | 2 | 0 | 0 | 0 |
| bnclient-w1 | 54 | 52 | 2 | 0 | 0 | 0 | 0 | 0 | 0 |
| fog-widen2 | 54 | 44 | 7 | 0 | 0 | 3 | 0 | 0 | 0 |
| d2direct3d-w1 | 41 | 36 | 4 | 0 | 0 | 1 | 0 | 0 | 0 |
| d2sound-widen2 | 172 | 166 | 5 | 0 | 0 | 1 | 0 | 0 | 0 |
| d2lang-w1 | 79 | 76 | 2 | 0 | 0 | 1 | 0 | 0 | 0 |
| d2mcpclient-w1 | 79 | 69 | 2 | 6 | 0 | 2 | 0 | 0 | 0 |
| d2launch-w1 | 41 | 36 | 4 | 0 | 0 | 1 | 0 | 0 | 0 |
| d2multi-w1 | 41 | 39 | 1 | 0 | 0 | 1 | 0 | 0 | 0 |
| fog-w3 | 109 | 107 | 0 | 0 | 0 | 2 | 0 | 0 | 0 |
| d2glide-widen2 | 176 | 169 | 6 | 0 | 0 | 1 | 0 | 0 | 0 |
| d2gdi-widen2 | 72 | 70 | 2 | 0 | 0 | 0 | 0 | 0 | 0 |
| d2net-widen2 | 73 | 71 | 2 | 0 | 0 | 0 | 0 | 0 | 0 |
| d2vidtst-w1 | 44 | 41 | 1 | 0 | 0 | 2 | 0 | 0 | 0 |
| d2cmp-widen2 | 343 | 320 | 14 | 0 | 0 | 9 | 0 | 0 | 0 |
| d2launch-widen1 | 169 | 159 | 7 | 0 | 0 | 3 | 0 | 0 | 0 |
| d2launch-widen2 | 22 | 21 | 1 | 0 | 0 | 0 | 0 | 0 | 0 |
| d2vidtst-widen2 | 190 | 183 | 5 | 0 | 0 | 1 | 0 | 1 | 0 |
| d2gfx-widen2 | 182 | 177 | 3 | 0 | 0 | 2 | 0 | 0 | 0 |
| d2ddraw-widen2 | 109 | 105 | 4 | 0 | 0 | 0 | 0 | 0 | 0 |
| bnclient-widen2 | 236 | 229 | 6 | 0 | 0 | 1 | 0 | 0 | 0 |
| d2gfx-w3 | 11 | 8 | 3 | 0 | 0 | 0 | 0 | 0 | 0 |
| d2direct3d-widen2 | 177 | 171 | 5 | 0 | 0 | 1 | 0 | 0 | 0 |
| d2lang-widen1 | 140 | 132 | 7 | 0 | 0 | 1 | 0 | 0 | 0 |
| d2mcpclient-w2 | 82 | 79 | 1 | 2 | 0 | 0 | 0 | 0 | 0 |
| d2launch-cj | 1 | 1 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| d2mcpclient-iat | 1 | 1 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| storm-gated | 3 | 2 | 0 | 0 | 0 | 1 | 0 | 0 | 0 |
| d2cmp-gated | 4 | 4 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| d2game-gated | 4 | 4 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| d2vidtst-gated | 4 | 4 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| d2client-gated | 6 | 6 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| d2gfx-gated | 13 | 13 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| gameexe-gated | 102 | 101 | 1 | 0 | 0 | 0 | 0 | 0 | 0 |
| **total** | **7827** | **7492** | **248** | **8** | **0** | **75** | **0** | **4** | **0** |

dsetup = the 40-fn DSETUP.dll corpus; storm = Storm.dll 60-smallest;
stormcrypto = ordinals 501-518; gameexe114d* = Game.exe 1.14d corpora
(corpus 24, float, widen rounds 1-6); storm-widen1/2/3 and
d2game-w1/widen2 = the Storm.dll/D2Game.dll module corpora; animdata-w1 =
the pinned-consumer Game.exe selection; d2common-w1/w2 = D2Common.dll
(first stratum 280 + wide band 977 — every census-backed export ordinal
≤400 insns); d2win-w1 + d2win-widen2 = D2Win.dll (first stratum 70 +
the whole non-leaf ordinal band — widen2's 174 rows carry 17 w1
re-verifications, owned by w1); d2client-w1 + d2client-widen2 =
D2Client.dll (first stratum 64 + the wide non-leaf band 64 — widen2's
selection chained `--exclude` over all 64 w1 entries, zero overlap
asserted in the suite); d2cmp-w1 = D2CMP.dll 67; d2gdi-w1 = D2Gdi.dll
42 (its COMPLETE export surface, 4/4 ordinals); d2net-w1 = D2Net.dll 63
(ord_call 35/35 — its entire eligible export surface); fog-w1 +
fog-widen2 = Fog.dll (first stratum 96 + the non-leaf pools 54 —
widen2's selection chained `--exclude` over all 96 w1 entries, zero
overlap asserted); d2sound-w1 + d2sound-widen2 = D2sound.dll (first
stratum 86 + the census-closing 172: float_ord/float_cen fp80 strata,
cen_leaf/cen_nonleaf, and the 6 UNIQUE census-missing ordinal VAs
re-created via seed_functions.py — 252/252 non-thunk census bodies
covered, zero w1 overlap asserted); d2gfx-w1 = D2gfx.dll 71 (ordinal
surface 39/39); d2glide-w1 = D2Glide.dll 41; d2ddraw-w1 = D2DDraw.dll
54 (its band picks the PE entry point `0x6f8e5249`); d2direct3d-w1 =
D2Direct3D.dll 41 (complete export surface); bnclient-w1 = Bnclient.dll
54 (ordinal base 1 — the corpus's first — 23 named CODE exports, the
mirror image of Fog's named-DATA-only table); d2lang-w1 = D2Lang.dll 79
(61/61 export slots code-bearing, 47 named `Unicode`-class — the game's
whole wide-string layer; cited at its verified generation, where
`_memset 0x6fc47ee0` witnesses VERIFIED-DEADFLAG and `FUN_6fc49cf0`
classifies RECORD-ARTIFACT); d2mcpclient-w1 = D2MCPClient.dll 79
(63/63 slots code-bearing, zero named); d2launch-w1 = D2Launch.dll 41
(the family's smallest export surface: ONE slot — the COM
`QueryInterface` delegation stub at ord 1 — the d2net inverse).
d2multi-w1 = D2Multi.dll 41 (the multiplayer module — session/
realm-list/chat helpers behind a COM-style shell; ordinal base 1 with
ONE named export, the `QueryInterface` passthrough — a 2-insn
`mov eax,imm32; ret` leaf, the d2launch mirror; the module
orchestrates D2Win + D2MCPClient by ordinal, 121 `Ordinal_*` thunks).
fog-w3 = Fog.dll's family closure (the three widen2-named pools
exhausted: ALL 102 remaining non-leaf ordinal rows + all 4
float-hinted rows + 3 census-missing VAs re-created via
seed_functions.py + the over-400 ord 10190 — 206/211 unique code
ordinal VAs carry rows, family total 259).
Twenty-one PEs total: Game.exe, Storm, D2Game, D2Common, D2Win,
D2Client, DSETUP, D2CMP, D2Gdi, D2Net, Fog, D2sound, D2gfx, D2Glide,
D2DDraw, D2Direct3D, Bnclient, D2Lang, D2MCPClient, D2Launch,
D2Multi. All twenty-one are
1.14b base-install bytes (D2CMP/D2Gdi/D2Net/Fog/Bnclient/D2sound/
D2Glide/D2gfx/D2DDraw/D2Direct3D/D2Lang/D2MCPClient/D2Launch/D2Multi
ship unpatched in 1.14d — the carryover finding, now twenty-one DLLs
wide; D2Multi additionally has no MANIFEST row and zero 1.14d
patch.lst targets — intake-verified).
Reconciliation (asserted in the suite): rows sum == 3760 == the deduped
(module, entry) union; landed reports sum to 3800 with exactly THREE
overlap groups, each owned by the FIRST verifier — widen1∩float 22 rows
(float keeps them; verdicts agree row-for-row), storm∩stormcrypto 1 row
(`0x6ffcd9b0`; DIFFTEST_SCALE.md notes the double check), and
d2win-w1∩d2win-widen2 17 rows (widen2 re-verifies w1's band; all 17
verdicts agree). The other module families are disjoint by construction
(different PEs, separate address ranges; fog-widen2, d2sound-widen2 and
fog-w3 same-PE as their w1 siblings but disjoint by their frozen
exclusions; d2multi-w1 a PE the corpus never touched) — the
suite verifies they contribute ZERO overlaps. Hence widen1 shows 74
(not 96), stormcrypto 17, d2win-widen2 157 (not 174).

Verdict generations: under the refreshed reruns the frozen 9-10 DIVERGED
become ELEVEN classified DIVERGED — storm-widen1 ord 492 `0x6ffcd5a0`
(stream-identical flag-record emit defect, zero pc/reg/write/call
deltas; STORM_MODULE_DIFFTEST.md), d2common-w1 ord 10621 `0x6fd75d10`
(stale flag-record emit class, `shl`-record neighborhood 0x6fd75d35;
D2COMMON diff lane), fog-widen2 `0x6ff66330` (FOG_WIDEN2.md: the
liveness elider drops a dead PF store after `shr ecx,2` @ 0x6ff66369 —
the write is architecturally dead, the oracle defines PF=1 anyway, the
stream is byte-identical; the automatic dead-flag witness interval
cannot close inside ANY budget because the row's `rep movsd` copies
497 MB), d2lang-w1 `0x6fc44d40` (seed-3 PF image born AT the
20001-insn boundary; the same seed witnesses pass-deadflag at the
40001 window — the astra 20,000/20,001 boundary class), d2launch-w1
`0x6fa858d0` (seed-3 SF/PF interval OPENS at the last collapsed index;
UNTRIAGED at 20002/40001 — placement class, kept `fail` by the lane's
own pin) and the SIX d2mcpclient-w1 rows `0x6fa52320`/`0x6fa525a0`/
`0x6fa527f0`/`0x6fa51ef0`/`0x6fa52670`/`0x6fa52b20` (one named
oracle-side artifact class EMU-REP-FLAG-LEAK: the harness's Unicorn
oracle leaks a CF/AF-clearing write across a `rep movsb` iteration
while Intel SDM Vol 2A defines REP MOVS flag-preserving, so the
SDM-faithful lifted TU correctly keeps the cmp's CF=1 and takes the
branch — zero lifted-semantics divergence). Plus TWO INCONCLUSIVE,
both the documented HL-003 oracle class: d2game-widen2 `0x6fc680b0`
and fog-w1 `0x6ff6d130` (fault-esp at `0x6ff6d629` on all 4 seeds;
FOG_MODULE_DIFFTEST.md). Every one of the eleven is named-classified
in its family doc; the suite pins each family's exact fail-entry set.
The 48 VERIFIED-DEADFLAG rows are the witnessed DEADFLAG_VERIFY_ALL
upgrades (11 conversions + 11 round-5/6 re-assertions; see drift note)
plus the gameexe verified sweep's 25 unique conversions
(GAMEEXE_VERIFIED_SWEEP.md; its 6 proven-UNSAT-record rows fold
honestly to RECORD-ARTIFACT — 16+6=22 — while their budget-edge seeds
upgrade witnessed) plus d2lang's verified-generation witness. The 38
RECORD-ARTIFACT rows add d2cmp-w1's 4 named producers, d2win-widen2's
1 (its `0x6f90c380` reproduces the SAME producer w1 named), fog-w1's 1
(`0x6ff62b60`, the FLAG_POLICY UNSAT-`sub`-record class), d2sound-w1's
1 (`0x6f9e3470`), d2gfx-w1's 1, fog-widen2's 4, d2sound-widen2's 1
(`0x6f9e3770`), d2lang's 1 and d2mcpclient's 1 (all FLAG_POLICY-class
except fog-widen2's four) — plus fog-w3's 1 (`0x6ff61b40`, ord 10198's
float4 `and` record UNSAT for its own CF/OF/PF images; seeds 1-3 pass
byte-identical including ALL 71 float ops under exact fp80 — zero
float-arithmetic divergence, three modules wide). The 93 remaining
UNTRIAGED rows are all
non-gameexe budget-edge dead-flag prefixes (LIFTER.md §11): d2common
w1/w2 15, d2win-w1 3, d2win-widen2 4, d2client-w1 2, d2client-widen2 5,
d2cmp 6, d2gdi 3, d2net 3, fog 11, d2sound-w1 3, d2gfx 2, d2glide 3,
d2ddraw 5, bnclient 2, fog-widen2 5, d2direct3d 5, d2sound-widen2 6,
d2mcpclient 3, d2launch 4, d2multi 2 (`_memset 0x6fa16310` — the
static-CRT budget-edge class, now nine modules wide — and
`FUN_6fa12ce0`, whose seed 0 is the UNSAT-cmp record class and whose
seed 1 runs the 2,562-insn prefix), fog-w3 1 (`0x6ff6fc80`, xor record
+ budget-edge prefix) (d2lang shows 0 — its verified generation
converts its untriaged rows). The UNSUPPORTED column is FOUR, all
d2sound-widen2's: the documented fp80 transcendental gap (CALLOTHER
`log2` ×3 + `f2xm1` ×1, DIFFTEST_FLOAT.md) — named, seed-path
dependent, with zero fail/flags/lift-trap seeds around them at doubled
budget; the gameexe-side frozen lift-trap rows still pass under the
fp80 wrapper.

## Drift retired (the roll-ups that disagreed, and the resolved numbers)

- storm-track (STORM_WIDEN3.md) 749 = 670 base + widen2 67 + widen3 12;
  d2game-track (D2GAME_WIDEN2.md) 784 = the SAME 670-row base (dsetup +
  storm + stormcrypto + gameexe corpus/float/widen1-5 + storm-widen1) +
  d2w1 57 + d2w2 57. Both rolled up the shared base, so neither number is
  a denominator; their union through widen3 is 749+784-670 = 863.
- DIFFTEST_ROUND6.md's 626 double-counts the 22 widen1∩float overlaps
  (admitted in that doc); DEADFLAG_VERIFY_ALL's 959 = 863 + widen6 96
  predates animdata-w1 and keeps both overlaps (981-22). The predecessor
  canonical: 958 = 981 - 22 - 1 over 17 families — superseded by the
  21-family refresh (2349 = 2372 - 22 - 1), itself superseded by
  refresh-2 (2678 = 2718 - 22 - 1 - 17 over 25), itself superseded by
  refresh-3 (2838 = 2878 - 22 - 1 - 17 over 27), itself superseded by
  this refresh (3610 = 3650 - 22 - 1 - 17 over 38), itself superseded
   by the succession fold (3760 = 3800 - 22 - 1 - 17 over 40).
- Refresh-era intermediates (bench #50), each correct for its moment and
  superseded by the next landing: d2common-widen2 PROPOSALS 1 "union to
  2215 / 19 families" = 958+280+977 (predates d2win/d2client); d2win
  PROPOSALS 4 "958 → 1238 → 1308" = +280, +70 (predates w2/d2client);
  d2client PROPOSALS 1 "958 → 1302" = 958+280+64 (omits w2's 977). All
  three chains meet at 2349 = 2215+70+64 = 1308+977+64 = 1302+977+70
  (asserted in the suite).
- Refresh-2-era family deltas, same shape: D2CMP_MODULE_DIFFTEST's table
  pins "canonical 2349 → combined after 2416" (+67, no overlap — a
  different PE) and D2WIN_WIDEN2's pins "2349 → 2506" (+157 NEW of its
  174 rows, the 17 w1∩w2 re-verifications already owned by w1). Both
  cite the pre-sweep 21-family category split (VD 22 / UL 51 / RA 16) of
  the same 2349 rows — their ROW totals are the reconcilable part, and
  both subsume into 2678 = 2416+42+63+157 = 2506+67+42+63 (asserted).
- Refresh-3-era family deltas, same shape: D2NET_MODULE_DIFFTEST pins
  "2416 → 2479" (+63 — its base adds d2cmp only), FOG_MODULE_DIFFTEST
  pins "2521 → 2617" (+96 — its base 2349+67+42+63 predates widen2's
  +157), and D2CLIENT_WIDEN2 pins "2573 → 2637" (+64 — its base
  2349+157+67 omits d2gdi/d2net). Each cites a same-day snapshot of a
  denominator another family had already moved; each row total is the
  reconcilable part, and all three subsume into
  2838 = 2617+157+64 = 2637+42+63+96 = 2479+42+157+96+64 (asserted in
  the suite, `test_refresh3_family_delta_proposals`).
- Refresh-4-era family deltas, same shape: D2SOUND_MODULE_DIFFTEST pins
  "2838 → 2924" (+86), D2GFX "2838 → 2909" (+71), D2GLIDE "2838 → 2879"
  (+41), BNCLIENT "2838 → 2892" (+54), D2DDRAW "2774 → 2828" (+54 — its
  base 2678+96 predates d2client-widen2's 64), D2DIRECT3D "3144 → 3185"
  and FOG_WIDEN2 "3144 → 3198" (both cite the same base
  3144 = 2838+306: d2sound 86 + d2gfx 71 + d2ddraw 54 + d2glide 41 +
  bnclient 54 — each predates the other), D2SOUND_WIDEN2
  "3239 → 3411" (+172 — its base adds d2direct3d and fog-widen2 to the
  306), D2LANG "3239 → 3318" and D2MCPCLIENT "3239 → 3318" (+79 each —
  both predate d2sound-widen2's 172 AND each other; mcpclient names the
  disjoint union 3569 = 3239+79+79+172), and D2LAUNCH "2879 → 2920"
  (+41 — its base adds d2glide only). Each is correct for its moment;
  the canonical table is the UNION of all of them with no double
  counting: 3610 subsumes every chain (asserted in the suite,
  `test_refresh4_family_delta_proposals`). Two same-beat doc-vs-report
  drifts are pinned honestly, roster-62 style: d2lang's prose counts
  its RA row at the default-policy run (2 UL / 0 RA there; 0 UL / 1 RA
  at the cited verified generation — the canonical cites ver4, matching
  the doc's own verdict table), and d2launch's delta table splits its
  41 rows "+36 V / +5 UL / 0 D" while its own §2 table and report.json
  say 36 V / 4 UL / 1 classified FAIL (the canonical carries the
  report).
- Succession-era family deltas, same shape: D2MULTI_MODULE_DIFFTEST
  pins "3226 → 3267" (+41 — its base 2838 + its seven w1 families'
  388 is a same-day snapshot that predates fog-widen2/d2sound-widen2/
  d2lang/d2mcpclient = 384 landed rows AND fog-w3), and FOG_W3 pins
  "3651 → 3760" (+109 — its combined-before 3651 is exactly
  canonical-3610 + d2multi's 41, its "twelve landed post-refresh-3
  families" 813 = the eleven-family fold's 772 + 41, so its
  combined-after IS this canonical). Each is correct for its moment;
  3760 subsumes every chain (asserted in the suite,
  `test_refresh4_succession_fold`). One doc-vs-report split is pinned
  honestly, the established d2lang/d2launch convention class:
  FOG_W3's delta-table VD/UL/D columns (47/95/10) classify d2lang's
  witness row and d2launch's placement row as UNTRIAGED, while the
  canonical carries the raw report verdicts (48/93/11) — row totals
  and the V/RA/INC/UO columns agree exactly.
- Roster count vs landed corpus: the wave-roster header "D2Client 62
  rows / 96.9%" counted PASSES; the landed d2l1-run3 report.json has 64
  rows = 62 pass + 2 untriaged-liveness (62/64 = 96.9%). Canonical
  carries 64 (the roster's module-graph "1302+" was a same-shape floor).
- DEADFLAG conversions: DEADFLAG_VERIFY_ALL.md's prose says "13 new
  conversions + 11 re-asserted = 22", but its own per-row table marks
  ELEVEN conversion rows VERIFIED-DEADFLAG (storm-widen1 4, storm-widen2
  4, d2game-w1 1, d2game-widen2 2; 13 = that lane's probe witnessed PD
  seeds). Canonical carries the table's arithmetic: 11 + 11 = 22,
  verified against the frozen `-ver-1` reports (== `-ver-2` x2).

Reproduce: `python3 tests/glm_wave2/canonical_corpus_report_test.py`
(24 tests; SKIP-not-fail if build/ evidence is pruned) — regenerates
`build/glm2-canonical-corpus-report/{canonical_table.md,canonical_report.json,scale_report_all_families.md}`
byte-identically x2. Scope honesty: isolated bodies under the harness stub
policy, per-family seed recipes — corpus evidence, not boot evidence.
