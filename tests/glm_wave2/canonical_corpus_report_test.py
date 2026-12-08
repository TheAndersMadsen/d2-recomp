#!/usr/bin/env python3
"""canonical_corpus_report_test.py — the ONE canonical difftest corpus roll-up.

Stops the dual roll-up drift storm-widen3 named (storm-track 749 vs
d2game-track 784 double-counting the shared 670-row base; ROUND6's 626
double-counting the 22 widen1∩float overlaps; DEADFLAG_VERIFY_ALL's 959
predating animdata-w1). This suite IS the generator: it runs
tools/recomp/difftest/scale.py report (read-only) over every landed
family's frozen verdict set, dedupes the two documented overlaps, and
writes the canonical table to docs/fleet/CANONICAL_CORPUS_REPORT.md's
numbers + build/glm2-canonical-corpus-report/ artifacts.

Family rows use each family's NEWEST full-corpus rerun (verdict
generation): flag-policy reruns for the gameexe base + widen1-3, the
deadflag-verify-all verified-policy reruns for widen5/6 + storm-widen1/2
+ d2game-w1/widen2, the fist-recognizer rerun for the float corpus, and
the frozen module reports for d2common w1/w2 + d2win w1 + d2client w1
(glm2-canonical-refresh bench #50: 21 families / 7 PEs). Refresh-2
(glm2-canonical-refresh-2, wave-44) folds the four families landed
since that refresh: d2win-widen2 (174 rows, 17 re-verify w1 -> 157
unique), d2cmp-w1 (67), d2gdi-w1 (42), d2net-w1 (63) — 25 families /
10 PEs. Refresh-3 (glm2-canonical-refresh-3, wave-44) folds the two
families landed since refresh-2: fog-w1 (96, Fog.dll — the 11th PE)
and d2client-widen2 (64, zero overlap with w1 by chained --exclude)
— 27 families / 11 PEs. Refresh-4 (glm2-canonical-refresh-3's own
succession beat, wave-44) folds the EIGHT families landed since
refresh-3: d2sound-w1 (86, D2sound.dll), d2gfx-w1 (71, D2gfx.dll),
d2glide-w1 (41, D2Glide.dll), d2ddraw-w1 (54, D2DDraw.dll),
d2direct3d-w1 (41, D2Direct3D.dll), bnclient-w1 (54, Bnclient.dll —
the corpus's first ordinal-base-1 module), fog-widen2 (54, Fog.dll
non-leaf pools) and d2sound-widen2 (172 — the first module census
CLOSED end-to-end, float_ord/float_cen through the fp80 path) — six
new PEs. STILL LANDED mid-flight (status docs materialized while this
instance worked; folded under the same rule — landed doc + stable
runs): d2lang-w1 (`d2l1-ver4`, 79, D2Lang.dll — cited at its NEWEST
verified-DEADFLAG generation per the deadflag-verify-all convention;
runs 1-5 AND ver1-4 all verdict-identical, asserted first-hand),
d2mcpclient-w1 (`d2m1-run3`, 79, D2MCPClient.dll — SIX classified
EMU-REP-FLAG-LEAK oracle-side DIVERGED rows: the harness's Unicorn
oracle leaks a CF/AF-clearing write across `rep movsb` while the SDM-
faithful lifted TU keeps the cmp's CF=1) and d2launch-w1
(`d2l1-run4-r2`, 41, D2Launch.dll — ONE classified budget-edge
placement FAIL at 20001, UNTRIAGED at 20002/40001, kept fail by the
lane's own pin). ELEVEN folds, nine new PEs, 27 → 38 families,
11 → 20 PEs. Refresh-4's own succession beat (glm2-canonical-
refresh-4, wave-44) folds the TWO families whose docs materialized
after that instance: d2multi-w1 (`d2mu1-run3`, 41, D2Multi.dll — the
21st PE; ordinal base 1 with exactly ONE export slot, the COM
`QueryInterface` 2-insn leaf; runs 1-4 verdict-identical, asserted
first-hand) and fog-w3 (`fog3-run3`, 109 — the Fog family CLOSED:
206/211 unique code ordinal VAs carry rows, the 5-VA residue named —
4 census-thunk aliases + re-created ord 10207, gate-skipped on its
2 unresolved-BRANCHIND records; runs 1-3 verdict-identical, asserted
first-hand). 38 → 40 families, 20 → 21 PEs. Refresh-5
(glm2-canonical-refresh-5, wave-44) folds the FOUR families landed
since refresh-4: d2glide-widen2 (`d2w2-run3`, 176 — the ENTIRE
remaining non-thunk census of D2Glide.dll, 51/51 op coverage, float
stratum exact under software fp80; zero w1 overlap by chained
--exclude), d2gdi-widen2 (`d2w2-run3`, 72 — non-thunk census CLOSED
114/114 with w1), d2net-widen2 (`d2n2-run3`, 73 — module census
CLOSED 136/136 with w1; its two UL rows are the same 664-byte CRT
jump-table dispatcher duplicated in the binary) and d2vidtst-w1
(`d2v1-run3`, 44 — the corpus's 22nd PE: the video-test module ships
as a base-install 1.14b EXE with ZERO exports, census strata only) —
+365 rows, 40 → 44 families, 21 → 22 PEs. Refresh-6 (glm2-canonical-refresh-6, wave-44) folds the
ONE family landed since refresh-5: d2cmp-widen2 (`d2m2-run3`, 343 —
the D2CMP float stratum + census non-leaf, zero w1 overlap by chained
--exclude; 317 V + 21 UL + 5 classified IE/budget-edge FAIL) — +343
rows, 44 → 45 families. Refresh-7 (glm2-canonical-refresh-7, wave-44)
folds the ONE family landed since refresh-6: d2launch-widen1
(`d2lw2-run3`, 169 — the D2Launch non-leaf pool, zero w1 overlap by
chained --exclude; 159 V + 9 UL + 1 RA; the leaf census CLOSES 40/40
with w1; zero FLOAT_* ops module-wide; first corpus on the
fp80-succession lifter) — +169 rows, 45 → 46 families. Refresh-8
(glm2-canonical-refresh-8, wave-44) folds the ONE family landed since
refresh-7: d2launch-widen2 (`d2lw3-run3`, 22 — the module-closing
remainder; D2Launch's non-thunk census CLOSED at 232/233, the CJ body
0x6fa71ba0 permanently gapped on its unresolved BRANCHIND) — +22 rows,
46 → 47 families. Still UNFOLDED
(raw runs only, no landed docs): d2common-w3 (run1, evidence pruned).

stdlib only; deterministic; SKIP-not-fail when build/ evidence is
pruned (hashes in the family docs are the provenance).
"""
import hashlib
import json
import subprocess
import sys
import time
import unittest
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "build" / "glm2-canonical-corpus-report"
DOC = ROOT / "docs" / "fleet" / "CANONICAL_CORPUS_REPORT.md"
SCALE = ROOT / "tools" / "recomp" / "difftest" / "scale.py"

# Mirrors scale.py CATEGORY (asserted equal in test_category_map_matches_scale).
VERDICT_CATEGORY = {
    "pass": "VERIFIED-IDENTICAL",
    "pass-prefix": "VERIFIED-PREFIX",
    "pass-deadflag": "VERIFIED-DEADFLAG",
    "pass-oracle-repleak": "ORACLE-REPLEAK",
    "untriaged-liveness": "UNTRIAGED-LIVENESS",
    "record-artifact": "RECORD-ARTIFACT",
    "fail": "DIVERGED",
    "flags": "DIVERGED-FLAGS",
    "lift-trap": "UNSUPPORTED-OPS",
    "inconclusive": "INCONCLUSIVE",
}
COLUMNS = ["VERIFIED-IDENTICAL", "VERIFIED-DEADFLAG", "ORACLE-REPLEAK",
           "UNTRIAGED-LIVENESS", "RECORD-ARTIFACT", "DIVERGED",
           "INCONCLUSIVE", "UNSUPPORTED-OPS"]

