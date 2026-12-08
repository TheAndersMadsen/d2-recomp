# MPQ runtime reader (d2r/mpq.h, d2r/mpq.c) — reversing notes

Status: DONE for 1.14d scope. Clean-room per ARCHITECTURE §9.2: written
from the public MPQ format description (StormDev wiki / StormLib docs);
`tools/mpq.py` is the behavioral reference, MIT-licensed StormLib the
format oracle. No Blizzard or StormLib code is transliterated.

## Scope

What D2 1.14d actually ships (all verified against the real archives in
`priv/game/1.14d/` — see Verification):

- format v1 (`formatVersion=0`, header 0x20) and v2 (`=1`, 0x2C, 64-bit
  table hi-words + hi block table); v3-size headers (0x44) tolerated —
  the v2 field layout through 0x2B is identical; v4 (`formatVersion=3`,
  0xD0) rejected with `D2R_MPQ_ERR_UNSUPPORTED`
- header search at offset 0, then every 0x200 multiple (archives
  embedded in PE files / installer tomes — `patch_d2.mpq` really sits at
  0x200), plus the v3 user-data header (`MPQ\x1b`) pointer at +0x08
- encrypted hash/block tables (`(hash table)` / `(block table)` keys,
  HashString type 3; the published constants 0xC3AF3770 / 0xEC83B3A3
  are asserted in mpq_test.c)
- single-unit and sectored files, per-sector encryption (key+i; offset
  table key-1), SECTOR_CRC layout (contents parsed, never verified)
- file keys: HashString(basename, 3); KEY_ADJUSTED:
  `key = (key + block_offset) ^ file_size`
- compression masks 0x02 zlib, 0x08 PKWARE DCL implode, 0x10 bzip2,
  0x01 adaptive (FGK) huffman, 0x40/0x80 IMA-style ADPCM mono/stereo —
  chained in Storm's fixed stage order (bzip2 → pkware → zlib → huffman
  → adpcm-stereo → adpcm-mono). The first payload byte of a COMPRESS
  unit/sector is the mask; mask 0x00 means stored.
- IMPLODE flag: whole-unit PKWARE DCL without a mask byte

Not supported (clear error codes, never crashes): patch files
(FLAG_PATCH), sparse (0x20), LZMA (0x12), v4 headers.

## Implementation map (one TU, runtime/src/mpq.c)

1. utilities, bounds-checked LE readers, error strings
2. one-time tables — MPQ crypt (seed 0x00100001, 5 entries per index1
   interleaved into the 0x500-entry table) + DCL peek tables + the
   ASCII literal table (13-bit, code bits arrive MSB-first so they are
   bit-reversed into LSB-first peek order). Built once under an
   atomic_flag lock (`tables_init`); concurrent first opens are safe
   (ThreadSanitizer-clean).
3. HashString / word decryption (public MPQ crypt)
4. PKWARE DCL explode — LSB-first bit stream, flag bit consumed in both
   branches, 8-bit peek selects length/distance codes (only the code's
   pattern bits are consumed), length codes 0..15 with extras, end
   marker = code 15 + 0xFF extra (symbol 0x305). Reference vector from
   zlib's contrib/blast asserted in mpq_test.c. Matches past EOF zero
   fills the peek window; the CALLER validates the produced size
   (StormLib-style strict: produced != wanted => DECOMPRESS).
5. adaptive (FGK) huffman — MPQ flavor: first stream byte selects one
   of 9 initial weight tables (binary/text/packet/ADPCM/stereo
   variants), symbol 0x100 ends, 0x101 is the NYT escape, weights only
   rebalance on NYT insertions for the sparse (type 0) table
6. MPQ IMA-ADPCM — header: unused byte, shift byte, one initial 16-bit
   sample per channel; byte 0x80 repeats the predictor and lowers the
   step index, 0x81 raises it by 8 (same channel), other bytes decode
   one sample (6 contribution bits + sign)
7. zlib/bzip2 stages (standard streams; raw-deflate fallback) + the
   masked chain with a ping-pong temp buffer
8. archive open: header search → table range checks (all arithmetic
   64-bit, overflow-free) → decrypt → sanity (>=90% of hash entries
   must be empty/deleted/in-range, else BAD_TABLE — catches wrong keys)
9. lookup (open-addressing, empty slot ends the probe, deleted slots
   fall through), file keys, sector decoder
10. public API: info/has/size/read, per-archive atomic stats,
    (listfile) enumeration, priority stack

