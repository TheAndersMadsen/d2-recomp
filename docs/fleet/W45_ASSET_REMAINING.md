# Wave 45 — historical asset failures reconciled

Lane: `w45-asset_remaining`. Baseline HEAD
`1e0de941da75b57d03be87720b611b05223a385f`. Production sources read-only;
inherited dirty edits preserved. This is a bounded decoder investigation,
not a full-project or rendering-completion claim.

## Result and classification

The **7 decoder-suspect + 2 unresolved** cases in ASSET_SWEEP_FULL.md
are historical failures. Current frozen production sources accept all nine.
Later wave-44 reports DT1_V41.md and PAL_DS1_VARIANTS.md describe the fixes
already present at this HEAD. Do not count these as nine newly fixed bugs.

Fresh results from the exact sweep-record hashes:

- `loading/Pal.PL2`: OK, 442,916 bytes. Classic 12-color layout support
  removes the old 443,175-byte minimum failure. Independent Python slicing
  and C accessor hashes agree for all 12 complete text-shift tables;
  the absent 13th table returns NULL. A modern corpus control agrees for
  all 13 tables. This corroborates byte layout, not visual fidelity.
- `barracks.dt1`: OK, **18/34** tiles decoded.
- `gargtrap.dt1`: OK, **1/1** tile decoded.
- `Catacombs.dt1`: OK, **16/22** tiles decoded.
- `Cathedrl.dt1`: OK, **51/65** tiles decoded.
- `Court.dt1`: OK, **44/76** tiles decoded.
- `Outdoor1.dt1`: OK, **46/54** tiles decoded.
- `trees.ds1`: OK, v12, 37x9, zero objects/NPCs, one reference file.
- `xtransition.ds1`: OK, v18, 12x20, zero objects/NPCs, one reference file.

DT1's six files total **176/252 decoded, 76 undecoded**. The original
failures came from applying the v7.6 header to v4.1. Current parsing uses
its older pointer-table/block-pool layout. Existing DT1_V41.md documents
sequential pool consumption and clamping when declared tile block counts
exceed the pool. Shared-graphics interpretation remains provisional;
acceptance does not settle those 76 tiles or supply an independent pixel
oracle. Do not classify them as repack damage merely because they remain
undecoded.

For DS1, current code uses four group dwords at v12, five at v13+;
missing group fields zero-fill, and an absent trailing NPC count defaults
to zero. PAL_DS1_VARIANTS.md attributes these compatibility rules to local
OpenD2/Diablerie comparisons, including a named trees.ds1 short-tail case.
This lane independently reran acceptance, but did not independently verify
original-engine semantics. They are compatibility cases, not evidence of
1.14d repack corruption.

All **20 historical 1.14d repack/damaged-source suspects still fail** in
this bounded rerun. Their classification remains suspect, not newly proven
corruption and not a reason to relax DC6 decoding. This lane did not
re-extract archives or compare alternative originals. All 29 input hashes
match the old sweep state; a modern PL2 control makes 30 frozen inputs.

## Selected concrete issue: ambiguous PL2 size fallback

`runtime/src/d2pal.c:d2r_pl2_parse` treats every size from 442,916 through
443,174 as classic. Consequently a known modern-layout fixture missing its
last byte is accepted as classic. Its first text-shift table is read at
439,844 (`0x6B624`), although the authored modern layout places it at
439,847 (`0x6B627`). Its first table hash differs from the independent
expected hash. No crash, unsafe access, or intact-corpus failure is claimed.

This behavior is **intentional in current comments/tests**, which allow
classic trailing bytes. It is a format-discrimination/correctness policy
issue, not a newly demonstrated failure in the intact corpus. A headerless
format cannot distinguish an exact-length classic file from a modern file
truncated to that same size using length alone.

Independent comparison performed in this lane:

1. Python constructs a modern fixture from scratch: zero common prefix,
   13 RGB triplets with authored markers, then 13 constant-valued 256-byte
   tables. There are no game bytes in the fixture.
