# status — glm2-d2sound-difftest (wave 44, bench)

Lane: point the module-agnostic difftest harness at D2sound.dll (the
roster's fourteenth module family, the corpus's 12th distinct PE) —
Blizzard's sound/audio module (mixer, channel, volume helpers).
LANDED.

1. **Corpus `d2sound-w1`: 86 new rows** on the real D2sound.dll 1.14b
   PC-100x (sandbox reflink, sha256 `2c2625b5…` == priv, 90,168 B —
   the smallest ordinal-bearing module family so far) — module facts:
   image base 0x6f9e0000; **71 export slots, zero empty, zero named**,
   ALL code-bearing inside .text (RVA 0x1000..0xd080); 70 unique code
   VAs (1 surplus row is an intra-table alias); 7 census-missing
   ordinals (10017/10029/10031/10034/10064/10067/10068, the storm
   ord-561 class); 10 float-hinted ordinal rows; zero thunks, computed
   jumps or over-400 bodies among the ordinals. Five strata, frozen
   pre-run, no priors (the d2win-w1 recipe + two landed extensions:
   the d2cmp/d2net no-float rule, and the d2net COMPLETE-SURFACE rule —
   ord_call takes the ENTIRE 39-row non-leaf pool, so ord_leaf 15 +
   ord_call 39 cover every census-backed no-float export VA): ord_leaf
   = ALL 15 census-leaf ordinal rows, ord_call 39, small 12 / medium
   12 / nonleaf 8. Census 274 functions / 22 thunks / 70 leaves
   (Ghidra persistent project `d2sound114b-b44`). Prepared: 86 bodies
   / 19,802 ops / 38 distinct ops; zero BRANCHIND; 85 imports.
2. **Verdicts: 82 VERIFIED-IDENTICAL (95.3%) / 3 UNTRIAGED-LIVENESS
   (named) / 1 RECORD-ARTIFACT (FLAG_POLICY, named) / 0 DIVERGED / 0
   UNSUPPORTED-OPS / 0 INCONCLUSIVE.** Per stratum: ord_leaf 15/15,
   **ord_call 39/39 — the entire eligible export surface verified**,
   small 11/12, medium 11/12, nonleaf 6/8. Op-type coverage 100%
   (38/38 distinct ops in VERIFIED rows); mean pass coverage 68.5%
   (33 rows at 100%); 73/86 run a seed to function end. Static-CRT
   `_strrchr`/`_strlen`/`_strchr`/`_strncmp` verified.
3. **The 4 non-pass rows, all named classes.** RECORD-ARTIFACT
   `0x6f9e3470` (nonleaf): seed 2's lifted `sub` record AT the
   function's own entry UNSAT for its own operand images (CF/PF/SF/ZF),
   stream identical — the FLAG_POLICY.md class, same shape as d2win's
   `0x6f90c380`; seeds 0/1/3 pass; the probe reproduces the SAME seed 2
   at doubled budget. UNTRIAGED-LIVENESS: `_memset 0x6f9e8560` (small;
   seeds 0/3), `_strncpy 0x6f9eb530` (medium; seeds 1/3), `0x6f9ecaca`
   (nonleaf; seed 0) — the SAME static-CRT budget-edge pair D2Win and
   Fog saw, now three modules wide. Doubled-budget probe (4 rows x 8
   seeds x prefix 40001 = 32 pairs): ZERO fail/flags/lift-trap seeds;
   no seed exits its class; `0x6f9eb530` gains seed 5 and `0x6f9e8560`
   gains seeds 4+7 inside the same class. Reruns run2/run3 == run1 on
   all 86 verdicts AND per-seed outcomes.
4. **1.14d provenance (pre-run, pinned):** no D2sound.dll MANIFEST row;
   both 1.14d patch installers carry zero D2sound patch.lst targets
   (intake.py scan: 1153 + 215 lines, 0 bad) — a 1.14d install runs
   the base-install 1.14b PC-100x bytes verified here (the carryover
   finding: storm, d2game, d2common, d2win, d2client, d2cmp, d2net,
   d2gdi, fog, now D2sound).
5. **Delta vs the canonical combined corpus:** canonical 2678 (25
   families) + fog-w1 96 + d2client-widen2 64 = 2838 combined before
   (== the refreshed canonical_report.json's `canonical_2838` pin);
   +86 → **2924 combined after** (2789 V / 47 VD / 55 UNTRI / 29 RA /
   2 D classified / 2 INC / 0 UNSUP). D2sound module corpus 0 → 86.
   The d2gfx/d2ddraw/d2glide/bnclient lanes were in flight at lane
   time and are NOT folded.
6. **Gates:** suite 19/19 OK; harness regression green (no shared tool
   touched); `make poc test runtime` exit 0;
   `python3 tools/repo_guard.py tree` clean (sandbox bytes gitignored).

NEXT: a `d2sound-widen2` if the family continues: the 10 float-hinted
ordinal rows through the fp80 path (d2common-widen2 recipe), the 7
census-missing ordinals via Ghidra re-creation, and the 109-row
non-leaf census pool beyond the 8 picks.

## Verification pass (relaunched bench instance, 2026-10-09)

A second instance of this lane stood down cleanly after independently
confirming the landing (no files rewritten): suite 19/19 OK; sandbox
sha256 `2c2625b5…` == priv (90,168 B); LIVE patch.lst rescan via
tools/intake.py — classic 1153 / LoD 215 lines, 0 bad, 0 D2sound
targets; runs 1-3 re-diffed fresh — 86 rows each, verdicts 82/3/1,
non-pass rows exactly the 4 named VAs, verdict AND per-seed snapshots
identical x2; probe 4x8=32 pairs at prefix 40001, zero fail/flags/
lift-trap, record row seed-2 pin holds (`sub` @ own entry UNSAT for
CF/PF/SF/ZF). `make poc test runtime` exit 0; repo_guard clean. The
family is folded in the canonical table (d2sound-w1 86 in the
40-family/3760-row denominator); the successor `d2sound-widen2` lane
landed the float stratum + census closure (family CLOSED, 258 rows).
