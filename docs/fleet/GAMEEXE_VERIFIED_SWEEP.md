# GAMEEXE_VERIFIED_SWEEP — the 31 gameexe budget-edge rows under `verified`

Lane glm2-gameexe-verified-sweep (wave-44 bench #56; deadflag-verify-all
NEXT executed): every canonical gameexe-side UNTRIAGED-LIVENESS row —
dsetup `__chkstk`, gameexe114d corpus, float, widen1–4 — re-run under
the opt-in verified DEADFLAG policy (`compare.prefix_check(...,
deadflag="verified")` via the deadflag-verify-all driver pattern;
`verify_sweep.py` freezes each accepted witness as `dead_flag_data()`
JSON; run.py/compare.py/scale.py/pcodelift.py untouched; sandbox
reflinks Game.exe `631066c1649c…`==priv 1.14d, DSETUP `ad672597c675…`,
wrapper `3006113ef6…`). 7 corpora × {def control, ver-1, ver-2},
recipes byte-for-byte the frozen rounds (seeds 0–3, jobs 3, cache off;
widen3/4 `--prefix 20001`; float/widen3 fallbacks are no-ops today).

## Per-row result (default → verified per-seed, witnesses, upgraded)

| row | name | def | ver | wit | VERIFIED-DEADFLAG |
|---|---|---|---|---|---|
| `0x00407e50` | __chkstk (dsetup) | ULULULV | PDPDPDV | 3 | **yes** |
| `0x0042d700` | FUN_0042d700 (corpus) | VULVV | VPDVV | 1 | **yes** |
| `0x00607060` | FUN_00607060 (corpus) | ULVULV | PDVPDV | 2 | **yes** |
| `0x006ab0f7` | __RoundMan (corpus) | ULVVUL | PDVVPD | 2 | **yes** |
| `0x0042d460` | FUN_0042d460 (float) | VULVV | VPDVV | 1 | **yes** |
| `0x00607b90` | FUN_00607b90 (float) | VVVUL | VVVPD | 1 | **yes** |
| `0x0067b9f0` | FUN_0067b9f0 (float) | VULVV | VPDVV | 1 | **yes** |
| `0x00427bb0` | FUN_00427bb0 (widen1) | ULVULV | PDVPDV | 2 | **yes** |
| `0x0042d460` | FUN_0042d460 (w1∩float) | VULVV | VPDVV | 1 | **yes** (re-proof) |
| `0x004f6f60` | FUN_004f6f60 (widen1) | ULVVV | PDVVV | 1 | **yes** |
| `0x00594740` | FUN_00594740 (widen1) | ULVVUL | PDVVPD | 2 | **yes** |
| `0x00607b90` | FUN_00607b90 (w1∩float) | VVVUL | VVVPD | 1 | **yes** (re-proof) |
| `0x0067b9f0` | FUN_0067b9f0 (w1∩float) | VULVV | VPDVV | 1 | **yes** (re-proof) |
| `0x00474a70` | FUN_00474a70 (widen2) | VVVUL | VVVPD | 1 | **yes** |
| `0x004a0320` | FUN_004a0320 (widen2) | VVVUL | VVVPD | 1 | **yes** |
| `0x00512930` | FUN_00512930 (widen2) | RAULULUL | RAPDPDPD | 3 | no — RA refold |
| `0x005212d0` | FUN_005212d0 (widen2) | VULVV | VPDVV | 1 | **yes** |
| `0x00606e40` | FUN_00606e40 (widen2) | ULVVV | PDVVV | 1 | **yes** |
| `0x006082e0` | FUN_006082e0 (widen2) | VULRAV | VPDRAV | 1 | no — RA refold |
| `0x00604df0` | FUN_00604df0 (widen3) | VVULV | VVPDV | 1 | **yes** |
| `0x00607480` | FUN_00607480 (widen3) | ULRAVV | PDRAVV | 1 | no — RA refold |
| `0x0064cc30` | FUN_0064cc30 (widen3) | ULVVV | PDVVV | 1 | **yes** |
| `0x00687330` | _strncpy (widen3) | VVULV | VVPDV | 1 | **yes** |
| `0x006b0d90` | FUN_006b0d90 (widen3) | VULVV | VPDVV | 1 | **yes** |
| `0x006c8c80` | FUN_006c8c80 (widen3) | ULULULUL | PDPDPDPD | 4 | **yes** |
| `0x0044f930` | FUN_0044f930 (widen4) | VVULV | VVPDV | 1 | **yes** |
| `0x004744b0` | FUN_004744b0 (widen4) | ULVVUL | PDVVPD | 2 | **yes** |
| `0x004f71a0` | FUN_004f71a0 (widen4) | ULVULV | PDVPDV | 2 | **yes** |
| `0x00605210` | FUN_00605210 (widen4) | ULVULV | PDVPDV | 2 | **yes** |
| `0x00605280` | FUN_00605280 (widen4) | VRAULV | VRAPDV | 2 | no — RA refold |
| `0x006077c0` | FUN_006077c0 (widen4) | ULULVV | PDPDVV | 2 | **yes** |
| `0x00607f60` | FUN_00607f60 (widen4) | RAULVUL | RAPDVPD | 4 | no — RA refold |
| `0x006af315` | ___mtold12 (widen4) | ULVRAUL | PDVRAPD | 4 | no — RA refold |
| `0x006c72f0` | FUN_006c72f0 (widen4) | VULVV | VPDVV | 1 | **yes** |

V=pass UL=untriaged PD=pass-deadflag RA=record-artifact; chain witness
totals 3/5/3/8/8/9/20 = **56 records**, ver-2 byte-equal. **25 unique
conversions** (28 report-level: widen1 re-proves the 3 float-owned
overlap rows identically). The 6 RA refolds hold a proven-UNSAT record
seed: max-RANK folds RA 2.5 over PD 2.25, budget-edge seeds witnessed.

Regression: default controls reproduce the frozen canonical reports
per-seed on ALL 474 rows (40+24+26+4×96); non-target rows identical
under BOTH policies; reruns stable ×2; widen1∩float agrees row-for-row.
Canonical delta (rows 2349 unchanged): VERIFIED-DEADFLAG 22 → **47**,
UNTRIAGED 51 → **20** (all non-gameexe: d2common w1/w2 15, d2win 3,
d2client 2), RECORD-ARTIFACT 16 → **22**; V/VD/RA per family — dsetup
39/1/0, corpus 21/3/0, float 23/3/0, widen1 70/3/1, widen2 89/4/3,
widen3 88/5/3, widen4 86/6/4.
Reproduce/verify: `sh build/glm2-gameexe-verified-sweep/sweep.sh def|ver-1|ver-2`;
`python3 tests/glm_wave2/gameexe_verified_sweep_test.py` (12 tests,
SKIP-not-fail when build/ pruned) + canonical suite (20).