2. Python derives offsets from `text_start + 3 * known_color_count` and
   independently computes each table's FNV-1a hash. A separately compiled
   C probe calls only production public APIs and hashes returned tables.
3. Full authored modern fixture: 13/13 hashes agree. One byte removed:
   parser returns OK, chooses classic offset, first table hash disagrees.
4. Existing real classic and modern controls: 12/12 and 13/13 agree with
   the independent Python byte slices. Oracle agreement establishes the
   accessor mapping, not the intended game effect of each transform.

Minimal authored regression design for the decoder owner:

- Generate buffers algorithmically as above; never commit asset fixtures.
- Exact classic 442,916: accept, offset 439,844, 12 expected tables, index
  12 NULL. Exact modern 443,175: accept, offset 439,847, 13 expected tables.
- Under an explicit strict mode, reject intermediate sizes (especially
  443,174) instead of silently choosing classic. Retain a separate explicit
  permissive mode if callers need classic trailing-data compatibility.
- If a caller knows the expected variant, require that variant's minimum
  and never fall back on truncation. Exact classic length alone cannot
  solve the ambiguous shortened-modern case.
- Existing runtime/src/d2pal_test.c deliberately accepts intermediate
  lengths; revise those expectations only together with the agreed API
  contract. No production change was made here.

## Frozen evidence and verification

Final run: `build/w45-asset_remaining/20261008-084227-cbe45ff9/`.
`manifest.json` records HEAD, all compiler input/header hashes, original
asset paths/hashes, frozen input locations, executable/probe/report hashes,
source/input drift, and budget. `report.json` contains all 29 old/new
verdicts plus independent comparisons. No game bytes appear in this doc.
The runner and frozen copy of itself live only in the ignored lane.

Commands, from repository root:

```sh
nice -n 10 python3 build/w45-asset_remaining/verify.py
python3 tools/repo_guard.py tree
```

Actual final run output:

```text
RUN build/w45-asset_remaining/20261008-084227-cbe45ff9
self-test: dc6 fixture -> v=6 dirs=1 frames=1 first=5x3 px=15 decoded=1/1
self-test: PASS (102 checks)
Historical non-repack cases: 9 / 9 OK
Historical repack suspects: 20 / 20 still FAIL
Independent PL2 comparisons: classic 12/12, modern 13/13, authored modern 13/13 LUT hashes match
Authored modern-minus-one: accepted classic offset 439844; expected authored offset 439847; first LUT mismatch
DRIFT 0 0
Budget: 7201749 input bytes; 1.539 seconds; zero extraction
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

The first exploratory run was retained separately at
`20261008-084142-a2df62f6`; final rerun adds hard assertions for 9/20
verdicts and frozen-copy hashes. Compilers ran sequentially at nice 10,
C11 `-O2 -Wall -Wextra -Werror`. Caps: 32 MiB selected asset inputs,
60 seconds per compile/probe, 10 seconds per asset, fixed 29 historical
failures plus one control, no re-extraction. No source/input drift observed.
No global aggregate or boot was run: those belong to w45-build_audit and
w45-boot_tail. The ignored runner is needed to repeat these checks; this
tracked document alone is not a new installed regression suite.

## Owner proposals / next

- Decoder owner: decide explicit PL2 variant/strict-size policy, then add
  the authored regression in runtime/src/d2pal_test.c and implementation
  plus header contract in runtime/src/d2pal.c / runtime/include/d2r/d2pal.h.
- Report owner: append a historical-status correction to ASSET_SWEEP_FULL.md
  pointing to the later fixes and this frozen rerun, retaining original
  sweep numbers and damaged-source classification.
- DT1 owner: independently resolve shared block references for the 76
  undecoded tiles before upgrading acceptance into rendering claims.

Status: **DONE for bounded analysis and proposal**; production decoder
changes and a tracked regression require the respective owner's work.
