# DCC dirs=16 tier — pixel verification of the unit-rotation stratum

Lane: wave 44 `glm2-dcc-dirs16`. The patch-payload DCCs are pixel-verified
(DCC_SPOTCHECK.md 16/398; DCC_FULL_SWEEP.md 679/679), but the BIG-tome
DCCs of ASSET_SWEEP_FULL.md (21,487 census-OK) only carry decode-tier
evidence. This lane adds the pixel tier to the **dirs=16 stratum** —
unit sprites with 16 rotations, the orientation count Game.exe actually
renders for walking/attacking actors: 14,405 census-OK records
(`fmt=dcc`, `v=OK`, `dirs=16`) in `build/glm2-asset-sweep/state.json`,
sha-deduped + on-disk filtered, all v6, sampled by deterministic
stratification (leg A: one per fpd stratum {1,3,5,8,12,16,19,24,28};
leg B: one per size band <8K / 8–32K / 32–128K / ≥128K; leg C: archive
round-robin top-up to 18; ≥16 required, else SKIP).

Machinery reused via import, ZERO harness changes
(`tests/glm_wave2/dcc_spotcheck_test.py`): generated C helper (links
only `runtime/src/dcc.c + d2pal.c + address_space.c`; gcc AND clang
clean at `-Wall -Wextra -Werror`) decodes EVERY direction/frame;
`tools/celview.py`'s Python decoder decodes the same bytes — per file:
frame counts (C == Python == 16*fpd == census), full pixel blob
BYTE-identical, per-frame dims + FNV-1a, streams_exact == 1 with
sub-stream read == declared, endpad C == Python in [0,8), census detail
match. Plus an authored 975-byte 16-direction DCC with hand-derived
frames, exact under gcc, clang, Python, and the celview CLI.

## Sample table (run 2026-10-08, fresh, gcc+clang, 3.9 s wall)

| leg | arch | file | fpd | bytes | frames |
|---|---|---|---|---|---|
| fpd=1 | d2data | data/global/monsters/PB/tr/pbtrlitDDhth.dcc | 1 | 80,087 | 16 |
| fpd=3 | d2data | data/global/missiles/shamanfireball.dcc | 3 | 24,281 | 48 |
| fpd=5 | d2data | data/global/missiles/FingerMageSpider.dcc | 5 | 63,377 | 80 |
| fpd=8 | d2data | data/global/missiles/Blowdart.dcc | 8 | 2,930 | 128 |
| fpd=12 | d2data | data/global/missiles/SkullIce.dcc | 12 | 103,958 | 192 |
| fpd=16 | d2data | data/global/missiles/BoneCast.dcc | 16 | 366,161 | 256 |
| fpd=19 | d2data | data/global/missiles/VampireMissile.dcc | 19 | 136,113 | 304 |
| fpd=24 | d2data | data/global/missiles/SandMaggotGooSpit.dcc | 24 | 50,956 | 384 |
| fpd=28 | d2char | data/global/CHARS/PA/TR/PATRLITDTHTH.dcc | 28 | 240,259 | 448 |
| band=<8K | d2data | data/global/missiles/Extra/Footsteps.dcc | 2 | 1,728 | 32 |
| band=8-32K | d2data | data/global/missiles/IceBolt.dcc | 6 | 18,909 | 96 |
| band=32-128K | d2data | data/global/missiles/BoneSpear.dcc | 6 | 82,064 | 96 |
| band=>=128K | d2data | data/global/missiles/ElecNovaB.dcc | 16 | 166,984 | 256 |
| topup | d2data | data/global/missiles/ChargedBolt.dcc | 10 | 113,177 | 160 |
| topup | d2char | data/global/CHARS/AM/HD/AMHDBHMA11HS.dcc | 16 | 39,282 | 256 |
| topup | d2exp | data/global/CHARS/AI/HD/AIHDBHMA11HS.dcc | 15 | 23,276 | 240 |
| topup | d2data | data/global/missiles/CurseArea.dcc | 20 | 34,860 | 320 |
| topup | d2char | data/global/CHARS/AM/HD/AMHDBHMA11HT.dcc | 15 | 36,956 | 240 |

**18 files / 3,552 frames / agreement 18/18 = 100.000% / 0
disagreements / 0 census-sha drift.** In-sample fpd: 14 distinct values
(1..28 of the population's 1..40); all 4 size bands; 3 archives; worst
trailing pad 7 bits; rerun + clang determinism (5-file spread) and an
18/18 state-skip resume (0.1 s). Per-file sha256/fnv_all/endpad:
`build/glm2-dcc-dirs16/report.json`.
## Honesty notes

- dirs=16 is the unit-rotation stratum Game.exe renders for
  walking/attacking actors; unlike the patch payload (100% `chars/`),
  the big-tome dirs=16 population is dominated by `data/global/missiles/`
  projectile art (sample: 12 missiles, 5 chars, 1 monster).
- Sample = 18/14,405 (0.12%), stratified not exhaustive;
  cross-implementation + invariant evidence, NOT human visual
  confirmation; shared-misreading risk is what dcc_test.c paper
  fixtures, the spot-check's hand golden, and the authored fixture
  address. Census decode counts not re-derived (0 sha drift).

## Reproduce

    python3 build/glm2-dcc-dirs16/run_dirs16.py --fresh   # real run, ~4 s
    python3 tests/glm_wave2/dcc_dirs16_test.py -v         # suite; SKIP w/o census evidence
