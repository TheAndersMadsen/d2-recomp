# status — glm2-d2vidtst-difftest (wave 44, bench)

Lane: point the module-agnostic difftest harness at the video-test
module — display-mode testing / renderer validation helpers — the
SIXTEENTH module family. Provenance-first per the brief; the recipe
reused with one documented structural adaptation. LANDED.

1. **Provenance headline (the brief's question answered honestly):**
   there is NO D2VidTst.dll anywhere. The 1.14b PC-100x base install
   ships the module as **D2VidTst.exe** (EXE, DLL bit clear, 163,840 B,
   sha256 `4143fef1a244eee8…` == priv, reflinked sandbox). The 1.14d
   MANIFEST lists no D2VidTst anything and BOTH 1.14d patch installers
   carry zero vidtst patch.lst targets (tools/intake.py live scan:
   classic 1153 + LoD 215 lines, 0 bad) — a 1.14d install runs the
   unpatched base-install 1.14b bytes verified here (the base-install
   carryover finding, now 15 modules wide; a 1.14d install loads no
   D2VidTst.dll because no such file ships in any tree).
2. **Corpus `d2vidtst-w1`: 44 new rows** on the real D2VidTst.exe 1.14b
   PC-100x. Family-first structural fact: the EXE has NO export
   directory at all (export RVA 0; Ghidra's single external entry point
   is the PE entry itself) — the recipe's first ZERO-ordinal module —
   so both ordinal strata are empty by construction. Five strata, frozen
   pre-run, no priors: ord_leaf 0 / ord_call 0 / small 12 / medium 12 /
   nonleaf 20 (raised 16→20, the d2gdi sizing note pushed further: the
   census strata alone clear the ≥40-row bar, 0+0+12+12+20 = 44).
   Census 262 functions / 12 thunks / 51 leaves; 29 bodies excluded
   (20 float-hinted, 4 computed-jump, 5 over-400); prepared 44 /
   16,782 ops / 39 distinct ops / 114 imports / 1 BRANCHIND (resolved).
3. **Verdicts: 41 VERIFIED-IDENTICAL (93.2%) / 3 UNTRIAGED-LIVENESS
   (named) / 0 RECORD-ARTIFACT rows (1 RA seed inside a UL row) /
   0 DIVERGED / 0 UNSUPPORTED-OPS.** Per stratum: small 12/12, nonleaf
   18/20, medium 11/12. Op-type coverage 100% (39/39 distinct ops in
   VERIFIED rows); mean pass coverage 65.2% (9 rows at 100%); 37/44 run
   a seed to function end. Static-CRT `_strcmp`/`_strlen`/
   `__abnormal_termination`/`__aulldiv`/`__aullrem` verified. Reruns
   run2/run3 reproduce run1 exactly (44/44 verdicts AND per-seed
   outcomes). The 3 non-pass rows are the budget-edge dead-flag class
   (LIFTER.md §11, stream identical): `_strncpy 0x406b50` (seed 2,
   full-20001 prefix), `_memset 0x40a890` (seeds 0/1, 24/37-insn
   windows) — **the recurring CRT pair, budget-edge FIFTH module wide**
   (D2Win, Fog, D2Glide, D2Net, now D2VidTst) — and `FUN_0040e15a`
   (seed 1 the FLAG_POLICY UNSAT-`sub`-record class after `0x40e15d`;
   seed 2 a 19054-insn prefix; seeds 0/3 pass).
4. **Doubled-budget probe** (24 seed-pairs, `--seeds 8 --prefix 40001`,
   deterministic ×2 via probe-r2): zero flags/lift-trap anywhere; one
   honest finding — `_strncpy` seed 2 EXITS its class at 2× budget, a
   PF-image divergence right after `0x406b76` (the D2Glide `_strncpy`
   PF-flip shape; pc/registers/memory identical up to the site);
   `FUN_0040e15a` seed 2 flips UL→inconclusive (prefix-boundary
   log-length tie, no divergence claim); `_memset` gains 4 UL seeds.

## Corpus after the lane

Canonical combined corpus 3760 → **3804 unique rows** (3605 VERIFIED /
48 VERIFIED-DEADFLAG / 96 UNTRIAGED-LIVENESS / 38 RECORD-ARTIFACT / 11
classified DIVERGED / 2 INCONCLUSIVE / 4 UNSUPPORTED-OPS); D2VidTst
module corpus 0 → **44 rows**; module graph = 22 PEs. Post-refresh
same-PE widenings (d2glide-w2, d2net-w2, d2gdi-w2) NOT folded — a
canonical refresh lane's job. Full tables:
`build/glm2-d2vidtst-difftest/d2v1_tables.md`.

## Verification (all green, see outbox)

- `python3 tests/glm_wave2/d2vidtst_difftest_test.py` → 19 tests OK
- `python3 tools/recomp/difftest/test_difftest.py` → harness OK (untouched)
- `make poc test runtime` → exit 0
- `python3 tools/repo_guard.py tree` → clean (sandbox bytes gitignored)

No git writes, no boot; priv/ read-only; run artifacts under
build/glm2-d2vidtst-difftest/ (gitignored, unique per-run dirs). Tool
state == the frozen wave-44 chain every family ran under (run
`20180a04…`, compare `bc4146d6…`, scale `3096995e…`, pcodelift
`fc227259…`). The persistent Ghidra project `d2vidtst114b-b44` is
reusable for a widen round at seconds-per-export cost.

## widen2 late-flush landing (root, 2026-10-09)

The glm2-d2vidtst-widen2 r2 lane died pre-write after completing its
evidence; root landed it directly. Five verdict-identical generations
(`d2w2-run1..3` + the lane's own static-deadflag pair `run4/5-sdead`):
**190 rows — the ENTIRE named remainder taken — 183 VERIFIED-IDENTICAL +
5 UNTRIAGED-LIVENESS + 1 DIVERGED 0x4068c5 + 1 INCONCLUSIVE 0x401b90**.
Zero w1 overlap (chained --exclude); 44 + 190 = 234 of the module's
census. Non-pass rows classified via the 40001 probe
(`d2w2-probe-40001`): 0x4068c5 is a stale cmp-record image (p-code
INT_LESS x,0 is architecturally always 0 — the elider family,
budget-independent); 0x401b90 is the HL-003 oracle class at all seeds.
Canonical cites run3; refresh-9 → 4,849 rows / 48 families / 22 PEs.
