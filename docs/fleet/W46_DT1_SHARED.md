# W46 DT1 shared-graphics investigation — partial

The 76 empty v4.1 tiles remain unresolved. No shared-graphics mapping was
independently established and no replacement pixels were assigned. This lane
adds lossless declared-count metadata and corrects the unsupported claim that
pool exhaustion proves exporter deduplication. Existing decode behavior stays
unchanged. Tests establish this bounded result, not rendering completion.

## Evidence and corrected accounting

Private evidence: `build/w46-dt1_shared/20261008-085524-d16457ff/` contains
pre-change source/header/test/report copies, their SHA256 manifest, the verifier,
and bounded Ghidra evidence. The verified source/input closure and command logs
are in `build/w46-dt1_shared/verify-20261008-085846-dd79d606/`.

All six source files were frozen privately and hashed. Independently walking the
raw pointer table, pool offsets, RLE pairs and tile records found:

- 252 distinct tile pointers. The five nonlegacy files have consecutive
  44-byte records through EOF. Gargtrap has one 44-byte record followed by
  18 explicit 12-byte position/index records.
- All 4,266 block offsets are distinct within their files. Every payload has
  exactly 32 row terminators and every row stays within 32 pixels.
- The first payload starts immediately after its offset table. Every adjacent
  payload has a three-byte gap; the last payload to flags and flags to tile
  records also have three-byte gaps. There is no unaccounted region for an
  additional reference table under this measured layout.
- Interpreted tile counts sum to 6,291, leaving a deficit of 2,025 versus the
  4,266 pool entries. Simply merging identical 44-byte tile records still
  leaves a deficit in every nonlegacy file: barracks 1,080 vs 581; Catacombs
  508 vs 463; Cathedrl 1,748 vs 1,237; Court 1,883 vs 1,264; Outdoor1 765 vs
  703. Neither pointer aliasing nor identical-record dedup explains the pool.

The preserved sequential assignment yields **171 populated, 5 partial, 76
empty** tiles (zero tiles declare zero blocks). “Populated” only means available
count equals interpreted declared count; it does not validate assignment or
pixel placement. All five partial tiles return positive decoded-pixel counts.
Consequently the historical **176 decoded** includes five incomplete tiles:

- barracks: 17 populated / 1 partial / 16 empty; 1,125 declared / 581 available.
- gargtrap: 1 / 0 / 0; 18 / 18.
- Catacombs: 15 / 1 / 6; 623 / 463.
- Cathedrl: 50 / 1 / 14; 1,778 / 1,237.
- Court: 43 / 1 / 32; 1,922 / 1,264.
- Outdoor1: 45 / 1 / 8; 825 / 703.

The older DT1_V41.md example saying Cathedrl has 16 shared/lost tiles is
inconsistent with its own 51/65 count; 14 are empty and another is partial.
These findings do not establish corruption, exporter sharing, or a replacement
mapping. Existing invariants and coherent-looking images are not an independent
pixel oracle.

## Bounded native-loader check

Used the installed ghidra-analysis skill and existing analyzed/indexed
`/Game.exe-11e940`; no imports, project edits, boots, or broad exports. Ghidra's
executable SHA256 and current local file SHA256 both equal
`0680e266b1fbbc8e7815b0a7c4f67267de38fd9063fceeae2da0306389a52178`
(`priv/game/1.14b/PC/Game.exe`).

The tile-name reference at `006d6d40` leads to `004490d0`, then loader
`005ff930`, then `006095e0`. That parser's entry rejects major versions other
than 7 through a nonreturning error path. Therefore this inspected 1.14b load
path cannot supply v4.1 sharing semantics. This is static evidence about this
path, not a claim that every historical engine lacks support. Decompiled
content and tool metadata remain exclusively in the private build directory.

## Implementation

`d2r_dt1_tile.declared_block_count` preserves the file's count before the
existing v4.1 clamp; v7.6 sets it to its explicit block count. For parsed tiles,
`block_count < declared_block_count` exposes missing graphics. The decoder still
returns the number of pixel writes and does not pretend to recover missing
blocks. Header documentation explicitly distinguishes counts from correctness.
The misleading assertion of proven exporter sharing was removed, and the
v4.1 header-layout comment now includes the unknown dword at offset 0x0c.

This appends a member to a public C structure: consumers must rebuild together
with the header. Manually constructed tiles do not gain inferred declaration
metadata. No Makefile or caller policy was changed; root/build-audit owns
integration. No inherited edits in the owned source/header existed at the
initial snapshot; all other owners' changes were preserved.

## Verification and drift

Exact verification commands:

```
nice -n 10 python3 build/w46-dt1_shared/20261008-085524-d16457ff/verify.py
python3 tools/repo_guard.py tree
```

The Python verifier uses serial `nice -n 10` compilers, C11,
`-Wall -Wextra -Werror`; baseline GCC, current GCC, current Clang, and Clang
ASan+UBSan each run the authored test plus six frozen real v4.1 files and one
v7.6 blank.dt1 control. Exact expanded commands/stdout/stderr are retained in
`commands.json`. It fails if any of the six files is missing. The standalone
tracked C test explicitly prints `real: NOT RUN` without path arguments.

Actual output excerpts:

```
authored: populated/partial/exhausted/zero-declared and v7.6 PASS
runtime dt1: PASS
GCC/Clang/ASan+UBSan: PASS; baseline canvas/count drift=0; frozen source drift=0
EVIDENCE build/w46-dt1_shared/verify-20261008-085846-dd79d606
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Authored tests check every output byte, including a positive partial decode,
an exhausted nonzero declaration, a genuinely zero declaration, and an explicit
v7.6 block. The existing runtime DT1 test also passes unchanged, including its
legacy placement, truncation/garbling, and real-file cases.

All four runs agree on every reported count and canvas FNV. The six v4.1
canvas FNVs in order above are `23e80994`, `3ad14a52`, `427e73f5`, `c3de7154`,
`a3a89ea7`, `de0d53c6`; the v7.6 control is `765ba5c5`. These hashes are scoped
to this test's concatenated canvases, not the W45 fleet-hash algorithm.

Frozen current SHA256:

- dt1.c: `1ac99ebd6803d71a22c46ae84dae3435e1119ebb677ef41a7db7560bfb448a0f`
- dt1.h: `281eee1c2d70dccdce6e8ad89c502c06d9e98feb1a8913350dde97a167106f74`
- dt1_shared_test.c: `156bf1114bffdbfcfae8bd9a9a8661926cbcf84578f25d14b46a26e32da7325d`

The W45 test and report retain their original hashes. Its sealed files and
build directories were untouched; no W45/full-fleet rerun was performed. The
metadata edit necessarily changes current source hashes, but bounded canvas
hashes have zero drift versus the frozen prior source. Aggregate gates remain
exclusively with w45-build_audit.

## Handoff

STATUS: partial. Reviewable metadata/accounting change; **0 of 76 missing
tiles recovered**. Do not promote 171 populated tiles to pixel correctness.

PROPOSALS: W45 audit consumers can report declared/available counts separately;
DT1_V41.md should qualify the exporter-sharing hypothesis and correct Cathedrl
accounting. Root decides test registration; no other owner's files changed.

NEXT: obtain an independently attributable v4.1-capable historical loader or
exporter/reference mapping (or equivalent original-renderer evidence). The
inspected 1.14b path is not that oracle. Do not infer shared blocks from equal
metadata, similar geometry, or a desired decoded-tile count.
