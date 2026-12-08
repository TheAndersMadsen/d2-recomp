# Unit assets: COF, AnimData.d2 and composite unit animation

Status: verified 2026-10-07 (wave 13, w13-unit-assets). Modules:
`runtime/src/cof.c`, `runtime/src/animdata.c`, `runtime/src/unitcomp.c`
(APIs `runtime/include/d2r/cof.h`, `animdata.h`, `unitcomp.h`; suites
`cof_test.c`, `animdata_test.c`, `unitcomp_test.c`). This doc records the
on-disk formats, the composition rules the modules implement, and the
exact evidence. Format facts only; no game code or assets are reproduced
here.

## COF — component object file

One COF describes one composite unit animation:
`<token><mode><wclass>.cof` (7 name characters, e.g. `BAWLHTH.cof` =
BA + WL + HTH), stored at
`data\global\<chars|monsters>\<tok>\COF\`.

Layout (little-endian throughout):

    header (28 bytes):
      0  u8  layer count          (<= 16 in stock data)
      1  u8  frames per direction
      2  u8  direction count
      3  u8  version              (20 in 1.14d; treated as opaque)
      4  u32 unknown                (opaque)
      8  i32 x_min                unit bounding box (screen px)
     12  i32 x_max
     16  i32 y_min
     20  i32 y_max
     24  u16 anim_rate            same scale as the AnimData "speed"
     26  u16 zero

    per layer (9 bytes, layer_count records):
      0  u8  component            0=HD 1=TR 2=LG 3=RA 4=LA 5=RH 6=LH 7=SH
                                      8..15 = S1..S8
      1  u8  shadow
      2  u8  selectable
      3  u8  override_trans_lvl   when nonzero, draw_effect selects a blend
      4  u8  draw_effect          blend table index (D2R_COF_EFFECT_*)
      5  4B  weapon class         NUL-padded, e.g. "HTH"; names the DCC

    keyframes: frames_per_dir bytes; nonzero = trigger id firing on that
               frame (attack/missile/sound/skill; codes kept opaque here)
    priority:  directions x frames_per_dir x layer_count bytes; for each
               (direction, frame) the layer_count bytes list component ids
               in DRAW ORDER — slot 0 draws first (bottom), the last slot
               on top. This per-frame order is the classic D2 layering
               rule (the weapon arm flips behind the torso in the
               back-view directions).

Stock COFs record all layers with `override_trans_lvl = 0`, so layers
draw opaque; blend selection only engages when the override byte is set.
Verified on real 1.14d data: `bawlhth.cof` = 8 layers (TR LG LA RA S1 S2
HD SH, all `hth`, all ovr=0/eff=0), 8 frames, 16 directions, ver 20,
box (-56,-90)-(35,10), anim_rate 168 — matching its AnimData record.

The parser (`d2r_cof_parse`) is hardened: every read is bounds-checked,
counts are range-limited before allocation (16 layers / 64 directions /
256 frames caps), a priority byte outside 0..15 is `D2R_COF_ERR_BAD_ORDER`,
and malformed input returns an error code, never UB. The test truncates
and garbles a fixture at every byte offset and fuzzes 600 biased buffers.

## AnimData.d2 — per-animation frame counts, speed, triggers

`data\global\AnimData.d2` holds, for every unit animation, the
frames-per-direction, the animation speed and the per-frame event
triggers, keyed by COF base name (e.g. "BAWLHTH"). The 1.14d file is
411,104 bytes and parses to exactly 2563 records (both verified below).

Layout: 256 hash buckets stored back to back, bucket id = the COF-name
hash (sum of the uppercased name bytes mod 256 — every stock record
hashes into its containing bucket; 0 mismatches on the real file). Each
bucket:

    u32  record count            (stock max is 67)
    then count records:
      8B   name                  NUL-padded uppercase, name[7] must be 0
      u32  frames per direction
      u16  speed                 fps = speed * 25 / 256 (speed 256 = 25 fps)
      2B   zero padding
      144B event triggers        one byte per frame index; 0 = no event,
                                 nonzero = trigger code on that frame

The record size (8+4+2+2+144 = 160 bytes), the 67-record bucket cap and
the strict block count keep the walk fuzz-safe; trailing bytes after
bucket 255 are rejected (`D2R_ANIMDATA_ERR_TRAILING`). Duplicate names
are legal in stock data (same name, different frame counts); lookup is
case-insensitive with an `nth` selector.

## Composite unit animation (unitcomp)

The game draws a unit by stacking up to 16 component sprites for one
animation. `unitcomp.c` is the glue, in two parts.

Path resolution (pure string work, exact game lookup names, backslash
separators, canonical uppercase):

    COF:    data\global\<chars|monsters>\<tok>\COF\<tok><mode><wclass>.cof
    layer:  data\global\<cls>\<tok>\<COMP>\<tok><COMP><code><mode><wc>.<ext>

The layer item code is the equipped item's graphic code ("LIT"/"MED"/"HVY"
armor levels, helm/shield/weapon codes; "" when the slot is bare — the
game then simply does not draw the layer). The weapon-class segment comes
from the COF layer record, not the COF name — that is how axe variants
pick `FARHAXENUHTH.dcc` while the COF stays `FANUHTH`. Verified examples:
`BAHDLITNUHTH.dcc`, `BATRHVYA11HS.dc6`, `FAS1WLHTH.dcc`.

Compositing (`d2r_uc_compose`): for one (direction, frame), walk the COF
priority table in draw order and blit each present layer's decoded DCC
frame onto a shared canvas. The canvas box is the union of the involved
frames' boxes in direction-relative coordinates (negative origins
supported); pixels equal to 0 are transparent. A layer whose COF record
sets `override_trans_lvl` blends through the matching .pl2 blend table
(blend25/50/75, screen, multiply, indexed `[src * 256 + dst]`); when the
table is absent the layer falls back to opaque. Oversized unions
(> 16384 per axis or > 64M pixels) are a clean `D2R_UC_ERR_TOO_BIG`.

## Verification matrix

All commands run in the repo root; private outputs under
`build/w13-unit-assets/` (gitignored). Inputs frozen with sha256 recorded
in `build/w13-unit-assets/hashes/`.

1. Direct builds, gcc 16.1.1 and clang 22.1.8,
   `-std=c11 -Wall -Wextra -Werror -pedantic`: all three suites compile
   clean and pass (`runtime cof: PASS`, `runtime animdata: PASS`,
   `runtime unitcomp: PASS`; each: fixture exact / file wrapper /
   truncation sweep at every byte / garbling sweep / fuzz 600 or 400
   buffers / structural errors exact).
2. Shared build path (the `make runtime` rule): with
   `BUILD_DIR=build/w13-unit-assets/mk`, `make` builds
   `cof_test`, `animdata_test`, `unitcomp_test` via
   `DEPS_unitcomp` and all three pass.
3. ASan/UBSan (clang, `-fsanitize=address,undefined
   -fno-sanitize-recover=all`): all three suites and one full real-data
   smoke run clean, exit 0.
4. Real-data smoke (already-extracted 1.14d tree `build/assets/`,
   game data unchanged; outputs are derived images in a gitignored dir):

       build/w13-unit-assets/out/unitcomp_test_gcc build/assets \
         build/w13-unit-assets/out

   - AnimData.d2: 411,104 bytes -> 2563 records; hash-vs-bucket
     mismatches: 0; `animdata_test <file> BATNHTH BAWLHTH` exit 0.
   - COF cross-checks: BATNHTH 8/16/16 @80, BAWLHTH 8/8/16 @168,
     FANUHTH 4/20/8 @256, FAWLHTH 4/10/8 @256 — frames and speed equal
     to their AnimData records, and equal to every component DCC header
     (all `streams_exact=1`).
   - Composites: directions 0 and 4 for BA TN/WL and FA NU/WL written as
     8 PPM strips; foreground coverage 35–58% (none blank). Visual check
     of `unit_BA_WL_d0.ppm` and `unit_FA_WL_d0.ppm` shows the barbarian
     and the fallen walk cycles with correct layering (shield over/under
     torso per the COF priority table).

Scope guard: this verifies parsing, path resolution and per-frame draw
order only. Animation semantics beyond that (trigger-code meaning,
speed interpolation, shadow rendering, .pl2 blend correctness on real
overrides — stock COFs never set the override byte) are intentionally
not claimed. Actual game boot and canonical builds belong to w12-boot.

## API quick reference

    d2r_cof_parse / d2r_cof_from_file / d2r_cof_free
    d2r_cof_priority(cof, dir, frame, slot)  -> component id or -1
    d2r_cof_component_name / d2r_cof_component_index
    d2r_animdata_parse / d2r_animdata_from_file / d2r_animdata_free
    d2r_animdata_hash(name)                  -> bucket id
    d2r_animdata_find(ad, name, nth) / d2r_animdata_count(ad, name)
    D2R_ANIMDATA_FPS(speed)                  -> whole fps
    d2r_uc_cof_path / d2r_uc_layer_path / d2r_uc_fs_path
    d2r_uc_compose(cof, dir, frame, layers[16], blend[5], out)
    d2r_uc_frame_free

Error enums are per module (`D2R_COF_ERR_*`, `D2R_ANIMDATA_ERR_*`,
`D2R_UC_ERR_*`) with `*_errstr` helpers; every failure leaves the output
struct empty (no borrowed pointers, no leaks on reuse without free).