## Format details that cost us time (recorded here so they stay fixed)

- **Stored sectored files have no sector offset table.** The table
  exists only when COMPRESS | IMPLODE | SECTOR_CRC is set; otherwise
  sectors sit back to back (tools/mpq.py `read_block` documents this).
- **Sector offset table marker conventions.** offs[0] doubles as the
  table-size marker and sector 0's start. Three layouts are
  documented/seen: `offs[0] == (nsect+1)*4` (tools/mpq.py), the
  StormLib-documented CRC-inclusive marker `== (nsect+1)*4 + nsect*4`
  (CRC table between the offsets and sector 0), and writers that add
  one extra entry delimiting the trailing CRC payload. The reader
  accepts all three; sector k always spans offs[k]..offs[k+1]. CRC
  contents are never verified.
- **csize >= fsize means stored.** A unit/sector at least as large as
  its uncompressed size is copied verbatim (with crypt padding
  truncated), exactly like Storm — this also makes incompressible
  "compressed" data decode correctly.
- **Files <= 3 bytes are never encrypted** (fsize > 3 guard).
- **ASCII-mode DCL literals** (ctype 1) have their code bits arrive
  MSB-first while the stream is LSB-first.
- **v3-size headers (0x44) share the v2 layout** through 0x2B; table
  counts are 32-bit through v3 — the 16-bit hi-count words at 0x2C
  only exist in v4.

## Threading

Opens/build-once are single-threaded concerns; after opening, ALL read
paths share no mutable state except the C11 atomic stats counters.
Concurrent reads on one archive and concurrent first-opens are safe
(8-thread tests under ASan and ThreadSanitizer, zero warnings).

## Memory

The archive file is mmap'd read-only (fopen/fread fallback), so GB
archives cost virtual, not physical, memory. Extracted buffers are
malloc'd, sized `fsize + 1`, always zero-terminated past the payload
(binary-safe and convenient for the listfile). Free with `free()`.

## API sketch

```c
d2r_mpq_stack *stack; d2r_mpq_stack_create(&stack);
d2r_mpq_stack_push(stack, "base.mpq");   /* lower priority  */
d2r_mpq_stack_push(stack, "patch_d2.mpq"); /* wins lookups */
uint8_t *data; uint64_t size;
d2r_mpq_stack_read(stack, "data\\global\\ui\\...dc6", &data, &size);
```

Errors: `D2R_MPQ_OK/ARG/IO/NO_HEADER/BAD_HEADER/TRUNCATED/BAD_TABLE/
NOT_FOUND/UNSUPPORTED/DECOMPRESS/NOMEM`; `d2r_mpq_errstr()` names them.
NOT_FOUND falls through the stack; every other error aborts the search.

## Verification (2026-10-08, worktree t3code-0a611284)

- `make build/mpq_test && ./build/mpq_test` — synthetic suite
  (writer in mpq_test.c, crypt validated against the published hash
  constants and byte-identical to tools/mpq.py encrypt_words): all pass
- `-fsanitize=address,undefined` + LeakSanitizer: clean
- `-fsanitize=thread`: 0 warnings
- `-Wall -Wextra -Werror` (repo CFLAGS): clean
- Real data, all 11 archives in priv/game/1.14d (1.14b ships extracted
  files, no MPQs): ~35k files extracted in-memory, **0 failures**,
  ~2.9 GB decoded. Codec counts: stored 296k sectors, PKWARE 108k,
  huffman 348k, ADPCM mono 169k, ADPCM stereo 199k, zlib 27. d2data.mpq
  full extract: 0.9-1.8 s warm. patch_d2.mpq found at header offset
  0x200 inside its padding.
- Byte-exact cross-check vs `tools/mpq.py extract`: 25/25 patch_d2
  sample, 30/30 d2data sample, `data\global\palette\act1\pal.dat`
  (768 bytes) identical.
- Python `build_test_mpq` fixtures consumed by the C reader: v1/v2/
  PE-embedded/zlib/encrypted/KEY_ADJUSTED all byte-exact (12/12).
- Consumer check: `d2r_view --mpq-dir priv/game/1.14d --menu` mounts
  the full 11-archive priority stack through this reader; the byte
  stream it hands to the DC6 decoder is byte-identical to
  tools/mpq.py (verified for gameselectscreenEXP.dc6 in both patch_d2
  and d2exp). The subsequent DC6 "rle overrun" lives in dc6.c — see
  PROPOSALS in the mpq-native fleet report.
