# status — glm2-town-postcard (wave 44 integration gate)

LANDED (pending root commit).

One REAL composed frame from the four landed composition lanes:
townE1.ds1 + 4 TOWN DT1s -> ACT1 Pal.PL2 L12 whole-surface shade ->
MP greater-mummy sprite (TR,LA,RA) -> 4 real string.tbl records via
font_raster + the guest DrawTextA body -> menupanel f0 + ctrlpnl7 f0.
Painter order MAP -> SHADE -> SPRITE -> TEXT -> PANELS is stated lane
policy and is proven load-bearing (order-flip recompositions differ:
175 px text/panels, 4,296 px shade/sprite).

Verification: whole 1616x968 memcmp == hand recomposition that
re-decodes every layer and paints with its own loops; 512 probe
pixels across 8 per-layer classes (all >= 16) read back from the
final PPM; FNV pins for every stage S2 512ae3c8 / S3 4e298781 /
S4 bb7d78d1 / S5 1833b91b (the frame) / RGB f9b5bd55 / PPM 9ef40a1a
/ L31 a090e16e; cross-lane interlocks enforced (town a700482d,
shade-L12 0f2b379a, sprite decodes + unit canvas 0ffbc399, panel
decodes, font16 frames 6bf39c0a0a9010ff, sibling text placement
pins, town RGB db0743e9 via the L31 identity trick, L31 pipeline ==
no-shade pipeline byte-for-byte). Authored tier 369 checks; REAL
tier 1158 checks. gcc == clang, 3 runs + in-process x2 all
byte-identical, ASan/UBSan/leaks clean. Gates at close: `make poc
test runtime` exit 0 (100 PASS / 0 FAIL); `python3
tools/repo_guard.py tree` clean.

Evidence: build/glm2-town-postcard/ (gitignored): sandbox (reflink
copies of the sibling lanes' READ-ONLY staging), run-001/002/003,
run-san, authored/, logs, PPMs + viewable PNGs.

Honesty: pixel truth is intra-pipeline + cross-lane pins, NOT vs the
original renderer; shade/panel/text placement is lane policy
(documented in docs/fleet/TOWN_POSTCARD.md).
