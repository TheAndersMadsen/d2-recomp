# D2S — Diablo II character save, version 96

Scope of this note: the save format subset that `runtime/src/d2s.c`
(`d2r_d2s_*`) reads and writes, cross-checked against public format
references and pinned by synthetic tests. Version 96 covers the 1.10–1.14d
era; other versions are rejected (`D2R_D2S_ERR_VERSION`).

Public references used (facts only, no game bytes):

- krisives/d2s-format (header offsets, bit layout, checksum)
- dschu012/d2s (v96 item record field order, quality payloads)

Everything below is verified by `runtime/src/d2s_test.c` (synthetic data
only); commands are in *Verification* at the bottom.

## File layout

Byte-addressed header (765 bytes), then bit-packed sections LSB-first.

| Offset | Size | Content                                            |
|-------:|-----:|----------------------------------------------------|
| 0x000  | 4    | magic `0xAA55AA55` (LE)                            |
| 0x004  | 4    | version = 96 (LE)                                  |
| 0x008  | 4    | file size in bytes (LE), must equal the real length |
| 0x00C  | 4    | checksum (LE), see below                           |
| 0x010  | 4    | active weapon                                      |
| 0x014  | 16   | character name, NUL-padded                         |
| 0x024  | 1    | status (bit2 hardcore, bit3 died, bit5 expansion)  |
| 0x025  | 1    | progression                                        |
| 0x028  | 1    | class (0 Amazon … 6 Assassin)                      |
| 0x02B  | 1    | level                                              |
| 0x030  | 4    | `time()` at last save                              |
| 0x038  | 64   | hotkeys                                            |
| 0x078  | 16   | left/right + swap-left/swap-right skill bindings   |
| 0x088  | 32   | menu appearance                                    |
| 0x0A8  | 3    | per-difficulty: bits0–2 act, bit7 active           |
| 0x0AB  | 4    | map id                                             |
| 0x0B1  | 2    | merc dead / 0x0B3 merc id ("seed") / 0x0B7 name id |
| 0x0B9  | 2    | merc type / 0x0BB merc experience                  |
| 0x14F  | 10+288 | quests: `"Woo!"` + u32 6 + u16 298, 3×96 bytes   |
| 0x279  | 8+72 | waypoints: `"WS"` + u32 1 + u16 80, 3×24 bytes     |
| 0x2C9  | 1    | waypoint trailer byte (0x01 in stock saves)        |
| 0x2CA  | 2+49 | NPC record: `"w4"` + 49 bytes                      |
| 0x2FD  | …    | body, see below                                    |

Fields we do not interpret (unknown bytes, padding, trailer) are preserved
verbatim so a parse→save cycle is byte-exact.

## Checksum

```
sum = 0
for i in 0..len-1:
    b = buf[i], but 0 for i in 0x0C..0x0F
    sum = rotl32(sum, 1) + b
```

Stored little-endian at 0x0C. `d2r_d2s_verify()` refuses a file whose
stored checksum, magic, version or size field is wrong;
`d2r_d2s_fix_checksum()` recomputes and stores it.

## Body sections (bit stream, LSB-first)

- `"gf"` character stats: 9-bit stat id, then the value in that stat's
  `CSvBits` (signed if `CSvSigned`), until id `0x1FF`; pad to a byte
  boundary (padding preserved).
- `"if"` skills: 30 raw bytes.
- `"JM"` item list: u16 top-level count, then that many item records; each
  socketed item (`sockets_filled > 0`) is immediately followed by that many
  child records.
- `"JM"` corpse list: u16 corpse count (we support 0 or 1), per corpse
  12 raw bytes + its own `"JM"` item list.
- Expansion only (status bit5): `"jf"` + merc item list (only when the merc
  id at 0x0B3 is nonzero), then `"kf"` + 1 flag byte; flag 1 is followed by
  one golem item record (plus its socketed children).

### Item record

16-bit `"JM"`, then packed bits: flags (identified 20, socketed 27, ear 32,
starter 33, simple 37, ethereal 38, personalized 40, runeword 42; bit
numbers count from the J at 0), version (10 bits, 101 in current saves),
location (3), equip slot (4), x (4), y (4), store page (3). Ear items
replace the item code with class (3), level (7) and a 7-bit-char
NUL-terminated name, and are always simple (compact). Otherwise: 4-char
code (8 bits each, space-padded); quest items carry a difficulty field
(stat 356 `Save Bits`); socket count (3 bits, or 1 bit for simple/quest
items). Extended records (simple bit clear) continue: uid (32), item level
(7), quality (4), optional picture (1+3) and class-specific automagic
(1+11), then the quality payload:

