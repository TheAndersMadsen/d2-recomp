# LNG_READER — PE32 resource reader for language DLLs (wave 44, glm2-lng-reader)

Status: LANDED. `runtime/src/lng.c` + `lng.h` + `lng_test.c`: 10,593
authored-fixture checks, gcc+clang `-Wall -Wextra -Werror` clean, ASan/
UBSan clean, deterministic; `make runtime` 30/30 PASS. Test lives at
`runtime/src/lng_test.c` (only that dir auto-builds; the roster's
`tests/glm_wave2/` path would need a Makefile edit).
## The walk as implemented (raw-file layout, pe_image.c policy)

`d2r_lng_open(t, bytes, len)` parses MZ → PE32 (i386) → data dir [2] →
section table, then proves the whole tree at open: root (TYPE ids) →
type dirs (NAME ids or inline UTF-16 names) → name dirs (LANGUAGE ids →
16-byte data entries), all bounds-checked inside the declared resource
extent, leaf payloads span-checked, fan-outs capped, depth violations /
back-pointers → BAD_TREE. Key facts: EVERY entry offset (subdir, data
entry, inline name) is relative to the START of the resource directory;
leaves hang off depth-2 dirs. Zero alloc, borrowed views; an
unreferenced raw tail cut by the buffer end is tolerated (tbl's
buffer-wins policy).

## API (runtime/include/d2r/lng.h)

    int      d2r_lng_open(d2r_lng *t, const void *bytes, size_t len);
    uint32_t d2r_lng_count(const d2r_lng *t);
    int      d2r_lng_at(const d2r_lng *t, uint32_t i, d2r_lng_entry *out);
    int d2r_lng_find(const d2r_lng *t, uint16_t type, uint32_t name,
                     uint16_t lang, d2r_lng_entry *out);
    int d2r_lng_msg(const d2r_lng *t, const d2r_lng_entry *mt, uint32_t id,
                    const void **text, uint32_t *len, uint32_t *flags);
    int d2r_lng_string(const d2r_lng *t, const d2r_lng_entry *st,
                       uint32_t slot, const void **utf16, uint16_t *cch);
    int d2r_lng_utf8(const void *utf16, size_t cch, char *out, size_t cap);

Errors (house tbl/dcc enum): OK, ARG, TRUNCATED, BAD_IMAGE, NO_RESOURCE,
BAD_OFFSET, BAD_TREE, NOT_FOUND. Message walk honors per-block
OffsetToEntries; ANSI trims at first NUL, UTF-16LE trims trailing NUL
units; transcoder handles surrogate pairs, rejects lone ones.

## Fixture story (no Blizzard bytes)

In-test resource-only PE32 per the tools/recomp/test_pe.py builder
style: three leaves — RT_STRING slots, RT_RCDATA via a NAMED Unicode
entry, RT_MESSAGETABLE with ANSI + UTF-16LE entries. Coverage:
round-trips, header rejections, no-resource, hostile trees (fan-out,
cycle, wrong-depth leaf), truncation at EVERY byte below the exact
validity threshold (0x7CE), per-byte garble sweep, determinism, NULLs.

## Real evidence — priv/game/1.14d/D2.LNG (READ-ONLY; facts only)

1536 B, PE32 i386, no imports/exports; .rsrc va 0x1000 vsize 0x1DC;
data dirs only [2] (0x1000, 0x1DC) + [5] basereloc. Tree (test-walked):
type 9 RT_ACCELERATOR / name 100 / lang 0x409 → 8-byte record (fVirt
0x93, key 0x58, cmd 0x9CA4); type 11 RT_MESSAGETABLE / name 1 / lang
0x409 → 0x134 B: one block, ids 0xEFFF0001..0xEFFF0008, all ANSI,
lengths 24,46,31,35,28,25,24,25, each ending CR LF (Storm launcher
errors; content withheld). NOT RT_STRING/RCDATA.

## Localization path (LNG → tbl → font_raster)

UI strings do NOT come from the LNG: they live in `data\local\lng\ENG\*.tbl`
inside the MPQs → tbl.c → font .tbl glyphs → DC6 frames → font_raster.c
blit → user32_text_adapters.c surfaces. The LNG is the launcher/failure
tier (Storm errors when MPQs are missing); lng.c covers that tier.
pe_image.h exposes no resource walk nor raw-byte access from a
d2r_pe_image, so lng.c reads raw file bytes — exactly what
d2r_pe_load_datafile copies into the arena (accessor = PROPOSAL).

REMAINS: pe_image composition test once a raw-view accessor lands;
other language packs' LNGs (likely RT_STRING) — decoder ready,
fixture-tested only; launcher-error adapter over d2r_lng_msg.
