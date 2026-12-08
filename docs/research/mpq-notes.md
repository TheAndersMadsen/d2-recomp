# MPQ extraction notes (clean-room `tools/mpq.py`)

Date: 2026-10-07. Tool: `tools/mpq.py` (stdlib-only MPQ v1/v2 reader +
writer + BNUpdate patch-file parser + CLI), tests: `tools/test_mpq.py`
(all pass — synthetic vectors only, no Blizzard bytes). Assembler:
`tools/intake.py` assembles a candidate LoD tree from the 1.14b
installers + 1.14d patchers. Full patch payloads are supported; delta
decoding remains unfinished. `INTAKE_REPORT.json` records every target's
origin, output hash, skipped delta, missing payload and uncertainty. Exit 2
means the candidate is incomplete. Reference use: format understanding only —
`reference/opendiablo2-go` (GPL) and
`reference/OpenD2/Libraries/pkware/explode.c` (public pklib algorithm) were
read to *verify* the spec; all code written from the public format docs.

## MPQ format facts that mattered

- **Header locations**: `.mpq` files: header at 0x200 or 0; PE-embedded
  archives (patchers): found by scanning `MPQ\x1a` + plausibility checks.
  The 1.14b `Installer Tome.mpq` has its header at offset 0 (v2 header,
  `header_size=0x2C`); the 1.14d patchers embed one at 0x29000 (v1,
  `header_size=0x20`).
- **Header field offsets** (confirmed against the go reference struct and
  empirically): `hash_table_pos@0x10`, `block_table_pos@0x14`,
  `hash_table_size@0x18`, `block_table_size@0x1C` (v1 header ends at
  0x20). v2 hi-words: `hash_pos_hi@0x20`, `block_pos_hi@0x22` (u16 each),
  `hi_block_table_pos64@0x24` — summing exactly to the v2
  `header_size` 0x2C.
- **Crypt** (seed 0x00100001 table, 0x500 entries): standard. Table keys:
  `HashString("(hash table)", 3)` = 0xC3AF3770,
  `HashString("(block table)", 3)` = 0xEC83B3A3 (empirically validated —
  wrong keys fail the `offs[0]==table_size` check).
- **File key**: `HashString(basename, 3)`; when `KEY_ADJUSTED/FIX_KEY`
  (0x00020000): `key = (key + block_offset) ^ file_size`. Sector offset
  table decrypts with `key-1`, sector *i* data with `key+i`. Encryption
  processes complete little-endian dwords only; a final 1–3 bytes in a
  stored sector, compressed sector or single unit remain plain. Padding
  an incomplete dword before decrypting corrupts those bytes.
