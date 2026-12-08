# W47 DT1 oracle — bounded research, partial

**0/76 missing tiles recovered.** The local DLL-era candidate also requires
major 7 on the inspected tile-project load paths. Seven inspected local
reference implementations/snapshots provide no independent v4.1 mapping.
Production `runtime/src/dt1.c` and `runtime/include/d2r/dt1.h` are unchanged.
This closes a concrete historical candidate, not the v4.1 decoding gap.

## Local historical candidate eliminated

Read the ghidra-analysis skill and used its installed CLI/MCP service. Located
`priv/game/1.14b/PC-100x/D2CMP.dll`, SHA256
`08535bef41b29b1f2951dd66d670008a5e3ab727c99f676020bde4a937ac8765`.
The folder name is provenance, **not proof of the DLL's release version**.
Imported only this DLL; Ghidra returned `/D2CMP.dll-6ac794`. Waited for analysis,
code indexing, and string indexing to complete before relying on results.
An initial string query was rejected during indexing; the completed retry
supplied the evidence below. Ghidra executable SHA256 matches the frozen file.

The tile-project version assertion at `6fe30930` has two referencing functions:

- `6fe1fd60`, exported ordinal 10072: comparison at `6fe1fd66` requires the
  first input dword to equal 7 before relocating the project.
- `6fe1fe80`: comparison at `6fe1fe87` likewise requires 7; caller `6fe208f0`
  invokes it after reading the project file.

Both failing branches report the assertion and enter the nonreturning error
routine at `6fe21293`. Checked the entry instructions as well as decompilation.
These paths cannot serve as a v4.1 oracle. This is not an exhaustive claim
about all code in this DLL or every historical engine. No original-engine
execution, version-gate bypass, project annotation edits, or broad export.

An additional interpretation caution: these inspected major-7 functions treat
header dword +4 as **flags**, testing bits and changing them after loading.
Consequently the conventional name “4.1” should not by itself establish that
its second dword is a minor-version counter. This observation does not establish
the meaning of the v4 header or recover its mapping.

## Local reference screen

Frozen copies and SHA256s are in `build/w47-dt1-oracle/frozen/` and
`frozen-hashes.json`. The findings concern those local snapshots:

- `reference/opendiablo2-go/d2common/d2fileformats/d2dt1/dt1.go:69` rejects
  anything other than 7.6.
- `reference/riiablo/core/src/main/java/com/riiablo/map/DT1.java:92` requires
  7 and 6.
- `reference/prior-art/abyss/AbyssEngineOld/src/Abyss/DataTypes/DT1.cpp:27`
  requires 7.6.
- `reference/Diablerie/Assets/Scripts/Diablerie/Engine/IO/D2Formats/DT1.cs:280`
  requires 7.6.
- `reference/OpenD2/Engine/DT1.cpp:121` directly reads the modern count at
  byte 268 and header offset at 272; no v4 layout branch in this constructor.
- `reference/libd2/packages/formats/src/dt1.zig:190` records the signature,
  then uses the modern count offset 0x10c and 96-byte tile headers.
- `reference/scout/dt1-commit.json`, gravestench/dt1 snapshot
  `e413758e7628fde1d65ed2fab4c242ed79d15818`, explicitly classifies preliminary
  4.1 but rejects its body. Classification support is not decoding support.

These are source inspections, not claims that those projects were built or
executed here. No downloads, installs, asset sweep, or search of unrelated
private directories was needed.

## Why tiles are empty, and what remains unknown

The immediate cause is the provisional sequential cursor in `dt1.c:255`,
clamping at `dt1.c:298` and advancing at `dt1.c:335`. Interpreted declaration
counts exhaust the pool; later tiles get zero available blocks. W46's six-file
accounting remains **171 populated / 5 partial / 76 empty**, not pixel accuracy.
That aggregate is inherited W46 evidence, not a new six-file run.

Fresh bounded verification used only the frozen W46 **Catacombs** and
**gargtrap** samples:

