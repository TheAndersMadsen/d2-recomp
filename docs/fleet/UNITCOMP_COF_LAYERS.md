# UNITCOMP_COF_LAYERS — real 9-layer unit composite in COF priority order (wave 44)
Owner: glm2-unitcomp-cof-layers (requeue; written fresh — the rate-limited
prior attempt's partial served as a cross-check only). Composes the landed
cof-anim-timeline (COF priority tables), dcc.c (DCC decode) and the
sprite/town lanes (pinned town render, index FNV a700482d).
## The unit (real bytes, one token, NINE components)
COF `data\global\CHARS\BA\COF\BAWL1HS.COF` (d2char.mpq, 1269 B, sha256
8bf8f4e5…f95c): 9 layers, 16 dirs x 8 frames, ver 20, anim_rate 168, box
(-63,36,-106,10), keyframes all zero. Layer records: TR LG LA RA S1 S2 HD
SH (wc "hth") + RA,RH (wc "1hs") — body layers, a WEAPON layer (RH)
and a SHIELD layer (SH): strictly wider than cof-sprite-animate's 3-layer
MP walk (LA>RA>TR). Loadout (documented policy, real files): LIT light
armor on TR/LG/LA/RA/S1/S2/HD, BUC buckler on SH, SSD short sword on RH.
Components are DCC; decode via runtime/src/dcc.c (all: dirs=16,
frames/dir=8 == COF frames, streams_exact=1). Layer path resolution runs
through d2r_uc_layer_path with the COF RECORD's per-layer weapon class
(the game's rule — that is why shield files keep WLHTH names in a 1HS COF).
## Priority table evidence (new, from the real 1152-byte table)
All 128 (dir,frame) rows are permutations of the 9 components (cof-anim
corpus invariant re-asserted). Six distinct dir orders:
dir 0-5 front: RH RA LG TR LA S1 HD S2 SH (weapon BOTTOM, shield top);
dir 6-7: RA first, RH LAST (weapon flips to top — the classic flip);
dir 8-14 back: SH LA LG TR RA S2 HD S1 RH (near-reverse, RH top);
dir 15: RA LG TR SH LA S1 S2 HD RH (unique mixed order). Dir 0 holds one
order for all 8 frames.
## Method
Production d2r_uc_compose (runtime/src/unitcomp.c) on dir 0 frame 0 vs
two independent in-file references: (a) sequential per-layer compose
(in-file union bounds + hand-rolled ordered overwrites) — whole-canvas
byte-compare; (b) per-pixel topmost-opaque oracle — EVERY canvas pixel
classified: 674 multi-layer overlap + 718 solo + 1928 transparent
(>= 48 required; sampled CHECKs + full memcmp). ABLATIONS: (A) reversing
every dir-0 row -> 636/3320 px differ (19.2%), fnv 480c2627 -> 20d9fb63,
and the former BOTTOM layer surfaces at all 674 multi-cover pixels
(per-pixel assert; note the runner-up is NOT what a full reversal surfaces
once 3+ layers cover a pixel); (B) deterministic adjacent-slot-swap scan
-> RH<->RA already differs (40 px), first of the found pairs. Town: ds1 +
4 DT1 compose facts (132/9187/29, 1342110 px) + unit blit at the
documented anchor (800,448): 18 far + 1392 unit-opaque + 147
bbox-transparent probes; palette LUT identity; PPM + crop read-backs.
## Results (run-001, gcc; run-002 + clang + ASan/UBSan identical)
authored tier 18149 checks (5-layer body/weapon/shield COF, per-frame
order flips, missing-layer skip, ablations, determinism); REAL tier
259518 checks. Pins: COF 084b74ce, unit canvas 480c2627 (40x83),
composite index aba465ad, RGB a5f91cb9, PPM d6b1f866, crop 0cb35e73,
town a700482d (cross-lane). Rerun x2 byte-identical; gcc == clang; ASan
+UBSan clean, san PPM == O2 PPM.
## Finding: dcc.c consumer ownership (honest record)
The FIRST derivation run pinned a corrupted canvas: the harness freed
d2r_dcc_from_file's buffer before d2r_dcc_decode_direction, which borrows
it — at -O2 glibc recycled the chunk and decode silently read clobbered
bytes (canvas FNV 3caa2ffb, LG opaque 167 vs true 717). ASan caught the
UAF; ownership fixed (free after decode); O2/O1/ASan now agree everywhere
and pins were re-derived. dcc.c's contract is correct as documented
("owns the file bytes; free after use") — consumer-side discipline is the
lesson; two lane runs silently differed before the sanitizer run caught it.
## Limits / honesty
Pixel truth is INTRA-PIPELINE (decode + order are byte-truth of the real
files through the shipped parsers/composer; composition is verified
against in-file recomposition), NOT vs the original renderer. Unit anchor
(800,448), item loadout and COF<->DCC direction identity are documented
lane policy (16==16 asserted). Blend tables not exercised (all real layer
records carry ovl=0/eff=0; unitcomp_test.c covers blending authored).
Evidence: build/glm2-unitcomp-cof-layers/ — sandbox (reflink town staging
from the landed sprite lane + 10 files extracted from d2char.mpq;
MANIFEST.sha256), run-001/run-002 (byte-identical), run-san. Reproduce:
    cc -std=c11 -O2 -Wall -Wextra -Werror -Iruntime/include -o out \
      tests/glm_wave2/unitcomp_cof_layers_test.c runtime/src/{unitcomp,cof,
      dcc,map_compose,ds1,dt1,tile_blit,raster,palette,d2pal}.c
    ./out && ./out REAL <outdir> build/glm2-unitcomp-cof-layers/sandbox