- **Sector CRC layout**: `SECTOR_CRC` adds one offset to the usual
  `num_sectors + 1` table, making `num_sectors + 2` entries. The last
  two offsets delimit trailing checksum data. The Python reader checks
  all offsets are ordered and within the stored block, extracts data
  sectors, and leaves checksum verification unsupported. An empty CRC
  payload is accepted; a missing extra offset or invalid bounds is rejected.
  The synthetic fixtures use Adler-32 values of stored sectors before
  encryption, as in [StormLib's sector writer](https://github.com/ladislav-zezula/StormLib/blob/44ebfbfc109d76e2a85bbd5d8b0c949df7e65c6f/src/SFileAddFile.cpp#L231).
- **Flags seen in the wild**:
  - 1.14b tome program files = `EXISTS|SINGLE_UNIT|COMPRESS` (zlib,
    mask `0x02`), installer media = `EXISTS|SINGLE_UNIT` stored.
  - tome data MPQs (`Common\*.mpq`) = `EXISTS|SINGLE_UNIT` stored,
    csize == fsize (up to 441 MB; single-unit path must not assume
    sector tables).
  - 1.14d patch files = `EXISTS|ENCRYPTED|KEY_ADJUSTED|COMPRESS`
    (0x80030200) with per-sector mask `0x08` (PKWARE DCL implode).
- **Compression masks** (StormLib convention): `0x00` stored, `0x02`
  zlib, `0x08` PKWARE DCL, `0x10` bzip2; `0x01` huffman / `0x20` sparse /
  `0x40|0x80` adpcm → NotImplementedError in Python. Huffman/ADPCM
  combinations appear in game WAV members; the native reader covers
  those codecs separately.
- **PKWARE DCL implode gotchas**:
  1. The 8-bit table lookups (`LengthCodes[bit_buff & 0xFF]`,
     `DistPosCodes[bit_buff & 0xFF]`) are **peeks**, not consumptions.
     Only `LenBits[code]` / `DistBits[pos]` pattern bits are consumed.
     Getting this wrong still self-round-trips if your test *writer*
     makes the same mistake — differential-test against a reference
     decoder.
  2. The match flag bit is consumed separately in *both* branches.
  3. The decoder's 16-bit window zero-pads peeks past EOF, and the work
     buffer is zero-filled — a match reaching before stream start reads
     zeros (Blizzard streams really do this; don't error out).
  4. Sectors may end without a clean `0x305` end marker; Blizzard
     encoders also omit the end-of-stream code entirely and rely on the
     output-size bound — `explode(data, expected_size)` zero-fills an
     exhausted bit buffer (literal 0x00) up to the expected size.
- **Special files**: `(listfile)` / `(attributes)` / `(signature)` exist
  even when unnamed. `(signature)`/`(attributes)` store their sector
  offset table *unencrypted* — the reader falls back to a clear table
  when decryption fails. The 1.14b `patch_d2.mpq` has **no listfile at
  all** (209 unnamed blocks): names are recovered by hash-probing
  candidate paths (`find_hash` works without a listfile).

## Python reader corrections and validation (2026-10-07)

Native-reader acceptance exposed two Python extraction discrepancies:
encrypted unit tails were zero-padded and decrypted as an extra dword,
and CRC-flagged files were parsed without their extra offset. The old
tail behavior changed 403 bytes in the 418,240-byte d2char listfile.
The single-unit test writer also encrypted a padded final dword, which
allowed its round-trip tests to hide the error. Both reader and writer
now preserve the incomplete word's plain bytes.

`python3 tools/test_mpq.py` passes independent synthetic encrypted
archives for all three tail lengths: stored single units, stored sectors,
zlib single units, and mixed compressed/stored sectors. Their archive
builder, crypt table and encryption implementation are separate from the
production helpers. Tests also cover plain/encrypted CRC tables, a
single-sector CRC table, an empty CRC payload, and rejection of truncated,
decreasing and out-of-block offsets. `python3 tools/test_intake.py` passes
12 tests. These tracked fixtures contain no game bytes.

The private acceptance harness under ignored `build/codex-mpq-finish/`
uses a corrected complete-word/CRC-table extraction path and independent
codec implementations. Native output matched all 11 listfiles, one DCL
COF and two Huffman/ADPCM WAVs (14 complete files). Four DCL listfiles
were separately decoded with the zlib 1.3.1 `blast` implementation,
including the d2char member that exposed the damaged Python tails. These
comparisons establish the sampled native results; Python's unsupported
WAV codecs and the broader candidate install remain outside that claim.

## BNUpdate patch-payload wrapper (24 bytes, both 1.14d patchers)

Every program file inside a 1.14d patch MPQ is wrapped (`mpq.
parse_patch_header`):

```
+0x00  u16  0x0018              wrapper size = 24 (also the magic)
+0x02  u16  version:flags       low byte = format version (0x04);
                                high byte bit8 (0x0100): 1 = full file,
                                0 = delta against a source file
+0x04  u32  src_crc32           CRC32 of the source file the delta
                                applies to (0 for full files)
+0x08  u32  src_size            size of that source file (0 for full)
+0x0C  u32  result_size         size of the OUTPUT file; equals
                                len(payload) for full files
+0x10  u64  filetime            Windows FILETIME of the source file
+0x18  ...  payload
```

`patch.txt` and `BNUpdate.exe` are stored unwrapped. BNUpdate.exe itself
is patcher infrastructure, not a patched file.

## 1.14d Game.exe: shipped as a FULL file, not a delta

`Game.exe` appears in both patch.lst files and is a **full** payload in
both: classic 3,614,696 B, LoD 3,618,792 B (LoD wins). No delta chain,
no BSDIFF40/PTCH/COPY involved for it. binkw32.dll does have a chain
(delta 263,168 → 200,704 from the 1.00-era file, then full 206,824).

## BNUpdate delta payload format (decoded 2026-10-15)

Envelope (`mpq.split_bsdelta`): `u32 len_ctrl`, `u32 len_diff`, then the
two program streams; payload length is exactly
`8 + len_ctrl + len_diff` in every observed entry. Full semantics now
implemented in `mpq.bsdelta_apply` (recovered from BNUpdate.exe 2.72's
apply code: wrapper/CRC at `0x4072d0`, interpreter 1 at `0x407570`,
interpreter 2 at `0x407730`) and validated byte-exact across all
181 CRC-identified 1.14d delta steps — see
[fleet/PROVENANCE_114D_G2.md](../fleet/PROVENANCE_114D_G2.md). Summary:

* the source is first differentiated into T (`T16[i] -= T16[i-2]`,
  16-bit words, backward, over `result_size` bytes);
* interpreter 1 (control stream): u16 LE token `flags<<14 | size` —
  `0x0000` literal (ctrl bytes, `spos += size`), `0x4000` copy from the
  raw source at the shared cursor, `0x8000` chained 16-bit running add
  over T (`acc = out16[-2] + T16[spos+k]`), `0xC000` zero-fill; copies
  and adds take a signed seek varint first (width by the top bits of
  the first byte: 1/2/3/4 bytes = 7/14/21/29-bit values, sign at bit
  6/13/20/28);
* interpreter 2 (diff stream, only when present): UNSIGNED varints —
  `while (v) { acc += v; off = uvarint; out16[off] += acc;
  while ((s = uvarint)) { off += s; out16[off] += acc; } }`.

The old partial read (below) was wrong only in the gaps: the `40 xx`
bytes are the u16 token's flag|length-high byte, the "2-byte trailer"
is interpreter 2's zero terminator, and the "undecoded operand
encoding" is the two varint readers above.

Historical first decoding (2026-10-07, superseded but kept for the
record), from a verified (source, result) pair (LoD
`data\global\excel\ElemTypes.txt`: source 182 B crc 0x00bb212a in
d2data.mpq → result 195 B; ctrl = 18 B, diff = 0 — the result equals the
1.14b patch_d2.mpq copy byte-for-byte). Structure of that real ctrl
stream, shown with synthetic content of the same shape (18 bytes, one
13-byte literal appended after a whole-source copy):

```
[B6]       u8  copy_len = 182  -> copy the entire 182-byte source
40 00      op40(0)             -> source-cursor skip (no-op here)
[0d 00]    u16 lit_len = 13    -> append 13 literal bytes (one new row)
[checksum] 2-byte trailer     -> checksum, undecoded
```

i.e. the control stream interleaves
`u8 copy_len` (copy N bytes from the source at the source cursor),
`40 u8 arg` (source-cursor skip, arg=0 = no-op),
`u16 lit_len + literal bytes` (insert into the output),
followed by a 2-byte trailer (checksum, undecoded). A second `diff`
stream with a yet-undecoded operand encoding appears in larger deltas
(u32 len, then len bytes; contents correlated with the `40 xx` operands).
The full bytecode was **not** decoded — see `build/intake_probe*.py` for
the analysis harnesses. (2026-10-15: all of the above gaps are now
closed — see the spec at the top of this section; the "copy_len +
op40" reading was really one u16 token, and no checksum participates
in the apply path.)

### Evidence and remaining uncertainty

Deltas are chain steps for OLDER versions ("upgrades 1.00 or later").
Earlier probes measured the following. These observations suggest that
some older-version deltas converge on retained 1.14b data; they do not prove
all resulting bytes:

- **107 / 107** delta steps with an identified source AND a 1.14b
  patch_d2 copy satisfy `len(patch_d2 copy) == result_size`.
- The ElemTypes pair decodes byte-exactly to the patch_d2 content.
- **0** of 227 MPQ-target delta steps have a source matching a 1.14b
  patch_d2 copy; 222 steps
  chain from the 1.00-era base MPQs (d2data 135, d2exp 87), 5 from
  versions absent from the probed source set. Full payloads were found for
  Game.exe, binkw32, ijl11, SmackW32, SystemSurvey, BlizzardError and some
  data assets. This does not establish that every 1.14d change is a full
  payload. Retained delta-terminal content stays unverified until the delta
  decoder or an independent byte comparison establishes its result.

## patch.lst grammar (drives `tools/intake.py`)

```
data\...;FLAT;0x0     MPQ target  -> rebuilt patch_d2.mpq
file.exe;FLAT         loose target -> install dir   (2 fields, no flags)
*                     terminator (NUL line follows; ignore both)
```

Lines apply in file order; intake applies classic first, LoD second —
later wins (LoD patch wins on conflict). `FLAT` names the wrapped
payload inside the same patch MPQ. The shipped classic patch.lst is
corrupted in the source archive at three lines (byte-overlaps from the
repack): L132 (`AIRAMEDc;0HS.dcc` — 4 fields), L523 (two lines merged),
L652 (empty flat). Two more reference flats missing from the archive
(L262 `AIS1DNUBOW.d.dcc`, L393 `DZLALITc`, L735 `difficultylevels.bin`
not in the classic MPQ). These are logged as problems in the report and
cause an incomplete exit status. Available base content can be retained
for inspection; equivalence to an actual BNUpdate run is unverified.

Other patch control files: `prepatch.lst` (`extract BNUpdate.exe`,
`extract Patch.txt`, `execute BNUpdate.exe`), `delete.lst` (old-style
DLLs to remove: Bnclient/D2Client/... — intake never creates them, but does
not prune existing destination files), `revert.lst` (~11.8k `path;path` lines = the full
data universe; used to name the listfile-less 1.14b patch_d2.mpq),
`hdfiles.lst`, `patch.cmd` (drives the version check:
`FileVersionLessThan "$(InstallPath)\Game.exe" 1.14.3.71`).

## Earlier candidate assembly (2026-10-07)

The earlier author reported this candidate from
`python3 tools/intake.py <pack_dir> priv/game/1.14d`, 28 s, ~2.0 GB.
These sizes describe extracted outputs; they do not certify the patched
tree's byte accuracy. New runs produce the uncertainty report:

| file | bytes | source |
|---|---|---|
| d2char/d2data/d2music/d2sfx/d2speech/d2video.mpq | 263,369,609 / 267,642,202 / 348,433,635 / 48,927,301 / 163,021,838 / 441,697,807 | classic tome `Common\*` |
| d2exp/d2xmusic/d2xtalk/d2xvideo.mpq | 250,156,780 / 54,691,647 / 60,278,192 / 110,685,575 | LoD tome `Common\*` |
| patch_d2.mpq (REBUILT) | 24,695,068 | 209 named 1.14b members carried over + 1,222 patch.lst finals (1,013 new in 1.14d) |
| Game.exe (1.14d) | 3,618,792 | LoD patch full payload (classic full overridden) |
| binkw32.dll 206,824 / ijl11.dll 186,344 / SmackW32.dll 101,352 / SystemSurvey.exe 2,075,112 / BlizzardError.exe 735,720 | | patch full payloads |
| Diablo II.exe 42,984 / D2.LNG 1,536 | | LoD tome `PC\*` (unpatched in 1.14d) |
| BNUpdate.exe 243,688 / Patch.txt 90,627 | | patch prepatch.lst extracts |
| Files/Win32/Uninstall/* | | LoD tome |

patch.lst resolution totals: 1,228 targets; 1,132 full steps won;
228 delta steps skipped (222 sources identified in 1.00-era MPQs,
6 without); 167 delta-terminal targets keep 1.14b content; 0
unresolved. The retained targets were not delta-decoded. `MANIFEST.txt`
contains `path<TAB>size<TAB>sha256`; `INTAKE_REPORT.json` supplements it
with per-target provenance, complete step histories and problems.

## 1.14d Game.exe verification (real outputs)

- starts with `MZ`; `tools/recomp/pe.py inspect`: machine i386,
  5 sections, timestamp **0x574DDFBC = 2016-05-31 19:02:20 UTC**,
  imports binkw32/smackw32/ijl11 + WINTRUST (BNUpdate-era monolith).
- VS_FIXEDFILEINFO: `FileVersionMS/LS 0x0001000E 0x00030047` →
  **FileVersion 1.14.3.71** (patch.cmd demands exactly this).
- Corrected SHA-256:
  `631066c1649c4ea9ffe48bf97e24c00bca1f7a6759c21150f1a79982589adaaf`.
- Earlier root integration compared `priv/game/1.14d/Game.exe` against
  the LoD patch's parsed full payload using the same Python MPQ reader
  as intake: all 3,618,792 bytes matched, with the SHA-256 above. That
  established extraction/assembly consistency, not independent byte
  accuracy. Root then independently extracted the full wrapped member with
  the native C reader and compared it against the corrected Python reader:
  all 3,618,792 payload bytes matched. The previous candidate executable
  differed at 973 bytes. Its private backup is retained under ignored
  `build/root-intake-native/`; the candidate executable and its manifest
  entry now contain the corrected payload and hash above. Other assembled
  patch members from the old reader require fresh comparison or rebuilding.
- `data\global\palette\act1\pal.dat` extracted from d2data.mpq:
  768 bytes, sha256 `92faf0d06039faaf156480893d55f064355b900faadd1e0f7fdda
  d569849c17c`.

## CLI usage

```sh
python3 tools/mpq.py info  "<mpq|exe>"
python3 tools/mpq.py list  "<mpq>"
python3 tools/mpq.py extract "<mpq>" "Game.exe" out.exe   # or "block N"
python3 tools/mpq.py extract-subset "<mpq>" --match '\.exe$' --out dir \
        --max-bytes 10000000 [--total-bytes 6000000000]
python3 tools/mpq.py scan-pe "<exe>"    # offsets of embedded MPQ headers
python3 tools/intake.py <pack_dir> <dest_dir>
python3 tools/test_mpq.py
python3 tools/test_intake.py
```

## Quirks encountered

- v2 header in the wild (tome) with all hi-words zero.
- `KEY_ADJUSTED` set on *every* patch file, meaningful only with
  `ENCRYPTED`; the flag combo `IMPLODE|COMPRESS` was initially
  misread — the real combo was `ENCRYPTED|COMPRESS`.
- The 1.14b tome's `Common\patch_d2.mpq` is byte-identical in the
  classic and LoD installers (books.txt crc 0x20da6838 in both).
- The LoD tome stores `PC\Game.exe` 3,590,120 B (the 1.14b monolith) —
  useful as a reference base, superseded by the 1.14d patch payload.
- patch.lst loose-file lines have TWO fields (`Game.exe;Game.exe`),
  MPQ lines have three (`target;flat;0x0`) — a parser requiring flags
  on every line misclassifies the six loose program files.
- `patch.txt`/`BNUpdate.exe` are the only unwrapped patch members.
- Old intakes wrote 8 MiB/4 MiB placeholder data MPQs and 0-byte loose
  files (interrupted runs). Use a fresh destination below ignored `priv/`
  or `build/` and inspect the report. Existing unrelated destination files
  are not removed. Exit 0 means the recorded chains were assembled without
  detected uncertainties; it does not certify a playable install.