- Catacombs has 463 pool entries versus 623 interpreted declarations. The
  first 15 tiles consume 444; tile index 15 gets 19 of 35; indices 16–21 get
  zero. Those six declare 144 blocks; the partial tile lacks another 16.
- Its 22 distinct 44-byte records end exactly at EOF. The offset table ends
  at the first payload; payloads, flags, and tile records have the measured
  three-byte gaps. There is no appended explicit-index array in this sample.
- Gargtrap has 18 pool entries, one declaration of 18, and 18 trailing
  position/index records explicitly covering indices 0–17. That different
  structure cannot justify inventing the absent Catacombs references.
- All 481 sampled payloads have 32 RLE row terminators and rows within 32
  pixels. This validates bounded payload structure, not block-to-tile mapping.

**Recoverability remains undetermined.** Exhaustion is an implementation result;
it does not show that the source pixels are lost, that sharing occurred, or that
record word 9 has the fully understood semantics assumed by the current parser.
No replacement indices, shared pixels, or guessed patches were assigned.

## Verification

Private evidence is entirely under `build/w47-dt1-oracle/`: frozen inputs,
`sample.json`, `commands.json`, `verify.log`, Ghidra project metadata, three
bounded decompilations, string/xref results, and two short entry listings.
No game bytes or decompiled code are in this report or other tracked files.

Run from the repository root:

```
python3 build/w47-dt1-oracle/verify.py
```

Actual output, with only the absolute asset-path prefix omitted here:

```
Catacombs: 463 pool / 623 interpreted declarations; tile 15 gets 19/35; tiles 16..21 empty
gargtrap: 18 pool / 18 declarations; 18 explicit indices cover 0..17
authored: populated/partial/exhausted/zero-declared and v7.6 PASS
Catacombs.dt1 tiles=22 populated=15 partial=1 empty=6 zero=0 positive_partial=1 declared=623 available=463 canvas_fnv=427e73f5
gargtrap.dt1 tiles=1 populated=1 partial=0 empty=0 zero=0 positive_partial=0 declared=18 available=18 canvas_fnv=3ad14a52
frozen input drift=0; bounded real samples=2; recovered tiles=0; pixel oracle=NOT ESTABLISHED
historical DLL: indexed/analyzed; Ghidra SHA256 matches frozen file; both major-7 gates confirmed
```

The script compiles the frozen existing W46 test with one `nice -n 10 gcc`,
C11 and `-Wall -Wextra -Werror`, then runs its authored cases and two real files.
It requires both assets, checks every frozen input against its live path, and
checks retained Ghidra metadata/gate evidence. The two canvas hashes equal
W46's results; this is preservation evidence, not an independent pixel oracle.
No Clang/sanitizer rerun or whole-project acceptance is claimed for this
research-only change. An initial private verifier assertion used incorrect
hand arithmetic for the Catacombs prefix; corrected to the measured 444/19
before the passing run.

Production hashes remain W46's:

- dt1.c: `1ac99ebd6803d71a22c46ae84dae3435e1119ebb677ef41a7db7560bfb448a0f`
- dt1.h: `281eee1c2d70dccdce6e8ad89c502c06d9e98feb1a8913350dde97a167106f74`

## Handoff

STATUS: partial; bounded investigation complete, independent v4 mapping absent.
PROPOSALS: correct the older `DT1_V41.md` claim of proven exporter sharing and
its Cathedrl accounting; retain the W46 qualification in production. Do not
promote populated or positive-decode tiles to validated rendering.
NEXT: obtain a provenance-backed preliminary-format exporter/loader whose
actual entry accepts major 4, or an original render plus tile identity for one
Catacombs late tile. Reject major-7-only candidates before investing in a
renderer harness. The current DLL and inspected modern references are not that
oracle; another sequential or metadata-dedup heuristic would not close the gap.

Additional focused check executed:

```
python3 tools/repo_guard.py tree
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```