| Quality | Payload                                  |
|---------|------------------------------------------|
| 1 low   | 3-bit id                                 |
| 2 normal| –                                        |
| 3 superior | 3-bit id                              |
| 4 magic | 11-bit prefix + 11-bit suffix            |
| 5 set   | 12-bit id                                |
| 6/8/9 rare/craft/tempered | 8+8-bit names, then 6 slots of [present bit + 11-bit affix] |
| 7 unique | 12-bit id                               |

Then runeword id (12) + unknown (4) when flagged, personalized 7-bit name,
tome field (5 bits, tome codes only), timestamp bit (1), defense (stat 31
`Save Bits`, armor), max durability then current durability (stats 73/72,
weapons and armor; current only when max > 0), quantity (9 bits,
stackable), total sockets (4 bits, socketed), set-list mask (5 bits, set
quality), and property lists: main list, one per set mask bit, runeword
list. Each list is 9-bit property id, then for each chained stat
[id .. id+n−1] a `Save Param Bits` parameter followed by a `Save Bits`
value, terminated by id `0x1FF`; pad to byte boundary. Chained groups:
17/48/50/52 chain 2 stats, 54/57 chain 3.

## Widths come from ItemStatCost.txt, never hardcoded

`d2r_d2s_schema_from_isc()` parses the tab-separated table (`ID`,
`CSvBits`, `CSvSigned`, `ValShift`, `Save Bits`, `Save Add`,
`Save Param Bits`) and `d2r_d2s_schema_find()` answers width queries.
Values are stored and reported RAW (as saved); `Save Add` / `ValShift` are
exposed for interpreters but never applied by the parser, which is what
makes round trips byte-exact. Item traits (armor/weapon/stackable/tome/
quest) come from the caller via `d2r_d2s_item_db` (Armor.txt/Weapons.txt/
Misc.txt/ItemTypes knowledge stays outside this module).

## API guarantees (runtime/include/d2r/d2s.h)

- **Bounds-checked everywhere**: truncation, a bad tag, a stat id missing
  from the schema, or a cap overflow (`D2R_D2S_MAX_ITEMS` 8192,
  `D2R_D2S_MAX_MODS` 256, `D2R_D2S_MAX_STATS` 512) is an error code from
  `d2r_d2s_err`, never out-of-bounds memory.
- **strict vs lenient parse**: strict mode additionally rejects wrong
  magic/version/size/checksum, a missing `"w4"` tag and trailing bytes;
  lenient mode (oracle for damaged saves) surfaces header problems through
  `doc->hdr` and still parses the body. A failed parse always leaves
  `*doc` freeable with `d2r_d2s_free()`, and that output may be partially
  populated (owned partial allocations): gate on the return code and free
  the result — never consume a failed parse as an accepted save
  ([SAVE_BOUNDARY_RESULTS.md](../fleet/SAVE_BOUNDARY_RESULTS.md)).
- **Opt-in item-code coverage**: `d2r_d2s_parse_ex` adds an unsigned
  `flags` argument after `strict`. Set `D2R_D2S_PARSE_REJECT_UNKNOWN_ITEMS`
  to require the database callback to return 1 for every non-ear code,
  including compact items and socket children in main, corpse, mercenary,
  and golem containers. Rejection returns `D2R_D2S_ERR_UNKNOWN_ITEM` before
  reading code-dependent fields. A missing database or callback cannot
  recognize a non-ear code; empty lists and ears require no lookup. The
  policy is independent of header strictness. Unknown flags return
  `D2R_D2S_ERR_ARG`. Free a partial result with `d2r_d2s_free()` on failure.
  Existing `d2r_d2s_parse` and `parse_ex` with flags=0 retain the original
  fallback, even in strict mode. The database struct/callback ABI and
  existing error numbers are unchanged. Recognition depends on the caller's
  database; this does not prove complete real-save compatibility.
- **Byte-exact round trip**: unknown bits, alignment padding and the item
  code padding bytes are preserved; `measure == save length`; the writer
  leaves the checksum field to `d2r_d2s_fix_checksum()`.
