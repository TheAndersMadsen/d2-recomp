# TEXT_STACK — string-TBL reader (wave 44, glm2-text-stack)

Status: string `.tbl` decoder LANDED and tested (`runtime/src/tbl.c` +
`runtime/include/d2r/tbl.h` + `runtime/src/tbl_test.c`, 612 authored-fixture
checks, gcc+clang `-Wall -Wextra -Werror` clean, ASan/UBSan clean). Font
`.tbl`, unicode tables and MPQ-hosted real-TBL verification are NOT started
(successor lane, see REMAINS).

## Format as implemented (docs/research/formats.md §6 checklist)

String `.tbl` (`data\local\lng\*\*.tbl` in the MPQs): 21-byte little-endian
header — u16 CRC (exposed as opaque metadata; algorithm unspecified, NOT
validated), u16 NodesNumber (declared record count), u32 HashTableSize,
u8 Version, u32 DataStartOffset (recorded, not relied on), u32 HashMaxTries
(probe budget), u32 FileSize (recorded, not enforced — buffer length wins).
Then u16 Indices[NodesNumber] (record number -> node slot), then
HashTableSize 17-byte nodes: u8 Active, u16 Index (record number),
u32 HashValue, u32 KeyOffset, u32 ValueOffset, u16 ValueLength — offsets are
ABSOLUTE file offsets; ValueLength INCLUDES the trailing NUL (value = len-1).

Lookup: D2 string hash = sdbm (`h = c + h*65599 mod 2^32`; vectors
`h("")==0`, `h("a")==0x61`), linear probe `(h % HashTableSize + t) %
HashTableSize` for `t < HashMaxTries`, skipping inactive nodes and
stored-hash mismatches; first key match wins (duplicates: first wins).
Keys `x`/`X` mean "unnamed" — addressed as `#<record>`; `lookup("#N")`
resolves record N through Indices[N], no hash involved.

Open-time validation (dcc/d2s hardening policy): header fit, u64-safe
geometry check (`21 + 2*NodesNumber + 17*HashTableSize <= len`), and the
full key/value payload of EVERY active node — any truncation inside a
declared string fails at open; later reads never touch unproven offsets.
No allocation, no globals; the handle borrows the caller's buffer, views
point into it.

## API (runtime/include/d2r/tbl.h)

    int      d2r_tbl_open(d2r_tbl *t, const uint8_t *data, size_t len);
    uint32_t d2r_tbl_count(const d2r_tbl *t);          /* declared records */
    int      d2r_tbl_lookup(const d2r_tbl *t, const char *key,
                            uint32_t *record, const char **value,
                            uint32_t *value_len);      /* hash or "#N" */
    int      d2r_tbl_at(const d2r_tbl *t, uint32_t n, uint32_t *record,
                            const char **key, const char **value,
                            uint32_t *value_len);      /* record order */
    uint32_t d2r_tbl_hash_name(const char *key);       /* sdbm */
    const char *d2r_tbl_errstr(int err);

Errors (house dcc/d2s convention): OK, ERR_ARG, ERR_TRUNCATED,
ERR_BAD_TABLE, ERR_BAD_OFFSET (defense-in-depth), ERR_NOT_FOUND (miss /
exhausted budget / inactive record). The brief said "negative codes";
dcc.h/d2s.h actually use OK=0 + sequential enums — we matched the house.

## Test matrix (tbl_test.c — authored fixtures only, no Blizzard bytes)

- sdbm vectors + genuine birthday-searched collision pair (`cxvridqv` /
  `bylpjlui` -> 849966033, hardcoded with the expected hash)
- empty + N-string tables (hit/miss/case-sensitivity/lengths/record
  numbers/empty key; value view excludes the stored NUL); duplicate keys
  (first wins); stored-hash mismatch (node skipped, still active);
  inactive node (gone from key lookup, `#N`, `at()`; count/active split)
- raw probe fixture (verified `ice`%4==3, `oak`%4==1): wrap-around hit,
  probe-budget exhaustion, zero budget (records still resolve via Indices)
- header round-trips (CRC/Version/DataStart, FileSize mismatch tolerated);
  hostile HashTableSize -> TRUNCATED
- truncation at EVERY byte offset (all -> ERR_TRUNCATED); per-byte garble
  sweep (defined codes only, no crash); NULL args
- LNG evidence (SKIP when priv/ absent): `priv/game/1.14d/D2.LNG`, 1536 B,
  READ-ONLY facts: MZ/PE32 machine 0x14c, e_lfanew 0x80, `.rsrc`+`.reloc`,
  no exports, sha256
  443b06d96aea1465b43f25c7921c9e4ea5ee391fed79108b461e232321f77433.
  `.LNG` is a resource-only language DLL, NOT a string TBL — string
  tables live only inside the (unextracted) MPQs.

## Path to on-menu text

1. THIS: string-TBL decode (done) — UI pulls strings by record/key from
   string.tbl / expansionstring.tbl / patchstring.tbl.
2. Assets: extract lng TBLs from d2exp.mpq/d2char.mpq (mpq.c exists).
3. Fonts: font .tbl ("Woo!\x01", 14-byte glyph records -> DC6 frame +
   advance) — dc6.c exists.
4. Runtime: D2Lang string API adapters + user32 text adapters
   (kernel32_text_adapters/user32shim draw via GDI paths already).
5. Integration: menu requests text -> tbl_lookup -> glyph metrics ->
   DC6 frames -> existing raster/present path.

## REMAINS (successor lane)

Font .tbl decoder; CRC confirmation on a real TBL; real-TBL golden tests
from `data\local\lng\ENG\*.tbl` extracted under priv/ (no game bytes in
git); DataStartOffset contract (real files claim 0x40); unicode mapping.