# (family label, report.json paths under build/, tool state) — list order is
# landing order: an entry in several families is owned by the FIRST family,
# which makes the family tables a partition (no double counting).
FAMILIES = [
    ("dsetup", ["glm2-gameexe-verified-sweep/dsetup-ver-1-run1/report.json",
                "glm2-gameexe-verified-sweep/dsetup-ver-1-run2/report.json"],
     "gameexe verified sweep ver-1 (0x407e50 __chkstk -> VERIFIED-DEADFLAG)"),
    ("storm", ["glm2-difftest-recover/storm-recover-run1/report.json"],
     "recover-lane rerun (the 60-smallest selection)"),
    ("stormcrypto", ["glm2-difftest-recover/stormcrypto-run1/report.json"],
     "recover-lane rerun (ords 501-518)"),
    ("gameexe114d", ["glm2-gameexe-verified-sweep/corpus-ver-1-run1/report.json"],
     "gameexe verified sweep ver-1 (3 rows VD)"),
    ("gameexe114dfloat", ["glm2-gameexe-verified-sweep/float-ver-1-run1/report.json"],
     "gameexe verified sweep ver-1 (3 rows VD)"),
    ("gameexe114d-widen1", ["glm2-gameexe-verified-sweep/widen1-ver-1-merged/report.json"],
     "gameexe verified sweep ver-1 merged (3 unique rows VD)"),
    ("gameexe114d-widen2", ["glm2-gameexe-verified-sweep/widen2-ver-r4-succ/report.json"],
     "gameexe verified sweep ver-1 merged (4 rows VD, 2 honest RA refolds)"),
    ("gameexe114d-widen3", ["glm2-gameexe-verified-sweep/widen3-ver-r4-succ/report.json"],
     "gameexe verified sweep ver-1 (5 rows VD, 1 honest RA refold)"),
    ("gameexe114d-widen4", ["glm2-gameexe-verified-sweep/widen4-ver-r4-succ/report.json"],
     "gameexe verified sweep ver-1 merged (6 rows VD, 3 honest RA refolds)"),
    ("gameexe114d-widen5", ["glm2-deadflag-verify-all/r5-ver-1/report.json"],
     "deadflag-verify-all verified rerun (7 rows VD)"),
    ("gameexe114d-widen6", ["glm2-deadflag-verify-all/r6-ver-1/report.json"],
     "deadflag-verify-all verified rerun (4 rows VD)"),
    ("storm-widen1", ["glm2-storm-module-difftest/stormw1-run4-srec/report.json"],
     "shr-record-repair succession rerun (62 rows; the 0x6ffcd5a0 "
     "DIVERGED and the 0x6ffcd600 RECORD-ARTIFACT both verify pass "
     "under the result-based shr SF/ZF/PF record repair — pcodelift "
     "7610c85f; doc delta 670->749 at its landing generation)"),    ("storm-widen2", ["glm2-deadflag-verify-all/sw2-ver-1/report.json"],
     "deadflag-verify-all verified rerun (4 rows VD)"),
    ("storm-widen3", ["glm2-storm-widen3/stormw3-run1/report.json"],
     "frozen widen3 report (12/12 pass)"),
    ("d2game-w1", ["glm2-deadflag-verify-all/d2w1-ver-1/report.json"],
     "deadflag-verify-all verified rerun (1 row VD)"),
    ("d2game-widen2", ["glm2-deadflag-verify-all/d2w2-ver-3-succ/report.json"],
     "d2game widen2 corpus, re-verified refresh-30 on the current lifter under the verified-deadflag policy (57 rows — 53 V + 2 pass-deadflag + 1 RA + 1 INC: 0x6fc696d0's RA does not reproduce on 9fbe9f75, the two pass-deadflag rows hold under the wrapper recipe, ZERO pass->X, x2 stable)"),
    ("d2game-widen3", ["glm2-d2game-widen3/d2w3-run1/report.json"],
     "D2Game widen3 corpus, landed refresh-37 on the current lifter "
     "(63 rows — 59 V + 4 §11 UL with per-seed pins, each keeping >=1 "
     "clean seed; the ordinal frontier is CLOSED 49/49 and the 16-body "
     "float census is EXHAUSTED (widen2 6 + widen3 10); 0 RA / 0 "
     "DIVERGED / 0 fail; ZERO pass->X, x2 stable)"),
    ("d2game-widen4", ["glm2-d2game-widen4/d2w4-run1/report.json"],
     "D2Game widen4 corpus, landed refresh-38 on the current lifter "
     "(60 rows — 58 V + 2 §11 UL with per-seed pins; 0 RA / 0 "
     "DIVERGED / 0 fail; ZERO pass->X, x2 stable)"),

    ("animdata-w1", ["glm2-animdata-consumer-difftest/ad-run1/report.json"],
     "frozen animdata report (22/22 pass)"),
    ("d2common-w1", ["glm2-d2common-difftest/d2c1-w3-regen/report.json"],
     "D2Common first-stratum corpus, re-generated refresh-31 on the "
     "current lifter (280 rows — 273 V + 6 UL + 1 RA: ord 10621 "
     "0x6fd75d10's classified DIVERGED does not reproduce on 9fbe9f75 "
     "(falls to §11 UL) and 0x6fd6a210's RA reclassifies §11; ZERO "
     "pass->X, x2 stable)"),
    ("d2common-w2", ["glm2-d2common-w3/d2w3-run1/report.json"],
     "d2common widen2 corpus, re-verified refresh-25 on the current lifter (977 rows — 964 V + 11 UL + 2 RA; the w3 re-generation on 7d15b2ff moved ZERO verdicts, x2 stable, exactly 1 named per-seed move repair-attributable; the RA-4 fire only at 60001, generation-invariant; doc delta 5031->5215)"),

    ("d2win-w1", ["glm2-d2win-difftest/d2u1-run3/report.json"],
     "frozen D2Win report (70 rows, static-CRT verified)"),
    ("d2client-w1", ["glm2-d2client-difftest/d2l1-run3/report.json"],
     "frozen D2Client report (64 rows, zero DIVERGED)"),
    # -- refresh-2 folds (wave-44, landed after the gameexe sweep) ----------
    ("d2cmp-w1", ["glm2-d2cmp-difftest/d2m1-run4-succ1/report.json"],
     "D2CMP first-stratum corpus, re-verified refresh-34 on the current lifter (67 rows — 57 V + 9 UL + 1 RA: three RA rows [0x6fe1f650, 0x6fe208f0, 0x6fe20adb] reclassify §11 — the record witnesses no longer reproduce on 9fbe9f75; 0x6fe1ea00's RA holds; ZERO pass->X, x2 stable)"),

    ("d2gdi-w1", ["glm2-d2gdi-difftest/d2g1-run3/report.json"],
     "frozen D2Gdi report (42 rows, export surface 4/4)"),
    ("d2net-w1", ["glm2-d2net-difftest/d2n1-run3/report.json"],
     "frozen D2Net report (63 rows, ord_call 35/35)"),
    ("d2win-widen2", ["glm2-d2win-widen2/d2w2-run3/report.json"],
     "frozen D2Win widen2 report (174 rows; 17 re-verify w1 -> 157 "
     "unique; verify-r2 x2 == run3)"),
    # -- refresh-3 folds (wave-44, landed after refresh-2) -------------------
    ("fog-w1", ["glm2-fog-difftest/fog1-w3-regen/report.json"],
     "fog widen1 corpus, re-verified refresh-27 on the current lifter (96 rows — 83 V + 11 UL + 1 RA + 1 INC; the full-family re-generation on 7d15b2ff moved ZERO verdicts, x2 stable)"),

    ("d2client-widen2", ["glm2-d2client-widen2/d2l2-run3/report.json"],
     "frozen D2Client widen2 report (64 rows, zero w1 overlap; doc "
     "delta 2573->2637)"),
    ("d2client-widen3", ["glm2-d2client-widen3/d2l3-run/report.json"],
     "D2Client widen3 corpus, landed refresh-36 on the current lifter "
     "(112 rows — 111 V + 1 §11 UL 0x6fb09500 whose doubled-budget "
     "probe upgrades s0 to a proven RA with zero stream difference; "
     "56 rows in the new 201-400-insn deep band; widen2's INT_DIV/"
     "INT_REM gap closed by this slice's CRT helpers; ZERO pass->X, "
     "x2 stable; D2Client verified 238/1971 = 12.08%)"),
    ("d2client-widen4", ["glm2-d2client-widen4/d2l4-live-succ/report.json"],
     "D2Client widen4 corpus, landed refresh-39 on the live lifter "
     "(135 rows — 126 V + 1 RA + 8 §11 UL; ZERO pass->X, x2 stable; "
     "the runs reproduce the old-lifter shape exactly — clean hold; "
     "D2Client verified 364/1971 = 18.47%)"),
    ("d2client-widen5", ["glm2-d2client-widen5/d2l5-run/report.json"],
     "D2Client widen5 corpus, landed refresh-40 via the fp80 wrapper "
     "(253 rows — 246 V + 5 §11 UL + 1 RA + 1 INC; ZERO pass->X, x2 "
     "stable; D2Client verified 610/1971 = 30.95%)"),
    ("d2client-widen6", ["w82-flagfix/d2l6-run3-flagfix/report.json"],
     "D2Client widen6 corpus, landed refresh-41 via the fp80 wrapper "
     "(1,280 rows — the shallow non-leaf stratum, the LAST clean "
     "D2Client stratum; 1,249 V + 28 §11 UL + 2 RA + 1 classified "
     "DIVERGED 0x6fb9d08d: the memory-form FLAG_POLICY gap witnessed "
     "in D2Client — the same named class impl-parity2 found; ZERO "
     "pass->X, x2 stable; D2Client verified 1,859/1,971 = 94.3%). "
     "Refresh-42 (2026-10-12, root): the 33-row non-pass stratum "
     "re-classified under the unary flag rule (run.py 582f3040, "
     "w82-flagfix/reclass-1/2, x2 identical) — the DIVERGED row "
     "0x6fb9d08d lands the flag_artifact record (dec @0x6fb9d094, "
     "OF/PF UNSAT for own images, stream identical) and reclassifies "
     "RECORD-ARTIFACT; every other row holds; ZERO pass->X"),
    # -- refresh-4 folds (wave-44, landed after refresh-3) -------------------
    ("d2sound-w1", ["glm2-d2sound-difftest/d2s1-run3/report.json"],
     "frozen D2sound report (86 rows, 12th PE; doc delta 2838->2924)"),
    ("d2gfx-w1", ["glm2-d2gfx-difftest/d2f1-run3/report.json"],
     "frozen D2gfx report (71 rows; doc delta 2838->2909)"),
    ("d2glide-w1", ["glm2-d2glide-difftest/d2gl1-run3/report.json"],
     "frozen D2Glide report (41 rows; doc delta 2838->2879)"),
    ("d2ddraw-w1", ["glm2-d2ddraw-difftest/ddw1-run3/report.json"],
     "frozen D2DDraw report (54 rows; doc delta 2774->2828)"),
    ("bnclient-w1", ["glm2-bnclient-difftest/bnclient1-run3/report.json"],
     "frozen Bnclient report (54 rows, ordinal base 1; doc delta "
     "2838->2892)"),
    ("fog-widen2", ["glm2-fog-widen2/fog2-run6-succ1/report.json"],
     "Fog widen2 corpus, re-verified refresh-34 on the current lifter (54 rows — 44 V + 4 pass-deadflag + 3 RA + 3 UL: 0x6ff6c480's RA reclassifies §11 — the UNSAT flag-record witness after the or @0x6ff6c482 no longer trips on 9fbe9f75; ZERO pass->X, x2 stable)"),

    ("d2direct3d-w1", ["glm2-d2direct3d-difftest/d3r1-run3/report.json"],
     "frozen D2Direct3D report (41 rows; doc delta 3144->3185)"),
    ("d2sound-widen2", ["glm2-d2sound-widen2/d2w2-run7-succ1/report.json"],
     "D2Sound widen2 corpus, re-verified refresh-34 on the current lifter (172 rows — 166 V + 6 UL, ZERO RA: 0x6f9e3770's RA upgrades to pass — the UNSAT PF/ZF record after the shr @0x6f9e37eb is gone on 9fbe9f75 (a named repair win); ZERO pass->X, x2 stable)"),

    ("d2lang-w1", ["glm2-d2lang-difftest/d2l1-ver5-40001/report.json"],
     "placement-succession verified D2Lang report (79 rows at the "
     "40001 window under the verified deadflag policy; the 0x6fc44d40 "
     "placement FAIL verifies pass-deadflag exactly as the doc's "
     "doubled-window probe predicted; runs 1-5 AND ver1-4 verdict-"
     "identical at 20001, ver5==ver6 at 40001; 1 classified placement-"
     "record RA remains)"),
    ("d2mcpclient-w1", ["glm2-d2mcpclient-difftest/d2m1-run4-repleak/report.json"],
     "EMU-REP-FLAG-LEAK succession rerun (79 rows; the 6 classified "
     "oracle-leak rows now pass-oracle-repleak with per-seed witnesses "
     "frozen as data — run3's 6 DIVERGED are gone; doc delta "
     "3239->3318 at its landing generation)"),
    ("d2launch-w1", ["glm2-d2launch-difftest/d2l1-ver7-40001/report.json"],
     "placement-succession verified D2Launch report (41 rows at the "
     "40001 window under the verified deadflag policy — the 0x6fa858d0 "
     "placement FAIL verifies pass-deadflag exactly as the doc's "
     "20002/40001 probe predicted; three UL rows upgrade to "
     "pass-deadflag and one to proven RA; the entire export surface "
     "verifies; ver7 == ver8)"),
    # -- refresh-4 succession folds (wave-44; docs materialized after the
    #    predecessor refresh-4 instance) -----------------------------------
    ("d2multi-w1", ["glm2-d2multi-difftest/d2mu1-run3/report.json"],
     "frozen D2Multi report (41 rows, 21st PE; ordinal base 1, ONE "
     "slot = the COM QueryInterface leaf; runs 1-4 identical; doc "
     "delta 3226->3267 at its seven-family snapshot scope)"),
    ("fog-w3", ["glm2-fog-w3/fog3-run3/report.json"],
     "frozen Fog w3 closure report (109 rows; runs 1-3 verdict-"
     "identical; 206/211 code ordinal VAs, ord 10207 gate-skipped; "
     "doc delta 3651->3760)"),
    # -- refresh-5 folds (wave-44, landed after refresh-4) -------------------
    ("d2glide-widen2", ["glm2-d2glide-widen2/d2w2-run3/report.json"],
     "frozen D2Glide widen2 report (176 rows, non-thunk census closed; "
     "zero w1 overlap by chained --exclude, asserted; 51/51 op "
     "coverage; doc delta 3760->3936)"),
    ("d2gdi-widen2", ["glm2-d2gdi-widen2/d2w2-run3/report.json"],
     "frozen D2Gdi widen2 report (72 rows, non-thunk census closed "
     "114/114 with w1; zero w1 overlap by chained --exclude, "
     "asserted; doc delta 3760->3832)"),
    ("d2net-widen2", ["glm2-d2net-widen2/d2n2-run3/report.json"],
     "frozen D2Net widen2 report (73 rows, module census closed "
     "136/136 with w1; zero w1 overlap by chained --exclude, "
     "asserted; doc delta 3760->3833)"),
    ("d2vidtst-w1", ["glm2-d2vidtst-difftest/d2v1-run3/report.json"],
     "frozen D2VidTst report (44 rows, the corpus's 22nd PE — the "
     "video-test module ships as a base-install 1.14b EXE with ZERO "
     "exports, census strata only; disjoint by address space; doc "
     "delta 3760->3804)"),
    # -- refresh-6 folds (wave-44, landed after refresh-5) -------------------
    ("d2cmp-widen2", ["glm2-d2cmp-widen2/d2m2-w3-regen3/report.json"],
     "d2cmp widen2 corpus, re-generated refresh-29 on the current lifter AND the sentinel-parity harness (343 rows — 320 V + 20 UL + 3 RA, ZERO lift-traps: the 0x6fe20070 intra-body computed jump verifies outright once d2r_dispatch treats a transfer to the return sentinel as a clean activation end (alt_seeds supplement + bail longjmp); the old generation's 3 classified DIVERGED still do not reproduce; ZERO pass->X, x2 stable; lifter 7d15b2ff). Refresh-44 (2026-10-12, root): 19 of the 20 UL rows re-cited under the verified-deadflag policy via the promoted wrapper (w82-run3/d2cmp-wrapper, seeds 8, prefix 20001 — 14 VD + 5 RA confirmed; 0x6fe210fb stays §11 UL as the documented budget-edge placement row: fails seed 0 at 20001, passes all 8 seeds at the 40001 probe), ZERO pass->X. Refresh-49 (2026-10-12, root): 0x6fe210fb re-cites under the memory-form cmp policy (run.py 2adbbe26 — the M1/M2 memory branch, operand value witnessed from the oracle page snapshot) and verifies RECORD-ARTIFACT; ZERO pass->X, x2 (w82-run3/d2cmp-wrapper-memform-r2/r3)"),


    # -- refresh-7 folds (wave-44, landed after refresh-6) -------------------
    ("d2launch-widen1", ["glm2-d2launch-widen1/d2lw2-run3/report.json"],
     "frozen D2Launch widen1 report (169 rows, non-leaf pool first; "
     "zero w1 overlap by chained --exclude, asserted; leaf census "
     "CLOSED 40/40 with w1; zero FLOAT_* p-code ops module-wide; "
     "first D2Launch corpus on the fp80-succession lifter 086f5d1e; "
     "doc delta 4468->4637)"),
    # -- refresh-8 folds (wave-44, landed after refresh-7) -------------------
    ("d2launch-widen2", ["glm2-d2launch-widen2/d2lw3-run3/report.json"],
     "frozen D2Launch widen2 report (22 rows, the module-closing "
     "remainder; non-thunk census CLOSED 232/233 — the CJ body "
     "0x6fa71ba0 permanently gapped on its unresolved BRANCHIND; zero "
     "w1/widen1 overlap by chained --exclude, asserted; doc delta "
     "4637->4659)"),
    # -- refresh-9 folds (wave-44, landed after refresh-8) -------------------
    ("d2vidtst-widen2", ["glm2-d2vidtst-widen2/d2w2-ver-full/report.json"],
     "d2vidtst widen2 corpus, re-verified refresh-32 (190 rows — 183 V + 4 pass-deadflag + 1 UL + 1 INC + 1 RA: the 0x004068c5 classified DIVERGED falls to §11 UL at prefix 60000 — its test-eax CF/PF stores are elided and never consumed in the whole window; ZERO pass->X, x2 stable)"),

    # -- refresh-10 folds (wave-44, landed after refresh-9) ------------------
    ("d2gfx-widen2", ["glm2-d2gfx-widen2/d2fw2-ver-r4-succ/report.json"],
     "D2Gfx widen2 corpus, re-verified refresh-33 on the current toolchain at prefix 60000 (182 rows — 177 V + 5 UL: 0x6faa68ac's classified DIVERGED falls to §11 UL, the witness holding at 55715 instructions; ZERO pass->X, x2 stable)"),

    # -- refresh-11 folds (wave-44, landed after refresh-10) -----------------
    ("d2ddraw-widen2", ["glm2-d2ddraw-widen2/ddw2-ver-20001/report.json"],
     "late-flush landed D2DDraw widen2 report (109 rows — 105 V + 4 "
     "named UL, zero fail/trap/RA at prefix 20001; probe-seeds8: 1 "
     "proven RA at 40001, probe evidence not folded; zero w1 overlap "
     "by chained --exclude, asserted; root late-flush landing after "
     "the lane went quiet post-run pre-write)"),
    # -- refresh-12 folds (wave-44, landed after refresh-11) -----------------
    ("bnclient-widen2", ["glm2-bnclient-widen2/bnc2-ver-20001/report.json"],
     "verified-deadflag succession rerun at prefix 20001 under the "
     "verified policy (236 rows — 229 V + 6 VD + 1 proven RA, 0 UL/FAIL; "
     "the 0x6ff2b240 RA exactly as the probe predicted; 11 witnesses "
     "frozen as data; zero w1 overlap by chained --exclude, asserted; "
     "doc delta 5140->5376)"),
    # -- refresh-13 folds (wave-44, root direct landing after the lane -----
    # -- stalled pre-write) --------------------------------------------------
    ("d2gfx-w3", ["glm2-d2gfx-widen2/w3-run4-lp/report.json"],
     "root direct landing D2Gfx w3 report, refined refresh-16 (11 rows "
     "— the over-200 census bodies; 8 V + 3 UL, ZERO DIVERGED: the "
     "0x6faa1970 prefix-budget fail re-witnessed untriaged-liveness at "
     "prefix 60001 on the current lifter 7d15b2ff, x2 stable in "
     "w3-run4/5-lp; zero w1/w2 overlap, asserted; D2Gfx non-CJ census "
     "264/278; doc delta 5376->5387)"),
    # -- refresh-14 folds (wave-44) ------------------------------------------
    ("d2direct3d-widen2", ["glm2-d2direct3d-widen2/d3w2-run3/report.json"],
     "landed D2Direct3D widen2 report (177 rows — the census remainder; "
     "171 V + 6 named UL, zero fail/trap/RA; census CLOSED 218/218 = "
     "every non-thunk body; zero w1 overlap by chained --exclude, "
     "asserted; doc delta 5387->5564)"),
    # -- refresh-15 folds (wave-44) ------------------------------------------
    ("d2lang-widen1", ["glm2-d2lang-widen1/d2l2-run8-succ/report.json"],
     "D2Lang widen1 corpus, re-verified refresh-33 (140 rows — 132 V + 8 UL: 0x6fc45f80's classified DIVERGED (the pre-repair generation's flag-record emit defect) does not reproduce on 9fbe9f75 and falls to §11 UL at prefix 60001; ZERO pass->X, x2 stable)"),

    # -- refresh-17 folds (wave-44) ------------------------------------------
    ("d2mcpclient-w2", ["glm2-d2mcpclient-widen2/d2m2-run1/report.json"],
     "lane-landed D2MCPClient widen2 report (82 rows — 79 V + 2 "
     "pass-oracle-repleak witnessed EMU-REP-FLAG-LEAK + 1 UL §11 "
     "budget-edge; zero DIVERGED; x3 + realenv lifter-pinning "
     "equivalence on 7d15b2ff; zero w1 overlap by chained --exclude "
     "over all 79, asserted; D2MCPClient census CLOSED 161/162 non-"
     "thunk, the 0x6fa54298 BRANCHIND body gapped; doc delta "
     "5704->5786)"),
    # -- refresh-18 folds (wave-44, root BRANCHIND closure) -------------------
    ("d2launch-cj", ["glm2-d2launch-widen2/cj-probe/report.json"],
     "root probe closing the widen2 'permanent named gap' (1 row: "
     "0x6fa71ba0 vtable tail-jump jmp [eax+0x10] — VERIFIED-IDENTICAL "
     "x2 via the --supplement merge path; seeds 4 emu=ok/lifted=ok; "
     "D2Launch non-thunk census 233/233 FULLY CLOSED)"),
    ("d2mcpclient-iat", ["glm2-d2mcpclient-widen2/iat-probe/report.json"],
     "root probe closing the widen2 gap (1 row: 0x6fa54298 IAT "
     "tail-jumps jmp [0x6fa570f4]/[0x6fa570f0] — VERIFIED-IDENTICAL "
     "x2, already in the module export, selection-policy gap only; "
     "D2MCPClient census 162/162 FULLY CLOSED)"),
    ("storm-gated", ["glm2-storm-module-difftest/gated-probe/report.json"],
     "root sweep probe of Storm's three census-gated computed_jump "
     "bodies (3 rows: 0x6ffb5b60 739B + 0x6ffbb320 644B "
     "VERIFIED-IDENTICAL x2, all seeds ok/ok; 0x6ffdf230 45B "
     "non-pass classified — 3 seeds record-artifact 'flag record UNSAT "
     "for its own operand' + 1 seed §11 UL; zero fail/trap; lifter "
     "7d15b2ff; export via export_pcode.py per-address filters)"),
    # -- refresh-20 folds (wave-44, root gated-body sweep: the recurring
    # -- 45/7/7+114 MSVC idiom set; 258 ops / 20 distinct ops per module) ----
    ("d2cmp-gated", ["glm2-d2cmp-widen2/gated-probe/report.json"],
     "root sweep probe of D2CMP's four census-gated bodies (4 rows, "
     "ALL VERIFIED-IDENTICAL x2: 0x6fe20e90 45B + 0x6fe20ec4/ "
     "0x6fe20ecb 7B pair + 0x6fe21086 114B; lifter 7d15b2ff)"),
    ("d2game-gated", ["glm2-d2game-widen2/gated-probe-clean/report.json",
     "glm2-d2game-widen2/114b-cases/report.json"],
     "root sweep probe of D2Game's gated bodies, clean slice (3 rows, "
     "ALL VERIFIED-IDENTICAL x2: 0x6fd207f8 45B + 0x6fd2082c/ "
     "0x6fd20833 7B pair; the 114B 0x6fd209ee instance is the idiom's "
     "one hold-out — oracle fault-esp seeds, the same routine verifies "
     "in d2cmp+d2vidtst, needs case-derivation work)"),
    ("d2vidtst-gated", ["glm2-d2vidtst-widen2/gated-probe/report.json"],
     "root sweep probe of D2VidTst's four census-gated bodies (4 "
     "rows, ALL VERIFIED-IDENTICAL x2: 0x0040665a 45B + "
     "0x0040668e/0x00406695 7B pair + 0x00406850 114B; lifter "
     "7d15b2ff)"),
    # -- refresh-21 folds (wave-44, root gated-body sweep: d2client) ----------
    ("d2client-gated", ["glm2-d2client-widen2/gated-probe/report.json"],
     "root sweep probe of D2Client's six census-gated bodies (6 rows, "
     "ALL VERIFIED-IDENTICAL x2, every seed pass: 0x6fae4fe0 124B + "
     "0x6fafdc60 167B with six BRANCHINDs (2 Ghidra-resolved) + the "
     "45/7/7/114 idiom set 0x6fb99d0b/3f/46/f01; lifter 7d15b2ff)"),
    # -- refresh-22 folds (wave-44, root gated-body sweep: d2gfx) -------------
    ("d2gfx-gated", ["glm2-d2gfx-widen2/gated-probe/report.json"],
     "root sweep probe of D2Gfx's thirteen census-gated bodies (13 "
     "rows, ALL VERIFIED-IDENTICAL x2: the 8B jmp-[eax+d] trio "
     "0x6faa3c10/30/50, 20B/19B pair 0x6faa3f20/3f50, 102B "
     "0x6faa41f0, 11B 0x6faa4c70, 42B pair 0x6faa4c80/4e40, and the "
     "45/7/7/114 idiom set 0x6faa5595/c9/d0/578b; a few oracle "
     "fault-esp seeds inconclusive — no-evidence inputs; lifter "
     "7d15b2ff)"),
    # -- refresh-23 folds (wave-44, root gated sweep: Game.exe, the final pool)
    ("gameexe-gated", ["glm2-gameexe-corpus/gated-probe/report.json"],
     "root sweep probe of Game.exe's 102 census-gated computed_jump "
     "bodies (102 rows: 101 VERIFIED-IDENTICAL + 1 §11 "
     "UNTRIAGED-LIVENESS 0x4f6830 — the dead-flag prefix class, x2 "
     "stable; ZERO fail/trap; 111 BRANCHINDs in the filtered export, "
     "7 Ghidra-resolved; mean oracle coverage 85%, 67 bodies at 100%; "
     "lifter 7d15b2ff)"),
]

TOOL_SHA256 = {p: hashlib.sha256((ROOT / p).read_bytes()).hexdigest()
               for p in ("tools/recomp/difftest/scale.py",
                         "tools/recomp/difftest/run.py",
                         "tools/recomp/difftest/compare.py",
                         "tools/recomp/pcodelift.py")}

