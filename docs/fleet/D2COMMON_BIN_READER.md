# D2COMMON_BIN_READER — the .bin inverse: parse compiled payloads back into rows

Lane `glm2-d2common-bin-reader` (wave 44 bench #46), 2026-10-08. Compile
side is closed (36/36 bit-exact, EXCEL_COMPILE.md); this lane is the
inverse: parse D2Common's compiled `DATA\GLOBAL\EXCEL\*.bin` payloads back
into named rows/columns so future table edits can be diffed bin-vs-bin.
Reader = `tests/glm_wave2/d2common_bin_reader_test.py` (stdlib-only; 14
schemas / 768 descriptors embedded). GATE: `emit(parse(bin)) == bin`,
byte-identical, 16/16 tables.

## Container + decode contract

- Container (cache writer 0x006121F0): one u32 LE record count, then
  `count × stride` bytes. No schema header, no record-length field —
  table identity comes from the caller (file stem).
- Decode is last-writer-wins byte ownership: columns applied in descriptor
  order exactly like the compiler; each byte belongs to the LAST descriptor
  covering it (type 26 owns one bit: byte `off`, bit `aux%8`).
- Recovered type-23 writer layouts (excel_compile_test.c x_callback)
  extend descriptor spans: monstats2 0x657010 count byte 0x15+k + 12 code
  bytes 0x26+12k + sel-15 aggregate 0x25; cubemain inputs 0x669080 are
  8-byte subrecords (flags/idx/uid/qual/qty); monpreset 0x659990 keeps
  kind+id; cubemain output 0x6690b0's 84-byte container is shadowed by
  the plain lvl/plvl/ilvl + mod columns for 58 of 84 bytes — the reader
  keeps the head 9 bytes, first 3+3 pre/suf u16 slots, five gap bytes.
- Holes (bytes no descriptor reaches) must be zero — the compiler memset()s
  each record; all 16 payloads verify zero-hole. Canonical padding is
  checked per owner: NUL for type 1, spaces for 9/10, unowned bits 0.

## Results (real tier: reflink copies of build/glm2-txt-bin/run-001/bins/)

| table | rows | stride | cols | bits | cb | holes | sha256[:16] |
|---|---:|---:|---:|---:|---:|---:|---|
| armor | 202 | 424 | 193 | 0 | 0 | 7 | 25dd0a0080b8bf7c |
| weapons | 306 | 424 | 193 | 0 | 0 | 7 | 70f6677a8b2c0197 |
| misc | 151 | 424 | 193 | 0 | 0 | 7 | 4c0b0e6c2f888847 |
| cubemain | 151 | 328 | 103 | 0 | 10 | 4 | a907396dc4c5e20e |
| monstats2 | 609 | 308 | 125 | 60 | 16 | 23 | 9d605ca4a2039ce9 |
| skills | 357 | 572 | 238 | 39 | 0 | 31 | 0b57ba62b6b5c74b |
| states | 185 | 60 | 69 | 40 | 0 | 4 | 534886c9d4022928 |
| experience | 101 | 32 | 8 | 0 | 0 | 0 | 2cffe98258e40e45 |
| books | 3 | 32 | 9 | 0 | 0 | 1 | 1f50356b5340ecfd |
| lvlmaze | 81 | 28 | 7 | 0 | 0 | 0 | 4da089a98d38235a |
| monseq | 1010 | 6 | 5 | 0 | 0 | 0 | 09fae7cb918e426b |
| montype | 59 | 12 | 6 | 0 | 0 | 0 | 81c4732b29d441a6 |
| events | 13 | 2 | 1 | 0 | 0 | 0 | a5752635f978bbba |
| monai | 148 | 2 | 1 | 0 | 0 | 0 | 0c4c75bda2029730 |
| misscalc | 43 | 4 | 1 | 0 | 0 | 0 | c19cdc632ae9fb97 |
| monpreset | 229 | 4 | 2 | 0 | 1 | 0 | a61f484c591d4e76 |

All 16 PARSED-CONSISTENT: every byte explained, canonical padding, zero
holes, emit(parse(bin)) byte-identical. Counts match the BIN_STRUCTS.md
census axis; strides match D2COMMON_SCHEMA.md 16/16. 31 tests: schema
integrity + byte accounting, authored round-trips (all four type-23
writers), negatives, real tier (SKIPs without the sandbox).

## Honesty / named ambiguity

1. No self-description: same-stride payloads are only told apart by stem
   and count (armor/weapons/misc share one grammar).
2. cubemain output pre/suf lists: only the first 3+3 u16 slots survive
   (mod columns overwrite later slots); zero slots ≡ list end.
3. monstats2 0x25 is derived (Σ(count−1) clamped 0xFE); the suite
   re-derives it from the counts for all 609 rows.
4. Link-backed columns decode to INDEX values, not keys (NEXT: pools).

Reproduce:
    cp --reflink=always build/glm2-txt-bin/run-001/bins/*.bin \
       build/glm2-d2common-bin-reader/bins/
    python3 tests/glm_wave2/d2common_bin_reader_test.py
