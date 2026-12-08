# specials.dt1 byte-diff — why pixel-identical files differ

Lane: wave 44 `glm2-specials-diff`. Closes the glm2-dt1-full-pixel
outbox proposal: `tiles/ACT4/Expansion/specials.dt1` vs
`tiles/expansion/specials.dt1` — both in the d2exp LoD tome
(bi=6766/6796) — decode pixel-identical (37 tiles, 252,173 px,
fnv_all `cef3f26f`, ppm0 `5be5f891`) yet differ in sha256. C proof:
run full-20261008-134604-8dc4793e rows 179/268, `.c.bin` canvases
817,152 B, identical sha256 `8be643824772b703…`.

## The whole diff is 3 bytes

| file | size | sha256 (16) |
|---|---|---|
| ACT4/Expansion/specials.dt1 | 314,149 B | `12c52880e439f22b` |
| expansion/specials.dt1 | 314,149 B | `7cbd7a7efed9ef18` |

Exactly 3 of 314,149 bytes differ (0.0010%), all 0x08 (ACT4/Expansion)
vs 0x01 (expansion) — the low byte of the tile-record `type` i32
(96-B record offset 0x14):

| offset | record | tiles 23/24/25 (floors, style 40, seq 14/13/12) |
|---|---|---|
| 0x9c8 | 23 (h -288 w 96, 22 blocks) | type 8 vs 1 |
| 0xa28 | 24 (h -320 w 160, 24 blocks) | type 8 vs 1 |
| 0xa88 | 25 (h -224 w 160, 11 blocks) | type 8 vs 1 |

Byte-identical everywhere else: the 276-B v7.6 header (version 7.6,
tile_count 37 @0x10c, body 0x114 @0x110, 260-B opaque region), the
other 34 tile records, all 757 block headers and payloads, and the 212
trailing bytes after the last payload.

## Classification

Gameplay-metadata divergence — NOT header timestamps (header equal),
NOT trailing padding (trailer equal; diffs mid-file), NOT an encoding
variant (same v7.6 layout, payload bytes identical). `type` is the DT1
field the engine resolves through its type tables (surface/gameplay
classification): one exporter's copy grades three consecutive
floor-special tiles type 8, the other type 1; graphics shipped twice
unchanged. dt1.c never reads `type` for decode or placement, so
identical decode-relevant bytes force bit-identical decodes.

## Dedup story (3 opportunities, two kinds)

1. Kurast/sets.dt1 — cross-archive byte-identical (same sha256).
2. BigCliff/cliffright.dt1 — cross-archive byte-identical (same sha256).
3. This specials.dt1 pair — pixel-identical, byte-DIFFERENT.

1-2 dedupe at the byte level (sha256-keyed, as the sweep already does
for verdict inheritance). 3 does NOT: a sha256 cache keeps both copies.
Decode-level dedup works — one canvas (817 KB) serves both records,
keyed on decode-relevant byte ranges. Caveat: `type` is real metadata;
if the runtime ever consumes it, the copies are NOT interchangeable —
keep it in semantic identity, cache only the pixels.

## Reproduce
    python3 tests/glm_wave2/specials_diff_test.py -v  # 8 tests; SKIPs w/o extract
    python3 build/glm2-specials-diff/analyze-20261008/specials_diff.py  # JSON facts