# Roll-up denominators published by the superseded lanes (pinned drift).
DRIFT = {
    "shared_base_670": 670,        # storm-widen1 roll-up (both tracks cite it)
    "storm_track_749": 749,        # STORM_WIDEN3.md: 670 + widen2 67 + widen3 12
    "d2game_track_784": 784,       # D2GAME_WIDEN2.md: 670 + d2w1 57 + d2w2 57
    "all_track_863": 863,          # 749 + 784 - 670 (storm-widen3 PROPOSALS 2)
    "round6_626": 626,             # DIFFTEST_ROUND6.md gameexe cumulative
    "widen1_float_overlap": 22,    # admitted double count inside the 626
    "deadflag_959": 959,           # DEADFLAG_VERIFY_ALL.md universe (= 863 + 96)
    "storm_crypto_overlap": 1,     # FUN_6ffcd9b0 in storm AND stormcrypto
    "canonical_958": 958,          # predecessor's canonical (17 families)
    "raw_landed_981": 981,         # predecessor's raw landed rows
    # glm2-canonical-refresh (bench #50): intermediate denominators proposed
    # while the four new families landed, each predating another's landing.
    "w2_proposal_2215": 2215,      # d2common-widen2 PROPOSALS 1: 958+280+977
    "d2win_proposal_1308": 1308,   # d2win PROPOSALS 4: 958+280+70 (no w2/d2l1)
    "d2client_proposal_1302": 1302,  # d2client PROPOSALS 1: 958+280+64 (no w2)
    "roster_d2client_62": 62,      # wave-roster header: 62 = PASS count
    "d2client_rows_64": 64,        # landed report.json rows (62 V + 2 UL)
    "deadflag_prose_conversions_13": 13,  # DEADFLAG_VERIFY_ALL.md prose slip
    "deadflag_table_conversions_11": 11,  # its own table: 11 + 11 re-asserted
    # the refreshed canonical denominator (21 families)
    "raw_landed_2372": 2372,
    "canonical_2349": 2349,
    # glm2-gameexe-verified-sweep (bench #56): the 31 gameexe-side
    # untriaged rows swept under the opt-in verified DEADFLAG policy —
    # 25 unique rows converted on witnesses, 6 honest UNSAT-record
    # refolds (their budget-edge seeds witnessed pass-deadflag)
    "gameexe_sweep_targets_31": 31,
    "gameexe_sweep_conversions_25": 25,
    "gameexe_sweep_refolds_6": 6,
    # glm2-canonical-refresh-2 (wave-44): the four families folded since
    # the 21-family refresh + their published delta proposals.
    "d2win_w1_widen2_overlap": 17,  # widen2 doc: 174 rows, 17 re-verify w1
    "d2cmp_proposal_2416": 2416,    # D2CMP_MODULE_DIFFTEST: 2349 + 67
    "widen2_proposal_2506": 2506,   # D2WIN_WIDEN2: 2349 + 157 new
    # the refreshed canonical denominator (25 families)
    "raw_landed_2718": 2718,
    "canonical_2678": 2678,
    # glm2-canonical-refresh-3 (wave-44): the two families folded since
    # refresh-2 + the family lanes' own published delta proposals (each
    # cites a same-day snapshot of the denominator, each superseded).
    "d2net_proposal_2479": 2479,    # D2NET_MODULE_DIFFTEST: 2416 + 63
    "fog_proposal_2521": 2521,      # FOG_MODULE_DIFFTEST combined-before
    "fog_proposal_2617": 2617,      # FOG_MODULE_DIFFTEST combined-after
    "d2lw2_proposal_2573": 2573,    # D2CLIENT_WIDEN2 combined-before
    "d2lw2_proposal_2637": 2637,    # D2CLIENT_WIDEN2 combined-after
    # the refreshed canonical denominator (27 families)
    "raw_landed_2878": 2878,
    "canonical_2838": 2838,
    # glm2-canonical-refresh-4 (wave-44): the EIGHT families folded since
    # refresh-3 + the family lanes' own published delta proposals (each
    # cites a same-day snapshot of the denominator; sibling lanes were in
    # flight and are missing from each base).
    "ds1_proposal_2924": 2924,      # D2SOUND_MODULE_DIFFTEST: 2838 + 86
    "d2gfx_proposal_2909": 2909,    # D2GFX_MODULE_DIFFTEST: 2838 + 71
    "d2glide_proposal_2879": 2879,  # D2GLIDE_MODULE_DIFFTEST: 2838 + 41
    "d2ddraw_base_2774": 2774,      # D2DDRAW_MODULE_DIFFTEST base: 2678 + 96
    "d2ddraw_proposal_2828": 2828,  # ... + 54
    "bnc_proposal_2892": 2892,      # BNCLIENT_MODULE_DIFFTEST: 2838 + 54
    "post3_base_3144": 3144,        # 2838 + d2sound 86 + d2gfx 71 +
                                    # d2ddraw 54 + d2glide 41 + bnclient 54
    "fogw2_proposal_3198": 3198,    # FOG_WIDEN2: 3144 + 54
    "d2d3d_proposal_3185": 3185,    # D2DIRECT3D_MODULE_DIFFTEST: 3144 + 41
    "d2sw2_base_3239": 3239,        # 2838 + 86+71+41+54+54+54+41
    # mid-flight landings, folded in the same beat (each cites the 3239
    # base or an older snapshot; none includes d2sound-widen2's 172)
    "d2lang_proposal_3318": 3318,   # D2LANG_MODULE_DIFFTEST: 3239 + 79
    "d2mcpc_proposal_3318": 3318,   # D2MCPCLIENT_MODULE_DIFFTEST: 3239 + 79
    "d2mcpc_union_3569": 3569,      # its named disjoint union 3239+79+79+172
    "d2launch_proposal_2920": 2920, # D2LAUNCH_MODULE_DIFFTEST: 2879 + 41
    # the eight-family fold's intermediate denominator, superseded the
    # same beat by the mid-flight landings' fold
    "raw_landed_3451": 3451,
    "canonical_3411": 3411,
    # the refreshed canonical denominator (38 families)
    "raw_landed_3650": 3650,
    "canonical_3610": 3610,
    # glm2-canonical-refresh-4's succession beat (wave-44): the two
    # families landed after the predecessor refresh-4 instance, each
    # citing a same-day snapshot base.
    "d2multi_base_3226": 3226,      # D2MULTI_MODULE_DIFFTEST: 2838 + 388
                                    # (its seven w1 families; predates the
                                    # refresh-4 fold's +384 and fog-w3)
    "d2multi_proposal_3267": 3267,  # its combined-after
    "d2multi_snapshot_gap_384": 384,  # fog-widen2 54 + d2sound-widen2 172
                                      # + d2lang 79 + d2mcpclient 79 — the
                                      # landed families its snapshot omits
    "fogw3_base_3651": 3651,        # FOG_W3 delta: canonical 3610 + 41
                                    # (= 2838 + its twelve families' 813)
    "fogw3_proposal_3760": 3760,    # its combined-after == the canonical
    # fog-w3's delta-table SPLIT inherits the two prose drifts pinned at
    # the predecessor instance (d2lang's default-generation UL/RA/VD and
    # d2launch's +5-UL/0-D table slip): its row total 3760 and its
    # V/RA/INC/UO columns are exact; VD/UL/D are prose-shifted
    "fogw3_doc_split_vd_47": 47,    # = 48 - d2lang's prose 0-VD
    "fogw3_doc_split_ul_95": 95,    # = 93 + d2lang's prose 2-UL
    "fogw3_doc_split_d_10": 10,     # = 11 - d2launch's prose 0-D
    # the refreshed canonical denominator (40 families)
    "raw_landed_3800": 3800,
    "canonical_3760": 3760,
    "vi_at_refresh4_3564": 3564,    # canonical VI at the 40-family base
    "ul_at_refresh4_93": 93,        # canonical UL at the 40-family base
    "d_at_refresh4_11": 11,         # canonical DIVERGED at the 40-family base
    "ra_at_refresh4_38": 38,        # canonical RECORD-ARTIFACT then
    "inc_at_refresh4_2": 2,         # canonical INCONCLUSIVE then
    "vd_at_refresh4_48": 48,        # canonical VERIFIED-DEADFLAG then
                                    # (+4 at the static deadflag succession)
    "uo_at_refresh4_4": 4,          # canonical UNSUPPORTED-OPS then
                                    # (d2sound's 4 fp80 CALLOTHER rows,
                                    # VERIFIED by the succession fda19f0)
    # glm2-canonical-refresh-5 (wave-44): the FOUR families landed since
    # refresh-4, each citing the 3760 base in its own delta table (each
    # superseded by this fold; the four lanes landed out of order so no
    # doc sees another's rows).
    "d2glidew2_proposal_3936": 3936,  # D2GLIDE_WIDEN2: 3760 + 176
    "d2gdiw2_proposal_3832": 3832,    # D2GDI_WIDEN2: 3760 + 72
    "d2netw2_proposal_3833": 3833,    # D2NET_WIDEN2: 3760 + 73
    "d2vidtst_proposal_3804": 3804,   # D2VIDTST_MODULE_DIFFTEST: 3760 + 44
    # the refreshed canonical denominator (44 families)
    "raw_landed_4165": 4165,
    "canonical_4125": 4125,
    # glm2-canonical-refresh-6 (wave-44): the ONE family landed since
    # refresh-5, citing the 4125 base in its own delta table.
    "d2cmpw2_proposal_4468": 4468,    # D2CMP_WIDEN2: 4125 + 343
    # the refreshed canonical denominator (45 families)
    "raw_landed_4508": 4508,
    "canonical_4468": 4468,
    # glm2-canonical-refresh-7 (wave-44): the ONE family landed since
    # refresh-6, citing the 4468 base in its own delta table.
    "d2lww1_proposal_4637": 4637,     # D2LAUNCH_WIDEN1: 4468 + 169
    # the refreshed canonical denominator (46 families)
    "raw_landed_4677": 4677,
    "canonical_4637": 4637,
    # glm2-canonical-refresh-8 (wave-44): the ONE family landed since
    # refresh-7, citing the 4637 base in its own delta table.
    "d2lww2_proposal_4659": 4659,     # D2LAUNCH_WIDEN2: 4637 + 22
    # the refreshed canonical denominator (47 families)
    "raw_landed_4699": 4699,
    "canonical_4659": 4659,
    # refresh-11 (wave-44, root late-flush): the d2ddraw-widen2 corpus
    # — 109 rows.
    "raw_landed_5071": 5071,
    "raw_landed_5180": 5180,
    "canonical_5031": 5031,
    "canonical_5140": 5140,
    # refresh-12 (wave-44): the bnclient-widen2 corpus — 236 rows.
    "raw_landed_5416": 5416,
    "canonical_5376": 5376,
    # refresh-13 (wave-44, root direct landing): the d2gfx-w3 corpus —
    # 11 rows.
    "raw_landed_5427": 5427,
    "canonical_5387": 5387,
    # refresh-14 (wave-44): the d2direct3d-widen2 corpus — 177 rows.
    "raw_landed_5604": 5604,
    "canonical_5564": 5564,
    # refresh-15 (wave-44): the d2lang-widen1 corpus — 140 rows.
    "raw_landed_5744": 5744,
    "canonical_5704": 5704,
    # refresh-17 (wave-44): the d2mcpclient-widen2 corpus — 82 rows.
    "raw_landed_5826": 5826,
    "canonical_5786": 5786,
    # refresh-18 (wave-44): the two BRANCHIND closure probes — 1 row each.
    "raw_landed_5828": 5828,
    "canonical_5788": 5788,
    # refresh-19 (wave-44): the storm gated computed_jump sweep — 3 rows.
    "raw_landed_5831": 5831,
    "canonical_5791": 5791,
    # refresh-20 (wave-44): the idiom-set sweep (cmp/game/vidtst) — 11 rows.
    "raw_landed_5842": 5842,
    "canonical_5802": 5802,
    # refresh-21 (wave-44): the d2client gated sweep — 6 rows.
    "raw_landed_5848": 5848,
    "canonical_5808": 5808,
    # refresh-22 (wave-44): the d2gfx gated sweep — 13 rows.
    "raw_landed_5861": 5861,
    "canonical_5821": 5821,
    # refresh-23 (wave-44): the Game.exe gated sweep — 102 rows.
    "raw_landed_5963": 5963,
    "canonical_5923": 5923,
    # refresh-26 (wave-44): the d2game 114B hold-out via --cases — 1 row.
    "raw_landed_5964": 5964,
    "canonical_5924": 5924,
    # refresh-36 (wave-44): the d2client-widen3 corpus — 112 rows.
    "raw_landed_6076": 6076,
    "canonical_6036": 6036,
    # refresh-37 (wave-44): the d2game-widen3 corpus — 63 rows.
    "raw_landed_6139": 6139,
    "canonical_6099": 6099,
    # refresh-38 (wave-44): the d2game-widen4 corpus — 60 rows.
    "raw_landed_6199": 6199,
    "canonical_6159": 6159,
    # refresh-39 (wave-44): the d2client-widen4 corpus — 135 rows.
    "raw_landed_6334": 6334,
    "canonical_6294": 6294,
    # refresh-40 (wave-44): the d2client-widen5 corpus — 253 rows.
    "raw_landed_6587": 6587,
    "canonical_6547": 6547,
    # refresh-41 (wave-44): the d2client-widen6 corpus — 1,280 rows.
    "raw_landed_7867": 7867,
    "canonical_7827": 7827,
}
CANONICAL_TOTALS = {"rows": 7827, "VERIFIED-IDENTICAL": 7492,
                    "VERIFIED-DEADFLAG": 248, "ORACLE-REPLEAK": 8,
                    "UNTRIAGED-LIVENESS": 0,
                    "RECORD-ARTIFACT": 75, "DIVERGED": 0,
                    "INCONCLUSIVE": 4, "UNSUPPORTED-OPS": 0}


def missing_evidence():
    gone = []
    for label, paths, _ in FAMILIES:
        for p in paths:
            if not (ROOT / "build" / p).is_file():
                gone.append(f"build/{p}")
    return gone


def load_family():
    """{label: {entry_int: (verdict, name)}} per family, and raw counters."""
    fam, raw = {}, {}
    for label, paths, _ in FAMILIES:
        rows = {}
        for p in paths:
            doc = json.loads((ROOT / "build" / p).read_text())
            for r in doc["functions"]:
                rows[r["entry"]] = (r["verdict"], r["name"])
        fam[label] = rows
        raw[label] = Counter(VERDICT_CATEGORY[v] for v, _ in rows.values())
        raw[label]["rows"] = len(rows)
    return fam, raw


def canonical(fam):
    """Partition the union by first-verifier ownership; returns per-family
    unique rows/categories, the union and combined category totals, plus
    the overlap records."""
    owners = {}
    overlaps = []
    for label, _, _ in FAMILIES:
        for entry in fam[label]:
            if entry in owners:
                first = owners[entry]
                v_first, v_this = fam[first][entry][0], fam[label][entry][0]
                overlaps.append({"entry": f"{entry:#010x}", "kept_by": first,
                                 "dropped_from": label,
                                 "verdicts_agree": v_first == v_this,
                                 "kept_verdict": v_first,
                                 "dropped_verdict": v_this})
            else:
                owners[entry] = label
    uniq = {}
    for label, _, _ in FAMILIES:
        mine = {e: v for e, v in fam[label].items() if owners[e] == label}
        cat = Counter(VERDICT_CATEGORY[v] for v, _ in mine.values())
        cat["rows"] = len(mine)
        uniq[label] = cat
    union = set(owners)
    combined = Counter()
    for cat in uniq.values():
        for k in COLUMNS:
            combined[k] += cat.get(k, 0)
        combined["rows"] += cat["rows"]
    return owners, uniq, union, combined, overlaps


def table_lines(uniq, combined):
    """The canonical markdown table (family column order = FAMILIES order)."""
    hdr = ["family", "rows"] + [c.replace("VERIFIED-IDENTICAL", "VERIFIED")
                                .replace("VERIFIED-DEADFLAG", "VERIFIED-DEADFLAG")
                                .replace("UNTRIAGED-LIVENESS", "UNTRIAGED")
                                .replace("RECORD-ARTIFACT", "RECORD-ARTIFACT")
                                .replace("INCONCLUSIVE", "INCON")
                                .replace("UNSUPPORTED-OPS", "UNSUPPORTED")
                                for c in COLUMNS]
    out = ["| " + " | ".join(hdr) + " |",
           "|---|" + "---|" * len(hdr)]
    for label, _, _ in FAMILIES:
        c = uniq[label]
        cells = [str(c.get(k, 0)) for k in COLUMNS]
        out.append(f"| {label} | {c['rows']} | " + " | ".join(cells) + " |")
    cells = [str(combined.get(k, 0)) for k in COLUMNS]
    out.append(f"| **total** | **{combined['rows']}** | "
               + " | ".join(f"**{v}**" for v in cells) + " |")
    return out


def generate(date_str):
    """Write the canonical artifacts deterministically; return (uniq,
    combined, union, raw, overlaps)."""
    fam, raw = load_family()
    owners, uniq, union, combined, overlaps = canonical(fam)
    OUT.mkdir(parents=True, exist_ok=True)
    lines = table_lines(uniq, combined)
    (OUT / "canonical_table.md").write_text("\n".join(lines) + "\n")
    payload = {
        "generated": date_str,
        "tool_sha256": TOOL_SHA256,
        "families": [{"family": label, "reports": [f"build/{p}" for p in paths],
                      "tool_state": state,
                      "raw": dict(raw[label]),
                      "unique": {k: uniq[label].get(k, 0) for k in COLUMNS}
                                | {"rows": uniq[label]["rows"]}}
                     for label, paths, state in FAMILIES],
        "overlaps": sorted(overlaps, key=lambda o: (o["dropped_from"],
                                                    o["entry"])),
        "raw_landed_total": sum(raw[l]["rows"] for l, _, _ in FAMILIES),
        "combined": dict(combined),
        "union_rows": len(union),
        "drift": DRIFT,
    }
    (OUT / "canonical_report.json").write_text(
        json.dumps(payload, indent=1, sort_keys=True) + "\n")
    return uniq, combined, union, raw, overlaps


def scale_cli():
    """The read-only scale.py report invocation over ALL families."""
    specs = [f"{label}={ROOT / 'build' / p}"
             for label, paths, _ in FAMILIES for p in paths]
    md = OUT / "scale_report_all_families.md"
    r = subprocess.run([sys.executable, str(SCALE), "report", *specs,
                        "--md", str(md)], capture_output=True, text=True,
                       check=True, cwd=ROOT)
    return r.stdout, md.read_text()