- **Capacity**: `d2r_d2s_save()` fails with `D2R_D2S_ERR_TRUNCATED` and
  writes nothing when the buffer is even one byte short.

## Verification

Wave20 adds 86 authored checks for the policy: known full-document round
trip and traits, unknown compact/extended items and every container/socket
path in both header modes, legacy/default equivalence, missing db/callback,
ear-only and empty documents, invalid flags, and partial-result cleanup.
The original 113 checks and smoke `back = {0}` initialization are preserved.
GCC and Clang each passed 199 save checks (plain and ASan/UBSan), plus the
frozen w17 itemdb's 119 unit and 139 integration checks (plain and sanitized).
No real user save was written or tested; the full parser's 765-byte minimum
(`D2R_D2S_HEADER_SIZE`) is unchanged, and the 335-byte initial-save format
remains unsupported by the full parser: below 765 bytes
`d2r_d2s_parse`/`d2r_d2s_parse_ex`/`d2r_d2s_verify` return
`D2R_D2S_ERR_ARG` (`runtime/src/d2s.c`), so no full save or reload of such
files is claimed. The completed read-only inspector
`d2r_d2s_initial_inspect` (`runtime/src/d2s_initial.c`,
[D2S_INITIAL.md](D2S_INITIAL.md)) separately verifies the 335-byte
base-header envelope (magic, version 96, declared size, checksum) and
classifies length (`D2R_D2S_INITIAL_INCOMPLETE` at exactly 335 bytes,
`D2R_D2S_INITIAL_BODY_UNCHECKED` at 765+ without validating the body), but
a successful inspection is envelope/header evidence only — never
full-save acceptance or reloadability. The inspector allocates nothing and
zeroes `out` on any error; by contrast a failed full parse leaves `*doc`
freeable with `d2r_d2s_free()` and possibly partially populated, so gate
on the result and always free it.

Focused reproduction with unique frozen sources (one nice10 compiler at a
time; no shared build targets):

```sh
r=$(mktemp -d build/w20-save-strict/recheck-XXXXXX)
mkdir -p "$r/include/d2r"
cp runtime/src/d2s.c runtime/src/d2s_test.c "$r/"
cp runtime/include/d2r/d2s.h "$r/include/d2r/"
for cc in gcc clang; do
  nice -n 10 "$cc" -std=c11 -Wall -Wextra -Werror -O1 -g \
    -fno-omit-frame-pointer -fsanitize=address,undefined \
    -I "$r/include" "$r/d2s.c" "$r/d2s_test.c" -o "$r/test-$cc"
  ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1 "$r/test-$cc"
done
# Each: d2s_test: 199 checks, 0 failures
```

Historical shared-target commands (aggregate owner only):

```sh
make build/d2s_test && ./build/d2s_test
make CC=clang -B build/d2s_test && ./build/d2s_test
# -> d2s_test: 199 checks, 0 failures (gcc and clang)

# real-schema smoke (user's own ItemStatCost.txt; output dir is private):
./build/d2s_test --smoke OUTDIR ItemStatCost.txt
# -> smoke: ... 1256 bytes ... round trip identical / d2s smoke: 7 checks, 0 failures
```

The 199 checks include: checksum known-answer + field-ignored property,
schema parsing, a full-document round trip across all item qualities and
lists, strict/lenient corruption handling, checksum repair, every-truncation
sweeps in both modes, a 4000-iteration bit-flip fuzz, the mod-list cap
(256 passes, 257 → `D2R_D2S_ERR_LIMIT`), writer capacity/argument bounds
(mutation-checked), and writer structure validation. ASan+UBSan clean with
`detect_leaks=1` on both compilers.

Note on the `FILE.d2s ISC.txt` digest mode: it parses deliberately **without
an item db** (diagnostic for foreign saves). A save whose items carry
armor/weapon/quest optional fields therefore stops with
`DIGEST-ERR stat id not in ItemStatCost schema` once the bit stream shifts —
that is the documented limit of the db-less parse, not corruption. Full
fidelity needs a db-backed caller (as the tests use) or the `--smoke` path.

Out of scope / honest limits: only version 96; only 0 or 1 corpse; no
read-side interpretation of stat semantics (raw values only); ear names
longer than 15 chars are rejected as `D2R_D2S_ERR_LIMIT`. This module makes
no claims about what the game accepts beyond these files loading — that
requires executed boot evidence (boot-lead's lane).