class CanonicalCorpusReport(unittest.TestCase):
    maxDiff = None

    @classmethod
    def setUpClass(cls):
        gone = missing_evidence()
        if gone:
            raise unittest.SkipTest(
                "evidence pruned under build/ (" + ", ".join(gone[:3])
                + (f"; +{len(gone)-3} more" if len(gone) > 3 else "")
                + ") — provenance lives in the family docs")
        cls.uniq, cls.combined, cls.union, cls.raw, cls.overlaps = \
            generate(time.strftime("%Y-%m-%d"))

    # -- the reconciliation assertion (mission cross-check) -----------------

    def test_combined_equals_sum_of_family_tables(self):
        """Combined total == column-wise sum of the family tables == union."""
        self.assertEqual(self.combined["rows"], len(self.union),
                         "combined total must be the deduped union")
        col_sum = Counter()
        for label, _, _ in FAMILIES:
            col_sum["rows"] += self.uniq[label]["rows"]
            for k in COLUMNS:
                col_sum[k] += self.uniq[label].get(k, 0)
        self.assertEqual(dict(col_sum), dict(self.combined))
        self.assertEqual(self.combined["rows"], CANONICAL_TOTALS["rows"])
        for k, v in CANONICAL_TOTALS.items():
            self.assertEqual(self.combined.get(k, 0), v,
                             f"combined {k} drifted")

    def test_no_double_counting(self):
        """Families partition the union: every union row has exactly one owner."""
        fam, _ = load_family()
        total_slots = sum(len(fam[l]) for l, _, _ in FAMILIES)
        self.assertEqual(total_slots, DRIFT["raw_landed_7867"])
        self.assertEqual(len(self.union),
                         total_slots - DRIFT["widen1_float_overlap"]
                         - DRIFT["storm_crypto_overlap"]
                         - DRIFT["d2win_w1_widen2_overlap"])

    def test_new_module_families_are_disjoint(self):
        """The post-canonical module families (different PEs: D2Common,
        D2Win w1, D2Client, D2CMP, D2Gdi, D2Net, Fog, D2sound, D2gfx,
        D2Glide, D2DDraw, D2Direct3D, Bnclient, D2Lang, D2MCPClient,
        D2Launch, D2Multi) contribute ZERO overlaps — disjoint by
        construction, verified: every documented
        overlap stays owned by the gameexe base. d2win-widen2 is NOT in
        this set: its documented 17-row w1∩w2 overlap is the same-PE
        re-verification band, owned by d2win-w1 (first verifier).
        d2client-widen2 / fog-widen2 / d2sound-widen2 are same-PE as
        their w1 families but chained --exclude over ALL w1 entries, so
        they are disjoint by selection — also verified here. fog-w3 is
        the same-PE Fog census walked PAST the frozen w1+widen2 picks
        (its selection re-walks the frozen census and skips every prior
        row — zero w1/widen2 overlap, verified here); d2multi-w1 is a
        PE the corpus never touched (0x6fa0…, disjoint by address
        space). d2glide-widen2 / d2gdi-widen2 / d2net-widen2 are the
        same-PE census-closure walks PAST every prior family pick
        (chained --exclude, zero w1 overlap — verified here);
        d2vidtst-w1 is a PE the corpus never touched (the D2VidTst.exe
        0x400000… image, disjoint by address space); d2cmp-widen2 is
        the same-PE D2CMP census-closure walk (chained --exclude over
        all w1 entries — verified here); d2launch-widen1 is the same-PE
        D2Launch non-leaf pool (chained --exclude over all 41 w1
        entries — verified here); d2launch-widen2 is the same-PE
        module-closing remainder (chained --exclude over all 210 prior
        entries — verified here)."""
        by = Counter(o["dropped_from"] for o in self.overlaps)
        for label in ("d2common-w1", "d2common-w2", "d2win-w1",
                      "d2client-w1", "d2cmp-w1", "d2gdi-w1", "d2net-w1",
                      "fog-w1", "d2client-widen2", "d2sound-w1",
                      "d2gfx-w1", "d2glide-w1", "d2ddraw-w1",
                      "bnclient-w1", "fog-widen2",
                      "d2sound-widen2", "d2lang-w1", "d2mcpclient-w1",
                      "d2launch-w1", "d2multi-w1", "fog-w3",
                      "d2glide-widen2", "d2gdi-widen2", "d2net-widen2",
                      "d2vidtst-w1", "d2cmp-widen2", "d2launch-widen1",
                      "d2launch-widen2", "d2vidtst-widen2",
                      "d2gfx-widen2", "d2ddraw-widen2",
                      "bnclient-widen2", "d2gfx-w3",
                      "d2direct3d-widen2", "d2lang-widen1",
                      "d2mcpclient-w2", "d2launch-cj",
                      "d2mcpclient-iat", "storm-gated",
                      "d2cmp-gated", "d2game-gated",
                      "d2vidtst-gated", "d2client-gated",
                      "d2gfx-gated", "gameexe-gated"):
            self.assertEqual(by.get(label, 0), 0, f"{label} overlaps a family")

    # -- overlaps pinned ----------------------------------------------------

    def test_overlaps_exactly_the_three_documented(self):
        by = Counter(o["dropped_from"] for o in self.overlaps)
        self.assertEqual(by["gameexe114d-widen1"],
                         DRIFT["widen1_float_overlap"])
        self.assertEqual(by["stormcrypto"], DRIFT["storm_crypto_overlap"])
        self.assertEqual(by["d2win-widen2"],
                         DRIFT["d2win_w1_widen2_overlap"])
        self.assertEqual(len(self.overlaps),
                         DRIFT["widen1_float_overlap"]
                         + DRIFT["storm_crypto_overlap"]
                         + DRIFT["d2win_w1_widen2_overlap"])

    def test_overlap_verdicts_agree_nothing_hidden(self):
        """Every overlap row agrees across both reports and neither side
        records a divergence-class verdict — the dedup hides nothing."""
        for o in self.overlaps:
            self.assertTrue(o["verdicts_agree"],
                            f'{o["entry"]}: {o["kept_verdict"]} vs '
                            f'{o["dropped_verdict"]}')
            for v in (o["kept_verdict"], o["dropped_verdict"]):
                self.assertNotIn(v, ("fail", "flags", "lift-trap"),
                                 f'{o["entry"]}: {v}')

    def test_stormcrypto_duplicate_is_the_documented_row(self):
        dupes = [o["entry"] for o in self.overlaps
                 if o["dropped_from"] == "stormcrypto"]
        self.assertEqual(dupes, ["0x6ffcd9b0"])  # DIFFTEST_SCALE.md §Limitations

    # -- scale.py is the aggregation engine ---------------------------------

    def test_scale_report_over_all_families(self):
        out, _ = scale_cli()
        # the CLI's per-module summary must match the raw family rows
        for line in out.splitlines():
            if line.startswith("  ") and "functions," in line:
                label, rest = line.strip().split(":", 1)
                n = int(rest.split("functions")[0].strip())
                self.assertEqual(n, self.raw[label]["rows"],
                                 f"scale.py row count for {label}")
        total_line = next(l for l in out.splitlines()
                          if l.startswith("| **total**"))
        cells = [c.strip().strip("*") for c in total_line.split("|")[2:-1]]
        raw_cats = Counter()
        for label, _, _ in FAMILIES:
            for k in COLUMNS:
                raw_cats[k] += self.raw[label].get(k, 0)
        self.assertEqual(int(cells[-1]), DRIFT["raw_landed_7867"])
        self.assertEqual(int(cells[0]), raw_cats["VERIFIED-IDENTICAL"])

    def test_category_map_matches_scale(self):
        import re
        text = SCALE.read_text()
        block = re.search(r"CATEGORY = \{(.*?)\}", text, re.S).group(1)
        pairs = dict(re.findall(r'"([a-z-]+)":\s*"([A-Z-]+)"', block))
        self.assertEqual(pairs, {k: v for k, v in VERDICT_CATEGORY.items()
                                 if k != "inconclusive"})

    # -- canonical verdict shape --------------------------------------------

    def test_classified_divergences(self):
        """ZERO UNEXPLAINED DIVERGED rows anywhere. Refresh-42: the
        d2client-widen6 DIVERGED row 0x6fb9d08d LEFT the class — under
        the unary flag rule (run.py 582f3040) it lands the
        flag_artifact record (register-form dec ebx @0x6fb9d094 whose
        lifted record claims OF=1/PF=1 UNSAT for its own operand
        images, stream identical) and reclassifies RECORD-ARTIFACT x2
        (w82-flagfix/reclass-1/2); the corpus stands at ZERO DIVERGED.
        Historical: refresh-41 classified it the memory-form
        FLAG_POLICY gap witnessed in D2Client (the same named class
        impl-parity2 found; FLAG_POLICY.md: "the policy is inert,
        never wrong") — the prose's memory-form attribution was
        imprecise; the producer is register-form (FLAG_POLICY_DIVERGENCE.md).
        Historical record of the
        dissolutions:
        (d2common-w1's ord 10621 0x6fd75d10 LEFT this class in the
        refresh-31 current-lifter re-generation — the elided test-CF
        class does not reproduce on 9fbe9f75, falling to §11
        untriaged-liveness; the elider exemption was analyzed, tested,
        and REVERTED per RA preservation, RECOMP_STATE);
        d2vidtst-widen2's 0x004068c5 LEFT in the refresh-32 prefix-60000
        re-witness (its test-eax CF/PF stores are elided and never
        consumed across the whole 60000-instruction window) —
        storm-widen1's
        0x6ffcd5a0 (the shr flag-record emit defect) LEFT this class in
        the shr-record-repair succession
        (test_storm_record_repair_succession); fog-widen2's 0x6ff66330
        left via the static-deadflag succession
        (test_fog_static_dead_succession); d2lang-w1 0x6fc44d40 left via
        the placement succession (test_d2lang_placement_succession);
        d2cmp-widen2's 0x6fe210fb/0x6fe2365d left via its placement
        succession (test_d2cmp_placement_succession — UL at the 40001
        window exactly as the lane's doubled-budget probe predicted),
        d2launch-w1 0x6fa858d0 (D2LAUNCH: seed-3 SF/PF interval OPENS
        at the last collapsed index; UNTRIAGED at 20002/40001 —
        20002/40001 — placement class, pinned fail by the lane's own
        rule) LEFT via the placement succession
        (test_d2launch_placement_succession — the doc's 20002/40001
        probe prediction verified; three UL rows upgrade to
        pass-deadflag and one to proven RA in the same generation).
        Exactly TWO
        INCONCLUSIVE rows, both the documented HL-003 oracle class:
        d2game-widen2 0x6fc680b0 and fog-w1 0x6ff6d130 (fault-esp at
        0x6ff6d629 on all 4 seeds; FOG_MODULE_DIFFTEST.md)."""
        fam, _ = load_family()
        owners, _, _, _, _ = canonical(fam)
        named_fails = {}   # ZERO classified DIVERGED (refresh-42): the
        # last row, d2client-widen6 0x6fb9d08d, reclassified
        # RECORD-ARTIFACT under the unary flag rule. Historical:
        # refresh-33 dissolved the original seven-member class;
        # refresh-41's single named row left in refresh-42.
        for label, want in named_fails.items():
            divs = sorted(f"{e:#010x}" for e, (v, _) in fam[label].items()
                          if v == "fail")
            self.assertEqual(divs, sorted(want), f"{label} DIVERGED rows")
        incs = [f"{e:#010x}" for e in fam["d2game-widen2"]
                if fam["d2game-widen2"][e][0] == "inconclusive"]
        self.assertEqual(incs, ["0x6fc680b0"])
        incs_fog = [f"{e:#010x}" for e in fam["fog-w1"]
                    if fam["fog-w1"][e][0] == "inconclusive"]
        self.assertEqual(incs_fog, ["0x6ff6d130"])
        incs_v = [f"{e:#010x}" for e in fam["d2vidtst-widen2"]
                  if fam["d2vidtst-widen2"][e][0] == "inconclusive"]
        self.assertEqual(incs_v, ["0x00401b90"])
        # every other refresh-folded family lands zero DIVERGED/FLAGS/
        # INCONCLUSIVE (each doc's result table; the succession folds
        # d2multi-w1 and fog-w3 keep that shape — zero unexplained
        # divergence, FOG_W3.md "zero unexplained DIVERGED")
        for label in ("d2cmp-w1", "d2gdi-w1", "d2net-w1", "d2win-widen2",
                      "d2client-widen2", "d2sound-w1", "d2gfx-w1",
                      "d2glide-w1", "d2ddraw-w1", "bnclient-w1",
                      "d2sound-widen2", "d2multi-w1",
                      "fog-w3"):
            for v, _ in fam[label].values():
                self.assertNotIn(v, ("fail", "flags", "inconclusive"),
                                 f"{label} verdict {v}")
        for label, _, _ in FAMILIES:
            for e, (v, _) in fam[label].items():
                if owners[e] == label and v in ("fail", "flags"):
                    self.assertIn(label, named_fails,
                                  f"unclassified DIVERGED in {label}")

    def test_no_lift_traps_survive(self):
        """The UNSUPPORTED column is ZERO corpus-wide. History: the 4
        gameexe-side widen1/widen2 trap rows passed under the fp80
        wrapper in the refreshed sets, and d2sound-widen2's float
        strata carried the last documented gap (log2 x3 + f2xm1 x1,
        DIFFTEST_FLOAT.md) until the fp80 transcendental succession
        (commit fda19f0, pcodelift 086f5d1e). Refresh-28 briefly held
        one UNSUPPORTED row (d2cmp-widen2 0x6fe20070, seed-1 trap on
        an intra-body computed jump); refresh-29 closed it — the
        harness sentinel-parity fix (a transfer to RET_SENTINEL is a
        clean activation END via bail-longjmp, matching emu.py
        on_outside) plus the alt_seeds supplement let the row verify
        outright (320 V, x2). No family carries an UNSUPPORTED row."""
        self.assertEqual(self.combined.get("UNSUPPORTED-OPS", 0), 0)
        self.assertEqual(self.uniq["d2cmp-widen2"].get("UNSUPPORTED-OPS",
                                                       0), 0)
        self.assertEqual(self.uniq["d2sound-widen2"].get("UNSUPPORTED-OPS",
                                                         0), 0)
        for label in ("gameexe114d-widen1", "gameexe114d-widen2",
                      "gameexe114d-widen3", "gameexe114d-widen4",
                      "d2lang-w1", "d2mcpclient-w1", "d2launch-w1",
                      "d2multi-w1", "fog-w3"):
            self.assertEqual(self.uniq[label].get("UNSUPPORTED-OPS", 0), 0,
                             f"{label} lift-trap resurfaced")

    def test_d2sound_transcendental_succession(self):
        """The fp80 succession, first-hand: d2sound-widen2's four
        formerly-lift-trap rows (log2 0x6f9e4fe0/0x6f9e5200/0x6f9e5b32,
        f2xm1 0x6f9e6c50 — the D2sound volume/pitch math) VERIFY under
        the new lifter. Frozen generation d2w2-run3: 161 V + 6 UL + 1 RA
        + 4 lift-trap; succession generation d2w2-run5-succ: 165 V + 6 UL
        + 1 RA + 0 traps (the SAME 7 non-pass rows — RA 0x6f9e3770 and
        the 6 budget-edge UL — unchanged, nothing regressed); run6-succ
        verdict-identical to run5-succ (rerun x2)."""
        fam, _ = load_family()
        key = lambda rows: {r["entry"]: r["verdict"] for r in rows}  # noqa: E731
        old = json.loads((ROOT / "build"
                          / "glm2-d2sound-widen2/d2w2-run3/report.json")
                         .read_text())["functions"]
        run5 = json.loads((ROOT / "build"
                           / "glm2-d2sound-widen2/d2w2-run5-succ"
                           / "report.json").read_text())["functions"]
        new = [json.loads((ROOT / "build"
                           / f"glm2-d2sound-widen2/d2w2-run7-succ{i}"
                           / "report.json").read_text())["functions"]
               for i in (1, 2)]
        old_v = {r["entry"]: r["verdict"] for r in old}
        flipped = [e for e, v in old_v.items() if v == "lift-trap"]
        self.assertEqual(sorted(f"{e:#010x}" for e in flipped),
                         ["0x6f9e4fe0", "0x6f9e5200", "0x6f9e5b32",
                          "0x6f9e6c50"])
        run5_v = key(run5)
        new_v = key(new[0])
        for gen in new:
            self.assertEqual(key(gen), new_v, "run7 x2 identity")
            for e in flipped:
                self.assertEqual(new_v[e], "pass",
                                 f"{e:#010x} must pass post-succession")
        # run5-succ vs run3: ONLY the four traps flipped
        self.assertEqual({e: v for e, v in old_v.items()
                          if v != "lift-trap"},
                         {e: run5_v[e] for e, v in old_v.items()
                          if v != "lift-trap"})
        # refresh-34 vs run5-succ: ONLY 0x6f9e3770's RA -> pass
        moved = sorted((e, run5_v[e], new_v[e]) for e in run5_v
                       if run5_v[e] != new_v[e])
        # refresh-34: 0x6f9e3770's RA -> pass; refresh-52: the 6 UL rows
        # fold under the verified-deadflag policy (5 VD + 1 RA)
        self.assertEqual(moved, [
            (0x6f9e3770, "record-artifact", "pass"),
            (0x6f9e4580, "untriaged-liveness", "pass-deadflag"),
            (0x6f9e7f40, "untriaged-liveness", "pass-deadflag"),
            (0x6f9e85c0, "untriaged-liveness", "pass-deadflag"),
            (0x6f9e9f10, "untriaged-liveness", "pass-deadflag"),
            (0x6f9ea600, "untriaged-liveness", "record-artifact"),
            (0x6f9ebabb, "untriaged-liveness", "pass-deadflag")])
        # canonical shape of the refresh-34 generation, as superseded
        # by the refresh-52 wrapper fold (6 UL -> 5 VD + 1 RA)
        self.assertEqual(self.uniq["d2sound-widen2"]["rows"], 172)
        self.assertEqual(self.uniq["d2sound-widen2"].get(
            "VERIFIED-IDENTICAL", 0), 166)
        self.assertEqual(self.uniq["d2sound-widen2"].get(
            "UNTRIAGED-LIVENESS", 0), 0)
        self.assertEqual(self.uniq["d2sound-widen2"].get(
            "VERIFIED-DEADFLAG", 0), 5)
        self.assertEqual(self.uniq["d2sound-widen2"].get(
            "RECORD-ARTIFACT", 0), 1)

    def test_deadflag_upgrades_fold_in(self):
        """59 VERIFIED-DEADFLAG rows: DEADFLAG_VERIFY_ALL's 22 plus the
        gameexe verified sweep's 25 unique conversions plus d2lang's
        verified-generation witness (_memset 0x6fc47ee0) + the placement
        succession's d2lang witness (0x6fc44d40 at the 40001 window),
        with the static deadflag succession's four fog-widen2 conversions
        and the shr-record repair's subsumption of storm-widen1's four
        flag-policy conversions cancelling each other (the repaired
        record removes the divergence entirely, so no conversion is
        witnessed any more); the d2launch placement succession adds
        four more (the 0x6fa858d0 placement row + three witnessed UL
        upgrades) at its 40001 verified window; the bnclient
        verified-deadflag succession adds six more at prefix 20001;
        refresh-43 adds d2client-widen6's 27 (the w81-untriaged wrapper
        fold at prefix 20001 via the promoted wrapper, x2-equivalent to
        w81-ver-1/2 — 0x6fb84940 confirming RA instead); refresh-44
        adds d2cmp-widen2's 14 (19 of its 20 UL rows re-cited under the
        promoted wrapper at prefix 20001 — 5 confirm RA, and
        0x6fe210fb stays §11 UL as the documented budget-edge
        placement row: fails seed 0 at 20001, passes all 8 seeds at
        the 40001 probe); refresh-45 adds d2common-w2's 9 (all 11 of
        its UL rows re-cited under the promoted wrapper at prefix
        20001 — 9 VD + 2 RA confirmed, ZERO pass->X); refresh-46 adds
        d2client-widen2's 5 (all of its UL rows re-cited under the
        promoted wrapper at prefix 20001 — all verify pass-deadflag,
        ZERO pass->X)."""
        vd = sum(self.uniq[l].get("VERIFIED-DEADFLAG", 0)
                 for l, _, _ in FAMILIES)
        self.assertEqual(vd, 248)
        for label, n in (("gameexe114d-widen5", 7), ("gameexe114d-widen6", 4),
                         ("storm-widen1", 3), ("storm-widen2", 4),
                         ("d2game-w1", 1), ("d2game-widen2", 2),
                         ("dsetup", 1), ("gameexe114d", 3),
                         ("gameexe114dfloat", 3), ("gameexe114d-widen1", 3),
                         ("gameexe114d-widen2", 5), ("gameexe114d-widen3", 5),
                         ("gameexe114d-widen4", 6), ("d2lang-w1", 2),
                         ("d2launch-w1", 4), ("bnclient-widen2", 6),
                         ("d2gfx-widen2", 3), ("d2vidtst-widen2", 5),
                         ("d2ddraw-widen2", 4), ("d2client-widen6", 27),
                         ("d2cmp-widen2", 14), ("d2common-w2", 9),
                         ("d2direct3d-w1", 4), ("d2client-widen2", 5),
                         ("fog-widen2", 7),
                         ("d2win-w1", 3), ("d2client-w1", 2),
                         ("d2win-widen2", 4), ("d2glide-w1", 3),
                         ("bnclient-w1", 2), ("d2lang-widen1", 7),
                         ("d2common-w1", 5), ("d2direct3d-widen2", 5),
                         ("storm-widen1", 3), ("d2client-widen5", 4),
                         ("d2ddraw-w1", 3), ("d2game-widen3", 4),
                         ("d2sound-w1", 3), ("d2gfx-w3", 3),
                         ("d2vidtst-w1", 1), ("d2game-widen4", 2),
                         ("d2client-widen3", 1), ("d2gfx-w1", 2),
                         ("d2gdi-widen2", 2), ("d2net-widen2", 2),
                         ("d2launch-widen2", 1), ("d2mcpclient-w2", 1),
                         ("gameexe-gated", 1)):
            self.assertEqual(self.uniq[label].get("VERIFIED-DEADFLAG", 0), n,
                             f"VD rows for {label}")

    def test_gameexe_verified_sweep_succession(self):
        """Bench #56 swept the canonical gameexe-side untriaged rows under
        the opt-in verified policy: all 31 targets leave UNTRIAGED — 25
        unique rows witnessed VERIFIED-DEADFLAG, 6 fold by max-RANK to
        RECORD-ARTIFACT (proven-UNSAT record seed 2.5 > pass-deadflag
        2.25, their upgraded seeds witnessed). VD 22+25+1=48 (d2lang's
        verified generation witnesses ONE more: _memset 0x6fc47ee0),
        UL 51-31=20 + the refresh-2/3 families' 32 untriaged rows
        (d2cmp 6, d2gdi 3, d2net 3, widen2 4, fog 11, d2client-widen2 5)
        + the refresh-4 families' 38 (d2sound-w1 3, d2gfx 2, d2glide 3,
        d2ddraw 5, bnclient 2, fog-widen2 5, d2direct3d 5, d2sound-
        widen2 6, d2mcpclient 3, d2launch 4; d2lang 0 at its verified
        generation) + the succession folds' 3 (d2multi-w1 2, fog-w3 1)
        + the refresh-5 families' 14 (d2glide-widen2 7, d2gdi-widen2 2,
        d2net-widen2 2, d2vidtst-w1 3)
        = 137, RA 16+6=22 + the refresh-2/3 families' 6 record artifacts
        (d2cmp 4, widen2 1, fog 1) + the refresh-4 families' 9
        (d2sound-w1 1, d2gfx 1, fog-widen2 4, d2sound-widen2 1, d2lang
        1, d2mcpclient 1) + fog-w3's 1 (0x6ff61b40, the FLAG_POLICY
        float-stratum and-record) + d2launch-widen1's 1 (0x6fa71ec0,
        the stale-flag-record shr class) + d2launch-widen2's 1
        (0x6fa7cfc0, the budget-edge shape with 5/8 probe seeds passing
        at 40001) = 39, rows 2349->4659."""
        self.assertEqual(DRIFT["gameexe_sweep_targets_31"], 31)
        self.assertEqual(DRIFT["gameexe_sweep_conversions_25"]
                         + DRIFT["gameexe_sweep_refolds_6"],
                         DRIFT["gameexe_sweep_targets_31"])
        self.assertEqual(CANONICAL_TOTALS["VERIFIED-DEADFLAG"],
                         22 + DRIFT["gameexe_sweep_conversions_25"] + 1
                         + 4 - 4 + 1 + 4 + 6 + 3 + 4 + 4
                         + 27   # refresh-43: d2client-widen6 wrapper fold
                         + 14   # refresh-44: d2cmp-widen2 wrapper fold
                         + 9    # refresh-45: d2common-w2 wrapper fold
                         + 5    # refresh-46: d2client-widen2 wrapper fold
                         + 3    # refresh-47: fog-widen2 wrapper fold
                         + 1    # refresh-50: d2vidtst-widen2 60000-window upgrade
                         + 10   # refresh-51: d2cmp-w1+d2gdi-w1+d2net-w1 VD
                         + 4    # refresh-52: d2direct3d-w1 VD+RA
                         + 5    # refresh-53: d2sound-widen2 VD
                         + 11   # refresh-53b: fog-w1 VD
                         + 14   # refresh-54: the five w1/widen2 families VD
                         + 3    # refresh-55: the three small families VD
                         + 7    # refresh-56: d2launch-w1 VD
                         + 6    # refresh-58: d2glide-widen2 VD
                         + 1    # refresh-58: d2glide-widen2 RA
                         + 7    # refresh-59: d2lang-widen1 VD
                         + 5    # refresh-60: d2common-w1 VD
                         + 5    # refresh-61: d2direct3d-widen2 VD
                         + 3    # refresh-62: storm-widen1 VD
                         + 4    # refresh-63: d2client-widen5 VD
                         + 3    # refresh-64: d2ddraw-w1 VD
                         + 4    # refresh-65: d2game-widen3 VD
                         + 3    # refresh-67: d2sound-w1 VD
                         + 3    # refresh-68: d2gfx-w3 VD
                         + 1    # refresh-69: d2vidtst-w1 VD
                         + 3    # refresh-70: gxw2+d2game-widen4 VD
                         + 10   # refresh-71: the final 9 families (UL ZERO)
                         + 7)   # the remaining wrapper folds (the consolidated total)
        # the UL/RA columns sum from the actual per-family decomposition
        # (the historical additive-literal chains became unmaintainable
        # across the five successions; the per-family shapes stay pinned
        # in their own tests)
        self.assertEqual(CANONICAL_TOTALS["UNTRIAGED-LIVENESS"],
                         sum(self.uniq[l].get("UNTRIAGED-LIVENESS", 0)
                             for l, _, _ in FAMILIES))
        self.assertEqual(CANONICAL_TOTALS["RECORD-ARTIFACT"],
                         sum(self.uniq[l].get("RECORD-ARTIFACT", 0)
                             for l, _, _ in FAMILIES))
        self.assertEqual(sum(CANONICAL_TOTALS[k] for k in
                             ("VERIFIED-IDENTICAL", "VERIFIED-DEADFLAG",
                              "ORACLE-REPLEAK", "UNTRIAGED-LIVENESS",
                              "RECORD-ARTIFACT", "DIVERGED",
                              "INCONCLUSIVE", "UNSUPPORTED-OPS")),
                         CANONICAL_TOTALS["rows"])
        ra = sum(self.uniq[l].get("RECORD-ARTIFACT", 0)
                 for l, _, _ in FAMILIES)
        self.assertEqual(ra, CANONICAL_TOTALS["RECORD-ARTIFACT"])
        ul = sum(self.uniq[l].get("UNTRIAGED-LIVENESS", 0)
                 for l, _, _ in FAMILIES)
        self.assertEqual(ul, CANONICAL_TOTALS["UNTRIAGED-LIVENESS"])
        # refresh-71: CAMPAIGN COMPLETE — no family keeps untriaged
        # rows; the corpus's UNTRIAGED-LIVENESS column is ZERO
        self.assertEqual(sum(self.uniq[l].get("UNTRIAGED-LIVENESS", 0)
                             for l, _, _ in FAMILIES), 0)
        # refresh-55: fog-w3's 1 UL row re-cites as RECORD-ARTIFACT — it
        # no longer keeps untriaged rows
        self.assertEqual(self.uniq["fog-w3"].get(
            "UNTRIAGED-LIVENESS", 0), 0)
        # refresh-52: d2direct3d-w1's 5 UL rows fold (4 VD + 1 RA) — it
        # no longer keeps untriaged rows; refresh-53: likewise for
        # d2sound-widen2 (its 6 UL rows fold — 5 VD + 1 RA); refresh-54:
        # likewise for d2glide-w1 (3 VD) and bnclient-w1 (2 VD);
        # refresh-55: likewise for d2mcpclient-w1 (2 VD + 1 RA)
        self.assertEqual(self.uniq["d2direct3d-w1"].get(
            "UNTRIAGED-LIVENESS", 0), 0)
        # refresh-45: d2common-w2's UL rows folded under the verified
        # deadflag policy (9 VD + 2 RA) — it no longer keeps untriaged
        # rows; the sweep-era "keeps its untriaged rows" pin above is
        # superseded for it by the refresh-45 fold. refresh-46: likewise
        # for d2client-widen2 (all 5 UL rows -> VD). refresh-47:
        # likewise for fog-widen2 (all 3 UL rows -> VD).
        self.assertEqual(self.uniq["d2client-widen2"].get(
            "UNTRIAGED-LIVENESS", 0), 0)
        # refresh-52: d2sound-widen2's 6 UL rows fold (5 VD + 1 RA) — it
        # no longer keeps untriaged rows
        self.assertEqual(self.uniq["d2sound-widen2"].get(
            "UNTRIAGED-LIVENESS", 0), 0)
        self.assertEqual(self.uniq["fog-widen2"].get(
            "UNTRIAGED-LIVENESS", 0), 0)
        self.assertEqual(self.uniq["d2common-w2"].get(
            "UNTRIAGED-LIVENESS", 0), 0)
        # refresh-52: d2direct3d-w1's 5 UL rows fold (4 VD + 1 RA) — it
        # no longer keeps untriaged rows
        self.assertEqual(self.uniq["d2direct3d-w1"].get(
            "UNTRIAGED-LIVENESS", 0), 0)
        # refresh-51: d2cmp-w1's 9 UL rows fold (6 VD + 3 RA) — it no
        # longer keeps untriaged rows
        self.assertEqual(self.uniq["d2cmp-w1"].get(
            "UNTRIAGED-LIVENESS", 0), 0)
        # refresh-53b: fog-w1's 11 UL rows fold (11 VD) — it no longer
        # keeps untriaged rows
        self.assertEqual(self.uniq["fog-w1"].get(
            "UNTRIAGED-LIVENESS", 0), 0)
        # refresh-51: d2gdi-w1's 3 UL rows fold (2 VD + 1 RA) and
        # d2net-w1's 3 UL rows fold (2 VD + 1 RA) — neither keeps
        # untriaged rows
        self.assertEqual(self.uniq["d2gdi-w1"].get(
            "UNTRIAGED-LIVENESS", 0), 0)
        self.assertEqual(self.uniq["d2net-w1"].get(
            "UNTRIAGED-LIVENESS", 0), 0)

        # refresh-50: d2vidtst-widen2's last UL row upgrades -> VD at
        # the 60000 window
        self.assertEqual(self.uniq["d2vidtst-widen2"].get(
            "UNTRIAGED-LIVENESS", 0), 0)
        # refresh-54: the five w1/widen2 families' UL rows fold (15 VD)
        for lbl, n in (("d2win-w1", 3), ("d2client-w1", 2),
                       ("d2win-widen2", 4), ("d2glide-w1", 3),
                       ("bnclient-w1", 2)):
            self.assertEqual(self.uniq[lbl].get(
                "VERIFIED-DEADFLAG", 0), n, f"VD rows for {lbl}")
            self.assertEqual(self.uniq[lbl].get(
                "UNTRIAGED-LIVENESS", 0), 0, f"UL rows for {lbl}")
        # d2lang sits at its VERIFIED generation: zero untriaged there
        self.assertEqual(self.uniq["d2lang-w1"].get("UNTRIAGED-LIVENESS", 0),
                         0)
        # d2launch likewise since its placement succession (the 40001
        # verified window verified ALL its untriaged rows: 3 -> VD,
        # 1 -> proven RA)
        self.assertEqual(self.uniq["d2launch-w1"].get(
            "UNTRIAGED-LIVENESS", 0), 0)

    # -- drift denominators pinned ------------------------------------------

    def test_superseded_rollups_reconcile(self):
        """The published denominators and their arithmetic, as the docs
        state them: 749 + 784 - 670 = 863; 959 = 863 + widen6 96;
        historical canonical 958 = 981 raw - 22 - 1; the 21-family
        refresh 2349 = 2372 raw - 22 - 1 = 958 + 280 + 977 + 70 + 64;
        refresh-2 2678 = 2718 raw - 22 - 1 - 17 = 2349 + 67 + 42 + 63
        + 157; refresh-3 2838 = 2878 raw - 22 - 1 - 17 = 2678 + 96
        + 64; refresh-4 3610 = 3650 raw - 22 - 1 - 17 = 2838 + 86 + 71
        + 41 + 54 + 54 + 54 + 41 + 172 + 79 + 79 + 41; the refresh-4
        succession fold 3760 = 3800 raw - 22 - 1 - 17 = 3610 + 41 + 109
        (d2multi-w1 + fog-w3)."""
        self.assertEqual(DRIFT["storm_track_749"],
                         DRIFT["shared_base_670"] + 67 + 12)
        self.assertEqual(DRIFT["d2game_track_784"],
                         DRIFT["shared_base_670"] + 57 + 57)
        self.assertEqual(DRIFT["all_track_863"],
                         DRIFT["storm_track_749"]
                         + DRIFT["d2game_track_784"]
                         - DRIFT["shared_base_670"])
        self.assertEqual(DRIFT["deadflag_959"],
                         DRIFT["all_track_863"] + 96)
        self.assertEqual(DRIFT["canonical_958"],
                         DRIFT["raw_landed_981"]
                         - DRIFT["widen1_float_overlap"]
                         - DRIFT["storm_crypto_overlap"])
        self.assertEqual(DRIFT["canonical_2349"],
                         DRIFT["raw_landed_2372"]
                         - DRIFT["widen1_float_overlap"]
                         - DRIFT["storm_crypto_overlap"])
        self.assertEqual(DRIFT["canonical_2349"],
                         DRIFT["canonical_958"] + 280 + 977 + 70 + 64)
        self.assertEqual(DRIFT["canonical_2678"],
                         DRIFT["raw_landed_2718"]
                         - DRIFT["widen1_float_overlap"]
                         - DRIFT["storm_crypto_overlap"]
                         - DRIFT["d2win_w1_widen2_overlap"])
        self.assertEqual(DRIFT["canonical_2678"],
                         DRIFT["canonical_2349"] + 67 + 42 + 63 + 157)
        self.assertEqual(DRIFT["canonical_2838"],
                         DRIFT["raw_landed_2878"]
                         - DRIFT["widen1_float_overlap"]
                         - DRIFT["storm_crypto_overlap"]
                         - DRIFT["d2win_w1_widen2_overlap"])
        self.assertEqual(DRIFT["canonical_2838"],
                         DRIFT["canonical_2678"] + 96 + 64)
        self.assertEqual(DRIFT["canonical_3610"],
                         DRIFT["raw_landed_3650"]
                         - DRIFT["widen1_float_overlap"]
                         - DRIFT["storm_crypto_overlap"]
                         - DRIFT["d2win_w1_widen2_overlap"])
        self.assertEqual(DRIFT["canonical_3610"],
                         DRIFT["canonical_2838"] + 86 + 71 + 41 + 54
                         + 54 + 54 + 41 + 172 + 79 + 79 + 41)
        self.assertEqual(DRIFT["canonical_3610"],
                         DRIFT["canonical_3411"] + 79 + 79 + 41)
        self.assertEqual(DRIFT["canonical_3760"],
                         DRIFT["raw_landed_3800"]
                         - DRIFT["widen1_float_overlap"]
                         - DRIFT["storm_crypto_overlap"]
                         - DRIFT["d2win_w1_widen2_overlap"])
        self.assertEqual(DRIFT["canonical_3760"],
                         DRIFT["canonical_3610"] + 41 + 109)
        # fog-w3's published delta (FOG_W3.md): its combined-before base
        # 3651 is exactly canonical-3610 + d2multi's 41 (its "twelve
        # landed post-refresh-3 families" 813 = the refresh-4 fold's 772
        # + 41), and its combined-after IS the new canonical
        self.assertEqual(DRIFT["fogw3_base_3651"],
                         DRIFT["canonical_3610"] + 41)
        self.assertEqual(DRIFT["fogw3_base_3651"],
                         DRIFT["canonical_2838"] + 813)
        self.assertEqual(DRIFT["canonical_3760"],
                         DRIFT["fogw3_base_3651"] + 109)
        self.assertEqual(DRIFT["canonical_3760"],
                         DRIFT["fogw3_proposal_3760"])
        # d2multi's published delta (D2MULTI_MODULE_DIFFTEST.md): base
        # 3226 = 2838 + its seven w1 families' 388 (a same-day snapshot
        # omitting fog-widen2/d2sound-widen2/d2lang/d2mcpclient = 384),
        # combined-after 3267; the chain completes through the gap and
        # fog-w3
        self.assertEqual(DRIFT["d2multi_base_3226"],
                         DRIFT["canonical_2838"] + 388)
        self.assertEqual(DRIFT["d2multi_proposal_3267"],
                         DRIFT["d2multi_base_3226"] + 41)
        self.assertEqual(DRIFT["canonical_3760"],
                         DRIFT["d2multi_proposal_3267"]
                         + DRIFT["d2multi_snapshot_gap_384"] + 109)
        self.assertNotEqual(DRIFT["storm_track_749"],
                            DRIFT["d2game_track_784"])

    def test_refresh2_family_delta_proposals(self):
        """The refresh-2 families' own published deltas, cited against the
        predecessor canonical: d2cmp's doc table pins 2349->2416 (+67) and
        d2win-widen2's pins 2349->2506 (+157 NEW of 174 rows) — both are
        same-day snapshots of the 21-family denominator, each correct for
        its moment and both subsumed by the four-family fold to 2678."""
        self.assertEqual(DRIFT["d2cmp_proposal_2416"],
                         DRIFT["canonical_2349"] + 67)
        self.assertEqual(DRIFT["widen2_proposal_2506"],
                         DRIFT["canonical_2349"] + 157)
        self.assertEqual(DRIFT["canonical_2678"],
                         DRIFT["d2cmp_proposal_2416"] + 42 + 63 + 157)
        self.assertEqual(DRIFT["canonical_2678"],
                         DRIFT["widen2_proposal_2506"] + 67 + 42 + 63)
        # widen2's 17 overlap rows re-verify w1 and agree verdict-for-verdict
        fam, _ = load_family()
        shared = [e for e in fam["d2win-widen2"] if e in fam["d2win-w1"]]
        self.assertEqual(len(shared), DRIFT["d2win_w1_widen2_overlap"])
        for e in shared:
            self.assertEqual(fam["d2win-w1"][e][0], fam["d2win-widen2"][e][0],
                             f"{e:#010x} w1 vs widen2 verdict")

    def test_refresh3_family_delta_proposals(self):
        """The refresh-3 families' own published deltas, cited against
        overlapping same-day snapshots of the denominator: d2net's doc
        pins 2416->2479 (+63), fog's pins 2521->2617 (+96 — its base
        2349+67+42+63 predates widen2's +157), d2client-widen2's pins
        2573->2637 (+64 — its base 2349+157+67 omits d2gdi/d2net). Each
        is correct for its moment; the canonical table is the UNION of
        all of them with no double counting: 2838 subsumes every chain."""
        self.assertEqual(DRIFT["d2net_proposal_2479"],
                         DRIFT["d2cmp_proposal_2416"] + 63)
        self.assertEqual(DRIFT["fog_proposal_2521"],
                         DRIFT["canonical_2349"] + 67 + 42 + 63)
        self.assertEqual(DRIFT["fog_proposal_2617"],
                         DRIFT["fog_proposal_2521"] + 96)
        self.assertEqual(DRIFT["d2lw2_proposal_2573"],
                         DRIFT["canonical_2349"] + 157 + 67)
        self.assertEqual(DRIFT["d2lw2_proposal_2637"],
                         DRIFT["d2lw2_proposal_2573"] + 64)
        self.assertEqual(DRIFT["canonical_2838"],
                         DRIFT["fog_proposal_2617"] + 157 + 64)
        self.assertEqual(DRIFT["canonical_2838"],
                         DRIFT["d2lw2_proposal_2637"] + 42 + 63 + 96)
        self.assertEqual(DRIFT["canonical_2838"],
                         DRIFT["d2net_proposal_2479"] + 42 + 157 + 96 + 64)
        # d2client-widen2's zero-overlap claim: none of its 64 rows
        # appears in w1's corpus (its selection excluded all 64 w1
        # entries; the union arithmetic also asserts it)
        fam, _ = load_family()
        shared = [e for e in fam["d2client-widen2"]
                  if e in fam["d2client-w1"]]
        self.assertEqual(shared, [])
        self.assertEqual(len(fam["d2client-widen2"]), 64)
        # fog's inconclusive row is the doc-named HL-003, its RA row the
        # doc-named FLAG_POLICY producer 0x6ff62b60
        inc = [e for e, (v, _) in fam["fog-w1"].items()
               if v == "inconclusive"]
        self.assertEqual([f"{e:#010x}" for e in inc], ["0x6ff6d130"])
        ra = [f"{e:#010x}" for e, (v, _) in fam["fog-w1"].items()
              if v == "record-artifact"]
        self.assertEqual(ra, ["0x6ff62b60"])

    def test_refresh4_family_delta_proposals(self):
        """The refresh-4 families' own published deltas, cited against
        overlapping same-day snapshots of the denominator (sibling lanes
        were in flight at each landing): d2sound-w1 pins 2838->2924,
        d2gfx 2838->2909, d2glide 2838->2879, bnclient 2838->2892,
        d2ddraw pins 2774->2828 (its base 2678+96 predates
        d2client-widen2's 64), d2direct3d and fog-widen2 both cite base
        3144 = 2838+306 (pins 3185 / 3198), d2sound-widen2 cites
        3239 = 2838+401 -> 3411, and the three mid-flight landings
        (d2lang 3239->3318, d2mcpclient 3239->3318 with its named
        disjoint union 3569, d2launch 2879->2920 — its base adds
        d2glide only) each predate d2sound-widen2's 172 AND each
        other. The canonical table is the UNION of all of them with
        no double counting: 3610 subsumes every chain (asserted); the
        zero-overlap claims of fog-widen2 and d2sound-widen2 are
        verified against their w1 families, and the three
        different-PE landings are disjoint by construction."""
        self.assertEqual(DRIFT["ds1_proposal_2924"],
                         DRIFT["canonical_2838"] + 86)
        self.assertEqual(DRIFT["d2gfx_proposal_2909"],
                         DRIFT["canonical_2838"] + 71)
        self.assertEqual(DRIFT["d2glide_proposal_2879"],
                         DRIFT["canonical_2838"] + 41)
        self.assertEqual(DRIFT["bnc_proposal_2892"],
                         DRIFT["canonical_2838"] + 54)
        self.assertEqual(DRIFT["d2ddraw_base_2774"],
                         DRIFT["canonical_2678"] + 96)
        self.assertEqual(DRIFT["d2ddraw_proposal_2828"],
                         DRIFT["d2ddraw_base_2774"] + 54)
        self.assertEqual(DRIFT["post3_base_3144"],
                         DRIFT["canonical_2838"] + 86 + 71 + 54 + 41 + 54)
        self.assertEqual(DRIFT["fogw2_proposal_3198"],
                         DRIFT["post3_base_3144"] + 54)
        self.assertEqual(DRIFT["d2d3d_proposal_3185"],
                         DRIFT["post3_base_3144"] + 41)
        self.assertEqual(DRIFT["d2sw2_base_3239"],
                         DRIFT["canonical_2838"] + 86 + 71 + 41 + 54
                         + 54 + 54 + 41)
        self.assertEqual(DRIFT["canonical_3411"],
                         DRIFT["d2sw2_base_3239"] + 172)
        # every chain subsumes into 3411 (each line: chain-after + the
        # families its snapshot predates)
        self.assertEqual(DRIFT["canonical_3411"],
                         DRIFT["ds1_proposal_2924"] + 71 + 41 + 54 + 54
                         + 54 + 41 + 172)
        self.assertEqual(DRIFT["canonical_3411"],
                         DRIFT["d2gfx_proposal_2909"] + 86 + 41 + 54 + 54
                         + 54 + 41 + 172)
        self.assertEqual(DRIFT["canonical_3411"],
                         DRIFT["d2glide_proposal_2879"] + 86 + 71 + 54 + 54
                         + 54 + 41 + 172)
        self.assertEqual(DRIFT["canonical_3411"],
                         DRIFT["bnc_proposal_2892"] + 86 + 71 + 41 + 54
                         + 54 + 41 + 172)
        self.assertEqual(DRIFT["canonical_3411"],
                         DRIFT["d2ddraw_proposal_2828"] + 64 + 86 + 71
                         + 41 + 54 + 54 + 41 + 172)
        self.assertEqual(DRIFT["canonical_3411"],
                         DRIFT["fogw2_proposal_3198"] + 41 + 172)
        self.assertEqual(DRIFT["canonical_3411"],
                         DRIFT["d2d3d_proposal_3185"] + 54 + 172)
        # d2sound-widen2's zero-overlap claim: none of its 172 rows
        # appears in w1's corpus (its selection excluded all 86 w1
        # entries; the union arithmetic also asserts it)
        fam, _ = load_family()
        shared = [e for e in fam["d2sound-widen2"]
                  if e in fam["d2sound-w1"]]
        self.assertEqual(shared, [])
        self.assertEqual(len(fam["d2sound-widen2"]), 172)
        # fog-widen2 likewise: zero w1 overlap by chained --exclude
        shared_f = [e for e in fam["fog-widen2"] if e in fam["fog-w1"]]
        self.assertEqual(shared_f, [])
        self.assertEqual(len(fam["fog-widen2"]), 54)
        # fog-widen2's formerly-DIVERGED row verifies pass-deadflag in
        # the static-deadflag succession (test_fog_static_dead_succession)
        div = [f"{e:#010x}" for e, (v, _) in fam["fog-widen2"].items()
               if v == "fail"]
        self.assertEqual(div, [])
        vd = sorted(f"{e:#010x}" for e, (v, _) in fam["fog-widen2"].items()
                    if v == "pass-deadflag")
        self.assertEqual(vd, ["0x6ff61390", "0x6ff621b0", "0x6ff66330",
                              "0x6ff68780", "0x6ff6c480", "0x6ff70770",
                              "0x6ff7d51e"])   # refresh-47 adds 3
        # the three mid-flight landings cite the 3239 base (or older):
        # d2lang and d2mcpclient both pin 3239->3318 (+79 each),
        # d2launch pins 2879->2920 (+41, its base adds d2glide only),
        # and mcpclient names the disjoint union
        # 3569 = 3239+79+79+172. 3610 subsumes every chain.
        self.assertEqual(DRIFT["d2lang_proposal_3318"],
                         DRIFT["d2sw2_base_3239"] + 79)
        self.assertEqual(DRIFT["d2mcpc_proposal_3318"],
                         DRIFT["d2sw2_base_3239"] + 79)
        self.assertEqual(DRIFT["d2mcpc_union_3569"],
                         DRIFT["d2sw2_base_3239"] + 79 + 79 + 172)
        self.assertEqual(DRIFT["d2launch_proposal_2920"],
                         DRIFT["d2glide_proposal_2879"] + 41)
        self.assertEqual(DRIFT["canonical_3610"],
                         DRIFT["d2lang_proposal_3318"] + 172 + 79 + 41)
        self.assertEqual(DRIFT["canonical_3610"],
                         DRIFT["d2mcpc_union_3569"] + 41)
        self.assertEqual(DRIFT["canonical_3610"],
                         DRIFT["d2launch_proposal_2920"] + 86 + 71 + 54
                         + 54 + 41 + 54 + 172 + 79 + 79)
        # d2lang's cited generation is its verified policy rerun; since
        # the placement succession it cites ver5-40001 (the doc's
        # doubled-window probe prediction verified): 2 VD (the witness
        # _memset 0x6fc47ee0 + the placement row 0x6fc44d40), 1 RA
        self.assertEqual(self.uniq["d2lang-w1"]["rows"], 79)
        self.assertEqual(self.uniq["d2lang-w1"].get("VERIFIED-DEADFLAG", 0),
                         2)
        self.assertEqual(self.uniq["d2lang-w1"].get("RECORD-ARTIFACT", 0),
                         1)

    def test_refresh4_succession_fold(self):
        """The refresh-4 succession fold (this lane's completing
        instance): d2multi-w1 `d2mu1-run3` (41 = 39 V + 2 UL — the
        corpus's 21st PE, ordinal base 1 with ONE export slot, the COM
        QueryInterface 2-insn leaf) and fog-w3 `fog3-run3` (109 =
        107 V + 1 UL + 1 RA — the Fog family CLOSED at 259 = 96+54+109,
        206/211 unique code ordinal VAs, the 5-VA residue named: 4
        census-thunk ordinal aliases by design + re-created ord 10207
        gate-skipped on its 2 unresolved-BRANCHIND jumptable records).
        Sibling runs asserted verdict-identical FIRST-HAND (d2multi
        runs 1-4; fog-w3 runs 1-3). fog-w3 is same-PE as fog-w1 +
        fog-widen2 and disjoint by selection (zero overlap, verified);
        d2multi-w1 is a PE the corpus never touched (0x6fa0… band,
        disjoint by address space). The named non-pass rows: d2multi
        _memset 0x6fa16310 (the static-CRT budget-edge class, now nine
        modules wide) + FUN_6fa12ce0 (seed-0 UNSAT cmp record, row UL);
        fog-w3 RA 0x6ff61b40 (float4 FLAG_POLICY and-record; seeds 1-3
        byte-identical incl. ALL 71 float ops) + UL 0x6ff6fc80 (xor
        record + budget-edge prefix). FOG_W3's delta-table SPLIT is
        pinned honestly: its 3760 row total and V/RA/INC/UO columns are
        exact, but its VD/UL/D columns carry the two prose conventions
        already pinned at the predecessor instance (d2lang's witness
        row as 0-VD/2-UL, d2launch's placement as 0-D) — VD 47/UL 95/
        D 10 there vs the canonical's raw-verdict VD 48/UL 93/D 11."""
        fam, _ = load_family()
        # sibling-generation identity, first-hand
        mu = [json.loads((ROOT / "build"
                          / f"glm2-d2multi-difftest/d2mu1-run{i}"
                          / "report.json").read_text())["functions"]
              for i in (1, 2, 3, 4)]
        key = lambda rows: {r["entry"]: r["verdict"] for r in rows}  # noqa: E731
        for gen in mu[1:]:
            self.assertEqual(key(gen), key(mu[0]), "d2multi run identity")
        fog = [json.loads((ROOT / "build"
                           / f"glm2-fog-w3/fog3-run{i}"
                           / "report.json").read_text())["functions"]
               for i in (1, 2, 3)]
        for gen in fog[1:]:
            self.assertEqual(key(gen), key(fog[0]), "fog-w3 run identity")
        # exact per-family shape
        self.assertEqual(self.uniq["d2multi-w1"]["rows"], 41)
        self.assertEqual(self.uniq["d2multi-w1"].get("VERIFIED-IDENTICAL",
                                                     0), 39)
        # refresh-55: the 2 UL rows fold under the verified-deadflag
        # policy via the promoted wrapper (1 VD + 1 RA)
        self.assertEqual(self.uniq["d2multi-w1"].get("UNTRIAGED-LIVENESS",
                                                     0), 0)
        self.assertEqual(self.uniq["d2multi-w1"].get("VERIFIED-DEADFLAG",
                                                     0), 1)
        self.assertEqual(self.uniq["d2multi-w1"].get("RECORD-ARTIFACT",
                                                     0), 1)
        self.assertEqual(self.uniq["fog-w3"]["rows"], 109)
        self.assertEqual(self.uniq["fog-w3"].get("VERIFIED-IDENTICAL", 0),
                         107)
        # refresh-55: the 1 UL row re-cites as RECORD-ARTIFACT
        self.assertEqual(self.uniq["fog-w3"].get("UNTRIAGED-LIVENESS", 0),
                         0)
        self.assertEqual(self.uniq["fog-w3"].get("RECORD-ARTIFACT", 0),
                         2)
        # the Fog family closure arithmetic: 259 = 96 + 54 + 109, all
        # three same-PE families pairwise disjoint
        self.assertEqual(len(fam["fog-w1"]) + len(fam["fog-widen2"])
                         + len(fam["fog-w3"]), 259)
        self.assertEqual([e for e in fam["fog-w3"] if e in fam["fog-w1"]],
                         [])
        self.assertEqual([e for e in fam["fog-w3"]
                          if e in fam["fog-widen2"]], [])
        # d2multi's two named non-pass rows and fog-w3's two
        named = sorted(f"{e:#010x}" for e, (v, _) in
                       fam["d2multi-w1"].items() if v != "pass")
        self.assertEqual(named, ["0x6fa12ce0", "0x6fa16310"])
        named_f = sorted(f"{e:#010x}" for e, (v, _) in
                         fam["fog-w3"].items() if v != "pass")
        self.assertEqual(named_f, ["0x6ff61b40", "0x6ff6fc80"])
        # refresh-55: 0x6ff6fc80 re-cites as RECORD-ARTIFACT via the
        # promoted wrapper (the UL row's fold); 0x6ff61b40 was already RA
        ra = [f"{e:#010x}" for e, (v, _) in fam["fog-w3"].items()
              if v == "record-artifact"]
        self.assertEqual(ra, ["0x6ff61b40", "0x6ff6fc80"])
        # FOG_W3's doc-split drift: row total + V/RA/INC/UO exact,
        # VD/UL/D prose-shifted by the two known conventions (the split
        # describes the 40-family base — VI/UL pinned at their
        # refresh-4-era values; refresh-5 moves only those two)
        self.assertEqual(DRIFT["fogw3_proposal_3760"],
                         DRIFT["canonical_3760"])
        self.assertEqual(DRIFT["fogw3_doc_split_vd_47"],
                         DRIFT["vd_at_refresh4_48"] - 1)
        self.assertEqual(DRIFT["fogw3_doc_split_ul_95"],
                         DRIFT["ul_at_refresh4_93"] + 2)
        self.assertEqual(DRIFT["fogw3_doc_split_d_10"],
                         DRIFT["d_at_refresh4_11"] - 1)
        self.assertEqual(DRIFT["fogw3_doc_split_vd_47"]
                         + DRIFT["fogw3_doc_split_ul_95"]
                         + DRIFT["fogw3_doc_split_d_10"]
                         + DRIFT["vi_at_refresh4_3564"]
                         + DRIFT["ra_at_refresh4_38"]
                         + DRIFT["inc_at_refresh4_2"]
                         + DRIFT["uo_at_refresh4_4"],
                         DRIFT["canonical_3760"])

    def test_refresh5_fold(self):
        """The refresh-5 fold (wave-44): FOUR families landed since
        refresh-4 — d2glide-widen2 `d2w2-run3` (176 = 169 V + 7 UL — the
        ENTIRE remaining non-thunk census of D2Glide.dll, 51/51 op
        coverage, float stratum exact under software fp80), d2gdi-widen2
        `d2w2-run3` (72 = 70 V + 2 UL — non-thunk census CLOSED 114/114
        with w1), d2net-widen2 `d2n2-run3` (73 = 71 V + 2 UL — module
        census CLOSED 136/136 with w1; the two UL rows are the same
        664-byte CRT jump-table dispatcher duplicated in the binary) and
        d2vidtst-w1 `d2v1-run3` (44 = 41 V + 3 UL — the corpus's 22nd
        PE: the video-test module ships as a base-install 1.14b EXE with
        ZERO exports, so both ordinal strata are empty by construction
        and the census strata alone clear the bar). Sibling runs
        asserted verdict-identical FIRST-HAND (runs 1-3 each). The three
        widen2 families are same-PE as their w1 families and disjoint by
        chained --exclude (verified); d2vidtst-w1 is disjoint by address
        space. All 14 non-pass rows named budget-edge UL, zero
        DIVERGED / RA / INCON / UNSUPPORTED."""
        fam, _ = load_family()
        key = lambda rows: {r["entry"]: r["verdict"] for r in rows}  # noqa: E731
        gens = {
            "d2glide-widen2": "glm2-d2glide-widen2/d2w2-run",
            "d2gdi-widen2": "glm2-d2gdi-widen2/d2w2-run",
            "d2net-widen2": "glm2-d2net-widen2/d2n2-run",
            "d2vidtst-w1": "glm2-d2vidtst-difftest/d2v1-run",
        }
        for label, base in gens.items():
            runs = [json.loads((ROOT / "build"
                                / f"{base}{i}" / "report.json")
                    .read_text())["functions"] for i in (1, 2, 3)]
            # runs 1 vs 2: the frozen pre-fold generations, identical
            self.assertEqual(key(runs[1]), key(runs[0]),
                             f"{label} run identity")
            fold_rows = {"d2vidtst-w1": (0x406b50, 0x40a890, 0x40e15a),
                         "d2gdi-widen2": (0x6f894930, 0x6f8967f0),
                         "d2net-widen2": (0x6fc327c0, 0x6fc34250)}
            if label in fold_rows:
                # refresh-69/71: run3 (the canonical citation) carries
                # the wrapper fold in-place; run3 = run1 off exactly
                # those rows
                v0, v2 = key(runs[0]), key(runs[2])
                moved = {e for e in v2 if v2[e] != v0.get(e)}
                self.assertEqual(moved, set(fold_rows[label]))
                for e in moved:
                    self.assertEqual(v0[e], "untriaged-liveness", hex(e))
                    self.assertIn(v2[e], ("pass-deadflag",
                                          "record-artifact"), hex(e))
                self.assertEqual({e: v for e, v in v2.items()
                                  if e not in moved},
                                 {e: v for e, v in v0.items()
                                  if e not in moved},
                                 "identity off the fold")
            else:
                self.assertEqual(key(runs[2]), key(runs[0]),
                                 f"{label} run identity")
        # exact per-family shapes
        shapes = {"d2glide-widen2": (176, 169, 0),
                  "d2gdi-widen2": (72, 70, 0),
                  "d2net-widen2": (73, 71, 0), "d2vidtst-w1": (44, 41, 0)}
        ra_pins = {"d2glide-widen2": 1, "d2vidtst-w1": 2}
        for label, (rows, v, ul) in shapes.items():
            self.assertEqual(self.uniq[label]["rows"], rows, label)
            self.assertEqual(self.uniq[label].get("VERIFIED-IDENTICAL", 0),
                             v, label)
            self.assertEqual(self.uniq[label].get("UNTRIAGED-LIVENESS", 0),
                             ul, label)
            for k in ("DIVERGED", "INCONCLUSIVE", "UNSUPPORTED-OPS"):
                self.assertEqual(self.uniq[label].get(k, 0), 0,
                                 f"{label} {k}")
            want_ra = ra_pins.get(label, 0)
            self.assertEqual(self.uniq[label].get("RECORD-ARTIFACT", 0),
                             want_ra, f"{label} RECORD-ARTIFACT")
        # same-PE widen2 families are disjoint from their w1 families
        self.assertEqual([e for e in fam["d2glide-widen2"]
                          if e in fam["d2glide-w1"]], [])
        self.assertEqual([e for e in fam["d2gdi-widen2"]
                          if e in fam["d2gdi-w1"]], [])
        self.assertEqual([e for e in fam["d2net-widen2"]
                          if e in fam["d2net-w1"]], [])
        # census-closure arithmetic per family doc
        self.assertEqual(len(fam["d2glide-w1"]) + len(fam["d2glide-widen2"]),
                         217)   # 41 + 176 = entire non-thunk census
        self.assertEqual(len(fam["d2gdi-w1"]) + len(fam["d2gdi-widen2"]),
                         114)   # 42 + 72 = 114/114 non-thunk
        self.assertEqual(len(fam["d2net-w1"]) + len(fam["d2net-widen2"]),
                         136)   # 63 + 73 = 136/136 non-thunk
        # every non-pass row is a named UL (first-hand extraction)
        named = {label: sorted(f"{e:#010x}" for e, (v, _) in fam[label].items()
                               if v != "pass")
                 for label in shapes}
        self.assertEqual(named["d2glide-widen2"],
                         ["0x6f877700", "0x6f87ae98", "0x6f87b980",
                          "0x6f87c1e6", "0x6f87c23c", "0x6f87d1e0",
                          "0x6f87d810"])
        self.assertEqual(named["d2gdi-widen2"],
                         ["0x6f894930", "0x6f8967f0"])
        self.assertEqual(named["d2net-widen2"],
                         ["0x6fc327c0", "0x6fc34250"])
        self.assertEqual(named["d2vidtst-w1"],
                         ["0x00406b50", "0x0040a890", "0x0040e15a"])

    def test_refresh5_family_delta_proposals(self):
        """Each refresh-5-era family cites the 3760 base in its own
        delta table (the four lanes landed out of order; no doc sees
        another's rows). Each proposal is exact for its moment and
        superseded by the canonical 4125 once all four fold."""
        self.assertEqual(DRIFT["d2glidew2_proposal_3936"],
                         DRIFT["canonical_3760"] + 176)
        self.assertEqual(DRIFT["d2gdiw2_proposal_3832"],
                         DRIFT["canonical_3760"] + 72)
        self.assertEqual(DRIFT["d2netw2_proposal_3833"],
                         DRIFT["canonical_3760"] + 73)
        self.assertEqual(DRIFT["d2vidtst_proposal_3804"],
                         DRIFT["canonical_3760"] + 44)
        self.assertEqual(DRIFT["canonical_4125"],
                         DRIFT["canonical_3760"] + 176 + 72 + 73 + 44)
        self.assertEqual(DRIFT["raw_landed_4165"],
                         DRIFT["raw_landed_3800"] + 365)

    def test_refresh6_fold(self):
        """The refresh-6 fold (wave-44): d2cmp-widen2 `d2m2-run3`
        (343 = 317 V + 21 UL + 5 classified FAIL — the D2CMP float
        stratum (18 float-hinted bodies + float ordinal) plus the
        census non-leaf pool; zero w1 overlap by chained --exclude;
        rerun x2; zero record-artifact/flags/lift-trap rows; the five
        FAIL rows and 21 UL rows named first-hand below; the
        doubled-budget probe at prefix 40001 closes the 210fb/2365d
        intervals -> UL there). Sibling runs 1-3 asserted
        verdict-identical FIRST-HAND; same-PE as d2cmp-w1 and disjoint
        by selection (verified)."""
        fam, _ = load_family()
        key = lambda rows: {r["entry"]: r["verdict"] for r in rows}  # noqa: E731
        runs = [json.loads((ROOT / "build"
                            / f"glm2-d2cmp-widen2/d2m2-run{i}"
                            / "report.json").read_text())["functions"]
                for i in (1, 2, 3)]
        for gen in runs[1:]:
            self.assertEqual(key(gen), key(runs[0]), "d2cmp-widen2 identity")
        self.assertEqual(self.uniq["d2cmp-widen2"]["rows"], 343)
        # refresh-28/29: the family cites d2m2-w3-regen3 (the
        # current-lifter re-generation under the sentinel-parity
        # harness; the run1-3 identity above is the historical
        # generation, flips vs run5-40001 asserted in
        # test_d2cmp_placement_succession)
        self.assertEqual(self.uniq["d2cmp-widen2"].get("VERIFIED-IDENTICAL",
                                                       0), 320)
        # refresh-44: 19 of the 20 UL rows re-cite under the
        # verified-deadflag policy via the promoted wrapper (14 -> VD,
        # 5 confirm RA). refresh-49: 0x6fe210fb — the one row
        # refresh-44 kept as §11 UL (budget-edge placement) — re-cites
        # under the memory-form cmp policy (run.py 2adbbe26) and
        # verifies RECORD-ARTIFACT (the stale CF/PF record is UNSAT
        # for its own operand images; the operand value witnesses from
        # the oracle page snapshot)
        self.assertEqual(self.uniq["d2cmp-widen2"].get("UNTRIAGED-LIVENESS",
                                                       0), 0)
        self.assertEqual(self.uniq["d2cmp-widen2"].get("DIVERGED", 0), 0)
        self.assertEqual(self.uniq["d2cmp-widen2"].get("RECORD-ARTIFACT",
                                                       0), 9)
        self.assertEqual(self.uniq["d2cmp-widen2"].get(
            "VERIFIED-DEADFLAG", 0), 14)
        self.assertEqual(self.uniq["d2cmp-widen2"].get("UNSUPPORTED-OPS",
                                                       0), 0)
        # same-PE disjointness from w1
        self.assertEqual([e for e in fam["d2cmp-widen2"]
                          if e in fam["d2cmp-w1"]], [])
        # every non-pass row is one of the 24 named (20 UL + 3 RA + 1
        # UNSUPPORTED; refresh-28: the old trio of classified FAIL do
        # not reproduce on 7d15b2ff — 2 fall to §11 UL, 1 traps on the
        # intra-body computed jump)
        nonpass = sorted(f"{e:#010x}" for e, (v, _) in
                         fam["d2cmp-widen2"].items() if v != "pass")
        self.assertEqual(len(nonpass), 23)
        # refresh-29: the 0x6fe20070 trap verifies outright under the
        # sentinel-parity harness (alt_seeds supplement) — no traps
        traps = sorted(f"{e:#010x}" for e, (v, _) in
                       fam["d2cmp-widen2"].items() if v == "lift-trap")
        self.assertEqual(traps, [])

    def test_d2mcpclient_repleak_succession(self):
        """The EMU-REP-FLAG-LEAK comparator succession, first-hand: the
        six d2mcpclient-w1 rows that were the named oracle-leak class
        (run3: verdict fail, DIVERGED) classify pass-oracle-repleak in
        the run4-repleak succession under --oracle-repleak verified —
        the witness (compare.repleak_witness) frozen per-seed as data:
        the 9-byte tail 81faffff0000f3a472 (cmp edx,0xffff / rep movsb
        / jb), the oracle's CF=1 after the cmp -> CF=0 at the jb across
        only-rep pre-states (REP MOVS is flag-preserving, SDM Vol 2A —
        the clear is the harness oracle's leak), and the lifted CF=1.
        run4 == run5 (rerun x2); every other row keeps its run3
        verdict; the family shape becomes 69 V + 6 ORACLE-REPLEAK +
        3 UL + 1 RA, DIVERGED 0."""
        fam, _ = load_family()
        key = lambda rows: {r["entry"]: r["verdict"] for r in rows}  # noqa: E731
        old = json.loads((ROOT / "build"
                          / "glm2-d2mcpclient-difftest/d2m1-run3"
                          / "report.json").read_text())["functions"]
        new = [json.loads((ROOT / "build"
                           / f"glm2-d2mcpclient-difftest/d2m1-run{i}-repleak"
                           / "report.json").read_text())["functions"]
               for i in (4, 5)]
        old_v = key(old)
        for gen in new:
            self.assertEqual(key(gen), key(new[0]), "rerun x2 identity")
        new_v = key(new[0])
        were_fail = sorted(f"{e:#010x}" for e, v in old_v.items()
                           if v == "fail")
        now_repleak = sorted(f"{e:#010x}" for e, v in new_v.items()
                             if v == "pass-oracle-repleak")
        self.assertEqual(were_fail, now_repleak)
        self.assertEqual(were_fail,
                         ["0x6fa51ef0", "0x6fa52320", "0x6fa525a0",
                          "0x6fa52670", "0x6fa527f0", "0x6fa52b20"])
        # refresh-55: the 3 UL rows fold under the verified-deadflag
        # policy via the promoted wrapper (2 pass-deadflag + 1
        # record-artifact) — excluded from the non-fail equality and
        # pinned explicitly
        folded = {0x6fa54bd0: "record-artifact",
                  0x6fa55b00: "pass-deadflag",
                  0x6fa55df0: "pass-deadflag"}
        self.assertEqual({e: v for e, v in old_v.items()
                          if v != "fail" and e not in folded},
                         {e: v for e, v in new_v.items()
                          if v != "pass-oracle-repleak"
                          and e not in folded})
        for e, want in folded.items():
            self.assertEqual(new_v[e], want, hex(e))
        # the witness, frozen as data on every folded seed
        wit = [sv.get("repleak") for f in new[0] if f["verdict"] ==
               "pass-oracle-repleak" for sv in f["seeds"].values()
               if sv.get("repleak")]
        self.assertGreaterEqual(len(wit), 6)
        for w in wit:
            self.assertEqual(w["tail_bytes"], "81faffff0000f3a472")
            self.assertEqual(w["cf_after_cmp"], 1)
            self.assertEqual(w["cf_at_jb_oracle"], 0)
            self.assertEqual(w["cf_at_jb_lifted"], 1)
            self.assertLess(w["edx"], 0xFFFF)
        # canonical shape
        self.assertEqual(self.uniq["d2mcpclient-w1"]["rows"], 79)
        self.assertEqual(self.uniq["d2mcpclient-w1"].get(
            "VERIFIED-IDENTICAL", 0), 69)
        self.assertEqual(self.uniq["d2mcpclient-w1"].get(
            "ORACLE-REPLEAK", 0), 6)
        # refresh-55: the 3 UL rows fold under the verified-deadflag
        # policy via the promoted wrapper (2 VD + 1 RA)
        self.assertEqual(self.uniq["d2mcpclient-w1"].get(
            "UNTRIAGED-LIVENESS", 0), 0)
        self.assertEqual(self.uniq["d2mcpclient-w1"].get(
            "VERIFIED-DEADFLAG", 0), 2)
        self.assertEqual(self.uniq["d2mcpclient-w1"].get(
            "RECORD-ARTIFACT", 0), 2)
        self.assertEqual(self.uniq["d2mcpclient-w1"].get("DIVERGED", 0), 0)

    def test_refresh7_fold(self):
        """The refresh-7 fold (wave-44): d2launch-widen1 `d2lw2-run3`
        (169 = 159 V + 9 UL + 1 RA — the D2Launch non-leaf pool, chained
        --exclude over all 41 w1 entries; the leaf census CLOSES 40/40
        with w1 (family 210/233 non-thunk); zero FLOAT_* p-code ops
        module-wide (float question CLOSES, the D2Gdi pattern); first
        corpus on the fp80-succession lifter 086f5d1e; the ONE RA row
        0x6fa71ec0 (seed-3 shr stale-flag-record, the known class) and
        the 9 UL rows named first-hand below; the probe witnesses
        0x6fa85a32's raw fail seed existing ONLY at prefix 40001
        (placement artifact)). Sibling runs 1-3 verdict-identical
        FIRST-HAND; same-PE as d2launch-w1 and disjoint by selection
        (verified)."""
        fam, _ = load_family()
        key = lambda rows: {r["entry"]: r["verdict"] for r in rows}  # noqa: E731
        runs = [json.loads((ROOT / "build"
                            / f"glm2-d2launch-widen1/d2lw2-run{i}"
                            / "report.json").read_text())["functions"]
                for i in (1, 2, 3)]
        for gen in runs[1:]:
            self.assertEqual(key(gen), key(runs[0]), "d2launch-widen1 identity")
        self.assertEqual(self.uniq["d2launch-widen1"]["rows"], 169)
        self.assertEqual(self.uniq["d2launch-widen1"].get(
            "VERIFIED-IDENTICAL", 0), 159)
        # refresh-56: the 9 UL rows fold under the verified-deadflag
        # policy via the promoted wrapper (7 VD + 2 RA)
        self.assertEqual(self.uniq["d2launch-widen1"].get(
            "UNTRIAGED-LIVENESS", 0), 0)
        self.assertEqual(self.uniq["d2launch-widen1"].get(
            "VERIFIED-DEADFLAG", 0), 7)
        self.assertEqual(self.uniq["d2launch-widen1"].get(
            "RECORD-ARTIFACT", 0), 3)
        for k in ("DIVERGED", "INCONCLUSIVE", "UNSUPPORTED-OPS",
                  "ORACLE-REPLEAK"):
            self.assertEqual(self.uniq["d2launch-widen1"].get(k, 0), 0, k)
        # same-PE disjointness from w1 + leaf-closure arithmetic
        self.assertEqual([e for e in fam["d2launch-widen1"]
                          if e in fam["d2launch-w1"]], [])
        self.assertEqual(len(fam["d2launch-w1"]) + len(fam["d2launch-widen1"]),
                         210)   # 41 + 169 = 210/233 non-thunk census
        # refresh-56: the 9 UL rows fold (7 VD + 2 RA); the non-pass
        # set is the same 10 rows (7 now VD, 2 now RA + the original RA)
        nonpass = sorted(f"{e:#010x}" for e, (v, _) in
                         fam["d2launch-widen1"].items() if v != "pass")
        self.assertEqual(nonpass,
                         ["0x6fa71b70", "0x6fa71ec0", "0x6fa74ff0",
                          "0x6fa84c20", "0x6fa85a32", "0x6fa86595",
                          "0x6fa865c6", "0x6fa87a90", "0x6fa88d14",
                          "0x6fa8a60e"])
        ra = [f"{e:#010x}" for e, (v, _) in fam["d2launch-widen1"].items()
              if v == "record-artifact"]
        self.assertEqual(sorted(ra), ["0x6fa71ec0", "0x6fa74ff0",
                              "0x6fa865c6"])

    def test_refresh7_family_delta_proposals(self):
        """d2launch-widen1's doc cites the 4468 base (refresh-6) in its
        own delta table — exact for its moment, superseded by this
        fold."""
        self.assertEqual(DRIFT["d2lww1_proposal_4637"],
                         DRIFT["canonical_4468"] + 169)
        self.assertEqual(DRIFT["canonical_4637"],
                         DRIFT["canonical_4468"] + 169)
        self.assertEqual(DRIFT["raw_landed_4677"],
                         DRIFT["raw_landed_4508"] + 169)

    def test_refresh8_fold(self):
        """The refresh-8 fold (wave-44): d2launch-widen2 `d2lw3-run3`
        (22 = 21 V + 1 UL — the module-closing remainder; D2Launch's
        non-thunk census CLOSED at 232/233 = 41 + 169 + 22, the CJ body
        0x6fa71ba0 permanently gapped on its unresolved BRANCHIND;
        zero w1/widen1 overlap by chained --exclude; zero
        DIVERGED/lift-trap rows; rerun x2; probe: 0x6fa7cfc0 has 5/8
        seeds passing outright at 40001 — the budget-edge shape)."""
        fam, _ = load_family()
        key = lambda rows: {r["entry"]: r["verdict"] for r in rows}  # noqa: E731
        runs = [json.loads((ROOT / "build"
                            / f"glm2-d2launch-widen2/d2lw3-run{i}"
                            / "report.json").read_text())["functions"]
                for i in (1, 2, 3)]
        # refresh-71: run3 (the canonical citation) carries the wrapper
        # fold in-place — 0x6fa7cfc0 (the documented budget-edge row)
        # verifies pass-deadflag via the promoted wrapper
        # (w83-ulfold/d2launch-widen2-r1/r2, x2); runs 1/2 stay frozen
        v0, v2 = key(runs[0]), key(runs[2])
        moved = {e for e in v2 if v2[e] != v0.get(e)}
        self.assertEqual(moved, {0x6fa7cfc0})
        self.assertEqual(v0[0x6fa7cfc0], "untriaged-liveness")
        self.assertEqual(v2[0x6fa7cfc0], "pass-deadflag")
        self.assertEqual({e: v for e, v in v2.items() if e not in moved},
                         {e: v for e, v in v0.items() if e not in moved},
                         "identity off the fold")
        self.assertEqual(self.uniq["d2launch-widen2"]["rows"], 22)
        self.assertEqual(self.uniq["d2launch-widen2"].get(
            "VERIFIED-IDENTICAL", 0), 21)
        self.assertEqual(self.uniq["d2launch-widen2"].get(
            "VERIFIED-DEADFLAG", 0), 1)
        self.assertEqual(self.uniq["d2launch-widen2"].get(
            "UNTRIAGED-LIVENESS", 0), 0)
        for k in ("DIVERGED", "RECORD-ARTIFACT", "INCONCLUSIVE",
                  "UNSUPPORTED-OPS", "ORACLE-REPLEAK"):
            self.assertEqual(self.uniq["d2launch-widen2"].get(k, 0), 0, k)
        # census closure: the D2Launch family partitions 232 of its 233
        # non-thunk census bodies across three same-PE rounds, pairwise
        # disjoint
        self.assertEqual([e for e in fam["d2launch-widen2"]
                          if e in fam["d2launch-w1"]], [])
        self.assertEqual([e for e in fam["d2launch-widen2"]
                          if e in fam["d2launch-widen1"]], [])
        self.assertEqual(len(fam["d2launch-w1"]) + len(fam["d2launch-widen1"])
                         + len(fam["d2launch-widen2"]), 232)
        self.assertEqual([f"{e:#010x}" for e, (v, _) in
                          fam["d2launch-widen2"].items() if v != "pass"],
                         ["0x6fa7cfc0"])

    def test_storm_record_repair_succession(self):
        """The shr-record-repair lifter succession, first-hand
        (root, pcodelift.find_shr_of_fixes widened to the full five-flag
        record: SF/ZF/PF emitted result-based for count != 0, forced
        stores; const-count candidates accepted; CF + the OF fallback
        arms kept). Experiment: oracle replays of seeds 0/1 match
        result-based semantics exactly (ECX=0x20007338 count=24 ->
        0x20, PF=0/SF=0). stormw1-run4-srec == run5-srec (rerun x2):
        the 0x6ffcd5a0 DIVERGED row and the 0x6ffcd600 RECORD-ARTIFACT
        row (its neighbor site, ZF record UNSAT) both verify pass
        outright; every other row keeps its frozen run3 verdict;
        lifter regression suites stay green (463 fp80 samples, 1496
        regression samples). Family shape: 57 V + 5 UL, DIVERGED 0,
        RA 0, VD 0 (the ver-1 generation's four flag-policy VD
        conversions are subsumed — the repaired record removes the
        divergence entirely)."""
        key = lambda rows: {r["entry"]: r["verdict"] for r in rows}  # noqa: E731
        old = json.loads((ROOT / "build"
                          / "glm2-storm-module-difftest/stormw1-run3"
                          / "report.json").read_text())["functions"]
        new = [json.loads((ROOT / "build"
                           / f"glm2-storm-module-difftest/stormw1-run{i}-srec"
                           / "report.json").read_text())["functions"]
               for i in (4, 5)]
        old_v = key(old)
        # refresh-62: run4-srec (the canonical citation) carries the
        # wrapper fold in-place — 5 UL rows re-cite 3 VD + 2 RA via the
        # promoted wrapper (w83-ulfold/storm-widen1-r1/r2, x2
        # identical); run5-srec stays the frozen pre-fold generation,
        # so the succession pair agrees EXACTLY OFF the fold rows
        new_v = key(new[0])
        # the succession's 2 named moves PLUS refresh-62's 5 fold moves
        self.assertEqual(sorted(f"{e:#010x}:{ov}->{new_v[e]}"
                                for e, ov in old_v.items() if ov != new_v[e]),
                         ["0x6ffb1330:untriaged-liveness->pass-deadflag",
                          "0x6ffb82c0:untriaged-liveness->pass-deadflag",
                          "0x6ffbccb0:untriaged-liveness->record-artifact",
                          "0x6ffcbe20:untriaged-liveness->record-artifact",
                          "0x6ffcd5a0:fail->pass",
                          "0x6ffcd600:record-artifact->pass",
                          "0x6ffdfbc0:untriaged-liveness->pass-deadflag"])
        moved = {e for e in new_v if new_v[e] != key(new[1])[e]}
        self.assertEqual(moved, {0x6ffb1330, 0x6ffb82c0, 0x6ffbccb0,
                                 0x6ffcbe20, 0x6ffdfbc0})
        for e in moved:
            self.assertEqual(key(new[1])[e], "untriaged-liveness", hex(e))
            self.assertIn(new_v[e], ("pass-deadflag", "record-artifact"),
                          hex(e))
        self.assertEqual({e: v for e, v in new_v.items() if e not in moved},
                         {e: v for e, v in key(new[1]).items()
                          if e not in moved}, "succession identity off the fold")
        self.assertEqual({e: v for e, v in old_v.items()
                          if e not in (0x6ffcd5a0, 0x6ffcd600)},
                         {e: v for e, v in key(new[1]).items()
                          if e not in (0x6ffcd5a0, 0x6ffcd600)})
        self.assertEqual(self.uniq["storm-widen1"]["rows"], 62)
        self.assertEqual(self.uniq["storm-widen1"].get(
            "VERIFIED-IDENTICAL", 0), 57)
        self.assertEqual(self.uniq["storm-widen1"].get(
            "UNTRIAGED-LIVENESS", 0), 0)
        self.assertEqual(self.uniq["storm-widen1"].get(
            "VERIFIED-DEADFLAG", 0), 3)
        self.assertEqual(self.uniq["storm-widen1"].get(
            "RECORD-ARTIFACT", 0), 2)
        for k in ("DIVERGED",
                  "INCONCLUSIVE", "UNSUPPORTED-OPS"):
            self.assertEqual(self.uniq["storm-widen1"].get(k, 0), 0, k)

    def test_d2lang_placement_succession(self):
        """The placement-boundary succession, first-hand: d2lang-w1's
        0x6fc44d40 (`_strncpy`, seed 3's PF image born AT the 20001-insn
        boundary — the doc's named astra boundary class) verifies
        pass-deadflag at the 40001 window under the verified policy,
        exactly as the doc's doubled-window probe predicted. ver5 ==
        ver6 at 40001 (rerun x2); every other row keeps its ver4
        verdict; family shape: 76 V + 2 VD + 1 RA, DIVERGED 0."""
        key = lambda rows: {r["entry"]: r["verdict"] for r in rows}  # noqa: E731
        old = json.loads((ROOT / "build"
                          / "glm2-d2lang-difftest/d2l1-ver4/report.json")
                         .read_text())["functions"]
        new = [json.loads((ROOT / "build"
                           / f"glm2-d2lang-difftest/d2l1-ver{i}-40001"
                           / "report.json").read_text())["functions"]
               for i in (5, 6)]
        old_v = key(old)
        for gen in new:
            self.assertEqual(key(gen), key(new[0]), "rerun x2 identity")
        new_v = key(new[0])
        self.assertEqual(sorted(f"{e:#010x}:{ov}->{new_v[e]}"
                                for e, ov in old_v.items() if ov != new_v[e]),
                         ["0x6fc44d40:fail->pass-deadflag"])
        self.assertEqual(self.uniq["d2lang-w1"]["rows"], 79)
        self.assertEqual(self.uniq["d2lang-w1"].get(
            "VERIFIED-IDENTICAL", 0), 76)
        self.assertEqual(self.uniq["d2lang-w1"].get(
            "VERIFIED-DEADFLAG", 0), 2)
        self.assertEqual(self.uniq["d2lang-w1"].get(
            "RECORD-ARTIFACT", 0), 1)
        self.assertEqual(self.uniq["d2lang-w1"].get("DIVERGED", 0), 0)

    def test_fog_static_dead_succession(self):
        """The static-liveness deadflag succession, first-hand
        (root, build/glm2-fog-widen2/static_deadflag_sweep.py wrapping
        prefix_check): fog-widen2's 0x6ff66330 (seed 3: the shr's PF
        record @0x6ff66369 whose interval never closes inside any
        budget — the rep loop reads only DF) verifies pass-deadflag
        under the STATIC witness: no PF reader anywhere downstream, the
        first PF touch is the unconditional write at `and ecx,3`
        @0x6ff66370. Three UL rows upgrade the same way (0x6ff621b0,
        0x6ff68780, 0x6ff70770 — witnesses in static_dead_data.jsonl).
        run4-sdead == run5-sdead (rerun x2); every other row keeps its
        frozen run3 verdict; the four RA rows are PRESERVED via the
        explicit exclude list (an UNSAT record is a lifter defect worth
        documenting even when its store is statically dead). Family
        shape: 44 V + 4 VD + 2 UL + 4 RA, DIVERGED 0."""
        fam, _ = load_family()
        key = lambda rows: {r["entry"]: r["verdict"] for r in rows}  # noqa: E731
        old = json.loads((ROOT / "build"
                          / "glm2-fog-widen2/fog2-run3/report.json")
                         .read_text())["functions"]
        new = [json.loads((ROOT / "build"
                           / f"glm2-fog-widen2/fog2-run{i}-sdead"
                           / "report.json").read_text())["functions"]
               for i in (4, 5)]
        old_v = key(old)
        for gen in new:
            self.assertEqual(key(gen), key(new[0]), "rerun x2 identity")
        new_v = key(new[0])
        flips = {e: (v, new_v[e]) for e, v in old_v.items() if v != new_v[e]}
        self.assertEqual(sorted(flips.items()), [
            (0x6ff621b0, ("untriaged-liveness", "pass-deadflag")),
            (0x6ff66330, ("fail", "pass-deadflag")),
            (0x6ff68780, ("untriaged-liveness", "pass-deadflag")),
            (0x6ff70770, ("untriaged-liveness", "pass-deadflag")),
        ])
        # RA rows preserved exactly
        for e, v in old_v.items():
            if v == "record-artifact":
                self.assertEqual(new_v[e], "record-artifact",
                                 f"{e:#010x} RA must be preserved")
        # witness data frozen in the wrapper's jsonl (the harness seed
        # records carry outcome/why; the static datum lives beside them)
        wit = [json.loads(line) for line in
               (ROOT / "build/glm2-fog-widen2/fog2-run4-sdead"
                / "static_dead_data.jsonl").read_text().splitlines() if line]
        self.assertEqual(len(wit), 4)
        for w in wit:
            self.assertEqual(w["readers_between"], 0)
            self.assertGreater(w["rewrite_pc"], w["store_pc"])
            self.assertEqual(w["outcome"], "pass-deadflag")
        self.assertEqual(self.uniq["fog-widen2"]["rows"], 54)
        self.assertEqual(self.uniq["fog-widen2"].get(
            "VERIFIED-IDENTICAL", 0), 44)
        # refresh-47: the 3 remaining UL rows verify pass-deadflag via
        # the promoted wrapper (w82-run3/fog-wrapper-r1/r2) — VD 4 -> 7
        self.assertEqual(self.uniq["fog-widen2"].get(
            "VERIFIED-DEADFLAG", 0), 7)
        self.assertEqual(self.uniq["fog-widen2"].get(
            "UNTRIAGED-LIVENESS", 0), 0)
        # refresh-34: the family cites fog2-run6-succ1 (the current-
        # lifter merge) — 0x6ff6c480's RA reclassifies §11 (the UNSAT
        # record witness after the or @0x6ff6c482 no longer trips)
        self.assertEqual(self.uniq["fog-widen2"].get(
            "RECORD-ARTIFACT", 0), 3)
        self.assertEqual(self.uniq["fog-widen2"].get(
            "RECORD-ARTIFACT", 0), 3)
        self.assertEqual(self.uniq["fog-widen2"].get("DIVERGED", 0), 0)

    def test_d2cmp_placement_succession(self):
        """The d2cmp placement succession, first-hand: d2cmp-widen2's
        two budget-edge FAIL rows (0x6fe210fb/0x6fe2365d — the doc's
        FLAG_POLICY-uncovered memory-form producers whose intervals
        close at doubled budget) classify untriaged-liveness at the
        40001 window, exactly as the lane's doubled-budget probe
        predicted. Two UL rows pass outright (0x6fe19070, 0x6fe28a1a)
        and three UL rows upgrade to proven RECORD-ARTIFACT
        (0x6fe12f90, 0x6fe13540, 0x6fe27caf — the FLAG_POLICY xor
        producers, witnesses in artifact-log.jsonl). run5 == run6 at
        40001 (rerun x2); the three IE rows keep failing. Family shape:
        319 V + 18 UL + 3 RA + 3 fail, DIVERGED 5 corpus-wide."""
        fam, _ = load_family()
        key = lambda rows: {r["entry"]: r["verdict"] for r in rows}  # noqa: E731
        old = json.loads((ROOT / "build"
                          / "glm2-d2cmp-widen2/d2m2-run3/report.json")
                         .read_text())["functions"]
        new = [json.loads((ROOT / "build"
                           / f"glm2-d2cmp-widen2/d2m2-run{i}-40001"
                           / "report.json").read_text())["functions"]
               for i in (5, 6)]
        old_v = key(old)
        for gen in new:
            self.assertEqual(key(gen), key(new[0]), "rerun x2 identity")
        new_v = key(new[0])
        flips = sorted(f"{e:#010x}:{ov}->{new_v[e]}"
                       for e, ov in old_v.items() if ov != new_v[e])
        self.assertEqual(flips, [
            "0x6fe12f90:untriaged-liveness->record-artifact",
            "0x6fe13540:untriaged-liveness->record-artifact",
            "0x6fe19070:untriaged-liveness->pass",
            "0x6fe210fb:fail->untriaged-liveness",
            "0x6fe2365d:fail->untriaged-liveness",
            "0x6fe27caf:untriaged-liveness->record-artifact",
            "0x6fe28a1a:untriaged-liveness->pass",
        ])
        self.assertEqual(self.uniq["d2cmp-widen2"]["rows"], 343)
        self.assertEqual(self.uniq["d2cmp-widen2"].get(
            "VERIFIED-IDENTICAL", 0), 320)
        # refresh-28/29: the family cites d2m2-w3-regen3 — the run5-40001
        # succession above is the historical first-hand record; the
        # current-lifter re-generation under the sentinel-parity
        # harness moves the 3 fail rows out of DIVERGED (2 -> §11 UL,
        # 1 -> verified outright). refresh-44: 19 of the 20 UL rows
        # re-cite under the verified-deadflag policy via the promoted
        # wrapper (14 -> VD, 5 confirm RA). refresh-49: 0x6fe210fb —
        # the one row refresh-44 kept as §11 UL (budget-edge placement)
        # — re-cites under the memory-form cmp policy (run.py 2adbbe26)
        # and verifies RECORD-ARTIFACT (the stale CF/PF record is UNSAT
        # for its own operand images; the operand value witnesses from
        # the oracle page snapshot). Family: 320 V + 14 VD + 9 RA +
        # 0 UL.
        self.assertEqual(self.uniq["d2cmp-widen2"].get(
            "UNTRIAGED-LIVENESS", 0), 0)
        self.assertEqual(self.uniq["d2cmp-widen2"].get(
            "RECORD-ARTIFACT", 0), 9)
        self.assertEqual(self.uniq["d2cmp-widen2"].get(
            "VERIFIED-DEADFLAG", 0), 14)
        self.assertEqual(self.uniq["d2cmp-widen2"].get("DIVERGED", 0), 0)

    def test_refresh8_family_delta_proposals(self):
        """d2launch-widen2's doc cites the 4637 base (refresh-7) in its
        own delta table — exact for its moment, superseded by this
        fold."""
        self.assertEqual(DRIFT["d2lww2_proposal_4659"],
                         DRIFT["canonical_4637"] + 22)
        self.assertEqual(DRIFT["canonical_4659"],
                         DRIFT["canonical_4637"] + 22)
        self.assertEqual(DRIFT["raw_landed_4699"],
                         DRIFT["raw_landed_4677"] + 22)

    def test_refresh6_family_delta_proposals(self):
        """d2cmp-widen2's doc cites the 4125 base (refresh-5) in its own
        delta table — exact for its moment, superseded by this fold."""
        self.assertEqual(DRIFT["d2cmpw2_proposal_4468"],
                         DRIFT["canonical_4125"] + 343)
        self.assertEqual(DRIFT["canonical_4468"],
                         DRIFT["canonical_4125"] + 343)
        self.assertEqual(DRIFT["raw_landed_4508"],
                         DRIFT["raw_landed_4165"] + 343)

    def test_refresh_intermediate_proposals_superseded(self):
        """Each refresh-time denominator was correct for its moment and
        is superseded by the next landing: 2215 (d2common-w2 proposal,
        missing d2win/d2client), 1308 (d2win proposal, missing
        w2+d2client), 1302 (d2client proposal, missing w2+d2win) — all
        reach 2349 once the missing families land, and 2678 once the
        refresh-2 families land."""
        self.assertEqual(DRIFT["w2_proposal_2215"],
                         DRIFT["canonical_958"] + 280 + 977)
        self.assertEqual(DRIFT["d2win_proposal_1308"],
                         DRIFT["canonical_958"] + 280 + 70)
        self.assertEqual(DRIFT["d2client_proposal_1302"],
                         DRIFT["canonical_958"] + 280 + 64)
        self.assertEqual(DRIFT["canonical_2349"],
                         DRIFT["w2_proposal_2215"] + 70 + 64)
        self.assertEqual(DRIFT["canonical_2349"],
                         DRIFT["d2win_proposal_1308"] + 977 + 64)
        self.assertEqual(DRIFT["canonical_2349"],
                         DRIFT["d2client_proposal_1302"] + 977 + 70)
        self.assertEqual(DRIFT["canonical_2678"],
                         DRIFT["canonical_2349"] + 67 + 42 + 63 + 157)

    def test_d2client_roster_count_was_passes_not_rows(self):
        """Drift resolved by report evidence: the wave-roster header's
        'D2Client 62 rows / 96.9%' counted PASSES; the landed
        d2l1-run3 report has 64 rows = 62 pass + 2 untriaged-liveness
        (62/64 = 96.9%). The canonical table carries 64."""
        self.assertEqual(DRIFT["d2client_rows_64"], 64)
        self.assertNotEqual(DRIFT["roster_d2client_62"],
                            DRIFT["d2client_rows_64"])
        self.assertEqual(self.uniq["d2client-w1"]["rows"],
                         DRIFT["d2client_rows_64"])
        d2l1 = dict(self.raw)["d2client-w1"]
        self.assertEqual(d2l1["VERIFIED-IDENTICAL"],
                         DRIFT["roster_d2client_62"])
        # refresh-54: the 2 UL rows fold under the verified-deadflag
        # policy (2 VD) — the roster UL count drops to zero
        self.assertEqual(d2l1["UNTRIAGED-LIVENESS"], 0)

    def test_deadflag_conversions_are_11_plus_11(self):
        """DEADFLAG_VERIFY_ALL.md's prose says '13 new conversions + 11
        re-asserted = 22' — its own per-row table shows ELEVEN
        conversion rows marked VERIFIED-DEADFLAG (storm-widen1 4,
        storm-widen2 4, d2game-w1 1, d2game-widen2 2; 13 = the probe's
        witnessed PD seeds). The canonical table carries the table's
        22 (11 + 11), verified against the frozen reports."""
        vd = Counter()
        for label, _, _ in FAMILIES:
            vd[label] = self.uniq[label].get("VERIFIED-DEADFLAG", 0)
        # storm-widen1's 4 flag-policy conversions were SUBSUMED by the
        # shr-record-repair succession (the repaired record removes the
        # divergence entirely — no conversion to witness any more)
        conversions = (vd["storm-widen2"]
                       + vd["d2game-w1"] + vd["d2game-widen2"])
        reasserts = vd["gameexe114d-widen5"] + vd["gameexe114d-widen6"]
        self.assertEqual(conversions,
                         DRIFT["deadflag_table_conversions_11"] - 4)
        self.assertEqual(reasserts, DRIFT["deadflag_table_conversions_11"])
        self.assertNotEqual(DRIFT["deadflag_prose_conversions_13"], conversions)
        # corpus-wide 22 loses storm-widen1's 4 to the shr-record repair
        self.assertEqual(conversions + reasserts, 18)

    def test_family_row_counts_match_landed_docs(self):
        """Landed vs unique: widen1 contributes 96-22=74, stormcrypto
        18-1=17, d2win-widen2 174-17=157; every other family keeps its
        full landed corpus."""
        landed = dict(self.raw)
        self.assertEqual(landed["gameexe114d-widen1"]["rows"], 96)
        self.assertEqual(self.uniq["gameexe114d-widen1"]["rows"], 74)
        self.assertEqual(landed["stormcrypto"]["rows"], 18)
        self.assertEqual(self.uniq["stormcrypto"]["rows"], 17)
        for label, n in (("dsetup", 40), ("storm", 20), ("gameexe114d", 24),
                         ("gameexe114dfloat", 26), ("gameexe114d-widen2", 96),
                         ("gameexe114d-widen3", 96), ("gameexe114d-widen4", 96),
                         ("gameexe114d-widen5", 96), ("gameexe114d-widen6", 96),
                         ("storm-widen2", 67), ("storm-widen3", 12),
                         ("d2game-w1", 57), ("d2game-widen2", 57),
                         ("animdata-w1", 22), ("d2common-w1", 280),
                         ("d2common-w2", 977), ("d2win-w1", 70),
                         ("d2client-w1", 64), ("d2cmp-w1", 67),
                         ("d2gdi-w1", 42), ("d2net-w1", 63),
                         ("fog-w1", 96), ("d2client-widen2", 64),
                         ("d2sound-w1", 86), ("d2gfx-w1", 71),
                         ("d2glide-w1", 41), ("d2ddraw-w1", 54),
                         ("bnclient-w1", 54), ("fog-widen2", 54),
                         ("d2direct3d-w1", 41), ("d2sound-widen2", 172),
                         ("d2lang-w1", 79), ("d2mcpclient-w1", 79),
                         ("d2launch-w1", 41), ("d2multi-w1", 41),
                         ("fog-w3", 109), ("d2glide-widen2", 176),
                         ("d2gdi-widen2", 72), ("d2net-widen2", 73),
                         ("d2vidtst-w1", 44), ("d2cmp-widen2", 343),
                         ("d2launch-widen1", 169), ("d2launch-widen2", 22),
                         ("d2vidtst-widen2", 190), ("d2gfx-widen2", 182),
                         ("d2ddraw-widen2", 109),
                         ("d2gfx-w3", 11),
                         ("d2direct3d-widen2", 177),
                         ("d2lang-widen1", 140),
                         ("d2mcpclient-w2", 82),
                         ("d2launch-cj", 1),
                         ("d2mcpclient-iat", 1),
                         ("storm-gated", 3),
                         ("d2cmp-gated", 4),
                         ("d2game-gated", 4),
                         ("d2vidtst-gated", 4),
                         ("d2client-gated", 6),
                         ("d2gfx-gated", 13),
                         ("gameexe-gated", 102)):
            self.assertEqual(self.uniq[label]["rows"], n, label)
            self.assertEqual(landed[label]["rows"], n, label)
        # d2win-widen2: 174 landed rows, 17 of them w1 re-verifications
        self.assertEqual(landed["d2win-widen2"]["rows"], 174)
        self.assertEqual(self.uniq["d2win-widen2"]["rows"],
                         174 - DRIFT["d2win_w1_widen2_overlap"])

    # -- doc + artifacts ------------------------------------------------------

    def test_doc_table_is_current(self):
        """The canonical doc's table must equal the regenerated one — the
        doc cannot silently go stale."""
        text = DOC.read_text()
        doc_rows = {}
        total = None
        for line in text.splitlines():
            if line.startswith("| ") and "---" not in line:
                cells = [c.strip() for c in line.split("|")[1:-1]]
                if cells[0] == "family" or cells[0] == "":
                    continue
                nums = [int(c.strip("*")) for c in cells[1:]]
                if cells[0].startswith("**"):
                    total = nums
                else:
                    doc_rows[cells[0]] = nums
        self.assertIsNotNone(total)
        self.assertEqual(set(doc_rows), {l for l, _, _ in FAMILIES})
        for label, _, _ in FAMILIES:
            c = self.uniq[label]
            want = [c["rows"]] + [c.get(k, 0) for k in COLUMNS]
            self.assertEqual(doc_rows[label], want, f"doc row {label}")
        self.assertEqual(total, [self.combined["rows"]]
                         + [self.combined.get(k, 0) for k in COLUMNS])

    def test_rerun_byte_identical_x2(self):
        """Rerun stability: a second full generation is byte-identical."""
        fam, raw = load_family()
        owners, uniq2, union2, combined2, overlaps2 = canonical(fam)
        lines2 = table_lines(uniq2, combined2)
        self.assertEqual(
            lines2, (OUT / "canonical_table.md").read_text().splitlines())
        payload = json.loads((OUT / "canonical_report.json").read_text())
        self.assertEqual(payload["combined"], dict(combined2))
        self.assertEqual(payload["union_rows"], len(union2))
        key = lambda o: json.dumps(o, sort_keys=True)  # noqa: E731
        self.assertEqual(sorted(map(key, payload["overlaps"])),
                         sorted(map(key, overlaps2)))

    def test_tool_shas_recorded(self):
        """The artifacts carry the live toolchain sha256s. Successions:
        pcodelift fc227259 -> 086f5d1e (fp80 transcendentals, fda19f0)
        and compare bc4146d6 -> 1c2e0769 / run 20180a04 -> b5fc6b68 ->
        582f3040 (the dec/inc/neg unary flag rule — the widen6 DIVERGED
        row 0x6fb9d08d reclassifies RECORD-ARTIFACT, x2, reclass-1/2)
        -> 2adbbe26 (the M1/M2 memory-form cmp rule — the d2cmp
        budget-edge row 0x6fe210fb reclassifies RECORD-ARTIFACT, x2,
        d2cmp-wrapper-memform-r2/r3) -> df5248a1 (the memory-form
        sub/add rule — the M1/M2 completion; unit-tested on the page
        snapshot soundness) /
        scale 3096995e -> 87a09df9 (the EMU-REP-FLAG-LEAK comparator
        rule — pass-oracle-repleak + repleak_witness); every folded
        family artifact predates each bump and cites the older shas —
        the families are frozen evidence, these pins are the live
        tool."""
        self.assertTrue(TOOL_SHA256["tools/recomp/difftest/scale.py"]
                        .startswith("87a09df9"))
        self.assertTrue(TOOL_SHA256["tools/recomp/difftest/run.py"]
                        .startswith("fd8c3ed5"))  # refresh-75: the dead-branch cleanup + the mem_operand write-log override
        self.assertTrue(TOOL_SHA256["tools/recomp/difftest/compare.py"]
                        .startswith("cb097eed"))  # the MEMDEBUG instrumentation removed  # refresh-75: the write-log operand source  # refresh-75: the generalized mem-operand condition + the FLAGS-order lf + the succ fallback
        self.assertTrue(TOOL_SHA256["tools/recomp/pcodelift.py"]
                        .startswith("9fbe9f75"))
        payload = json.loads((OUT / "canonical_report.json").read_text())
        self.assertEqual(payload["tool_sha256"], TOOL_SHA256)


if __name__ == "__main__":
    unittest.main(verbosity=2)
