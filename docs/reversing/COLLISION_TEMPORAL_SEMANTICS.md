# Collision lifetime and oracle sampling contracts

Wave28 successor to [wave25's second-patch investigation](DRLG_HARNESS.md#wave25-second-patch-loses-overlapping-collision-during-seam-replacement), 2026-10-07.

The inspected local libd2 materializer does **not model destructive collision
removal on an already allocated room grid**. It resolves tile identities and
flags, allocates fresh grids, and ORs effective final contributors into them.
However, its own collision golden gate explicitly targets **all-rooms-active
rebuilt** grids. Thus this is a demonstrated mismatch of sampling contracts
for the wave24/25 live buffers, not proof that the reference is wrong for its
advertised rebuilt-grid contract. No production change or parity claim follows.

## Source evidence

The following paths are local ignored reference inputs, not deliverables.
A seven-file source snapshot and SHA256 manifest are retained under
`build/w28-collision-oracle/audit-cowx4ojz/`. References below describe that
snapshot; future source changes require reinspection.

- `reference/libd2/packages/drlg/src/drlg/materialize.zig`:
  `NearTileIndex` (line 127) preserves owner seed/library state; `find` (line
  257) re-resolves a seam and updates effective type/flags. This is some temporal
  *tile selection* modeling, not an absence of all ordering. `blank_replaced`
  is a coordinate/link-class map of `Swap` values, written by
  `markBlankReplaced` (line 252); `Swap` contains the new tile, flags and owner
  coordinates. It does not retain old collision masks, grid allocation epochs,
  affected destination grids or an ordered collision-write journal.
- `reference/libd2/packages/drlg/src/lib.zig`: `buildLevelRoomColl` (line 1792)
  collects room tile records before allocating zeroed destination grids (line
  2014). In the stamp loop, `blankReplacement` substitutes the effective tile
  and flags only for its matching owner (line 2078), then calls `stampCollTile`
  (line 2101). Bounding-box neighbor selection is explicitly an approximation
  (line 2049); subsequent void fill is a separate operation. Neither supplies
  the lost clear/restamp history. `materializeLevelColl` (line 1637), shared by
  the composite consumer, calls the same room builder.
- `stampCollTile` (materialize line 1031) ORs the row-flipped subtile mask and
  `drawExtraColl` into the grid. `drawExtraColl` (line 1277) maps draw bits
  `0x02`, `0x40`, `0x80` to collision bits `0x10`, `0x01`, `0x04` respectively.
  Applying *final* flags during this fresh stamp is not evidence that changing
  a live tile's flags immediately performs the same collision write.
- **Crucial contract:**
  `reference/libd2/packages/drlg/src/coll_allacts_verify.zig:79` says the goldens
  free and reallocate every room's collision grid after the full activation
  walk. Its comment attributes 645 cells / 36 rooms at seed 1 to activation
  order before that rebuild. Those counts are source-reported history, not
  newly reproduced measurements. Passing a rebuilt-grid gate cannot validate
  retained-buffer history. A held-active grid is not automatically rebuilt.

This source audit corroborates predecessor observations of the frozen ABI-5
library. It does not assert a new reproducible source-to-binary build identity;
no Zig build or fresh oracle/native map generation was run.

## What the original ordering establishes

Read-only offline replay of both predecessor captures checks executed bytes
against the frozen 1.14b PE and reproduces the stored instruction/write streams:

- Wave24: 1,942 instructions, 23 pages, 334 distinct written bytes.
- Wave25: 1,842 instructions, 22 pages, 334 distinct written bytes.

Both return with eight GPRs, seven modeled flags and x86-written bytes equal to
the stored native result; a one-bit expected-memory mutation is detected. Each
executes replacement `0x0064dad0`, clear `0x0064d7e0`, stamp `0x0064d720`, then
flag helper `0x006707d0`. The target receives 25 zero clears at `0x0064d87b`,
then 25 zero stamps at `0x0064d7b8`, followed by tile flag values
`0x6008/0x6009/0x6049/0x6049/0x6049`. Neither enters `0x0064d960`.
These are same-entry replays of translated memory, not independent original
initialization or an exhaustive check of native-only writes or architectural state.

Wave25's preserved evidence identifies a retained self blank and a western
blank replaced at the overlapping second patch. The clear removes bits also
represented by the retained blank. Final reference contributors instead yield
`5 OR (0 OR 1) = 5`; the retained live patch ends at zero. Final tile fields,
including replacement rarity 11, agree there. Wave24's first-patch rarity 1/11
qualification remains. The existing immediate 25 / final 50 mismatch counts
and zero conflicting room-grid overlaps are preserved, not rerun or corrected
here. Room-grid overlap reporting does not count overlapping tile contributors.

Two distinct losses of information matter: final OR restores shared bits that
an earlier destructive clear removed; final flag-derived extras can introduce
bits whose write did not occur on the observed live path. Removing only the
extra-bit rule cannot fix the shared-contributor example. Reference-counted
removal or automatic restamping of retained contributors would also change
that live contract.

## Authored ambiguity examples

[The standalone tests](../../tests/astra_wave28/test_collision_temporal_model.py)
use invented three-cell footprints and four-bit masks, with explicit stamp,
clear and metadata events. They contain no captured tile blocks, game code or
game data, and do not import libd2 or emulate original functions.

A retained contributor A covers cells 0/1 with mask 3; B covers 1/2 with mask 3.
Stamp both, clear B, then stamp a zero replacement: the live grid is `[3,0,0]`,
while rebuilding the final records gives `[3,3,0]`. Stamp A after the same B
replacement instead: identical final records now accompany live `[3,3,0]`.
Final records therefore cannot uniquely identify the historical result.

The 12 tests also cover unrelated bits, disjoint masks, footprint isolation,
metadata-only flag changes versus explicit extra-bit writes, rebuild effects,
OR order independence, and rejection of unspecified event types. All 4,096
four-bit A/old-B/new-B combinations check that the bits restored by final OR
are exactly `A & old_B & ~new_B` for this authored one-cell sequence. This is
an algebraic counterexample and test-design aid, **not a game oracle replacement**,
a portable game collision implementation, or verification of routing/clear-mask
rules outside the observed paths. Clear events use supplied masks; their
production derivation must be established independently.

## Independent initialization route: bounded result

The local `coll_seed1_all.jsonl.gz` was inspected with a 32 MiB decompression
cap. Level 30 is present, but the rows contain final collision samples and
coordinates, not registers, entry pages, activation events or allocation epochs.
The source attributes these to the original 1.14d engine's rebuilt capture, so
this is an existing independent *final-output* source, not an independently
initialized 1.14b seam state. We did not newly certify that capture's provenance.
Its seed/diff fields are `(1,2)`; `coll_allacts_verify.zig` explains the historical
setup-byte difficulty error and uses effective Nightmare. Do not silently use
the raw difficulty header to claim a matched run.

The local difftest README and `emu.py` describe seeded function state and stubbed
external calls; `difftest/boot.py` is a trace-to-function report, not an original
engine launcher. The earlier private replay lazily copied translated memory.
Neither route supplies independent DRLG initialization. `wine`, `wine64`,
`qemu-i386`, and `qemu-x86_64` were absent from PATH. The inspected
`reference/d2-dedicated-server` source tree documents Wine/native 1.14d servers
but yielded no d2probe collision capture entry point in the bounded filename
search. This is not a claim that no such route exists elsewhere.

No independent initial state was established within the inspected local tools
and no-install/no-boot scope. Do not substitute zeros, random difftest state,
libd2-generated tile records or copied native pages and label them independent.
An original engine capture with executable/data identities, seed/difficulty,
exact activation/release sequence and pre-update state is still required.

## Actionable oracle proposal, for the responsible owners

1. Preserve the existing rebuilt-grid reference and gate. Report capture
   contracts explicitly: immediate activation, retained after release/held,
   or explicit post-activation rebuild. A like-for-like rebuilt comparison
   requires a separate, labeled original/native capture; never overwrite the
   existing immediate/final mismatch artifacts to make them agree.
2. For a live reference, retain collision-buffer allocation identity and
   lifetime, tile identity and owner, activation order, exact destination room
   routing, clipped footprints, old clear masks and flags at each operation.
   Emit ordered clear, stamp and actual extra-bit writes alongside metadata
   changes. Replay writes into each live grid; metadata changes alone must not
   infer writes. Preserve unrelated bits and record rebuilds as distinct
   allocation/materialization events. The current final `Swap` map is
   insufficient to recover this journal after the fact.
3. Validate that journal against original x86 from independently initialized,
   version/data-matched state. Capture before/after both patches, all touched
   destination grids and allocation/release boundaries. Add negative controls
   that reorder clear/stamp, wrongly restore another contributor's bits, or
   prematurely apply final flag extras. Compare immediate, retained and rebuilt
   samples separately. Keep the existing golden suite as a different gate.
4. Only after that evidence should the oracle owner implement a live mode or
   revise the comparison's contract labels. Do not change native collision
   writes, drop retained tiles, special-case coordinates, force rarity, or
   weaken mismatch checks. The first-patch rarity, version/DS1/preset omissions,
   neighbor approximation and full-map equivalence remain separate questions.

No harness/runtime/build-rule edits are proposed as part of this patch.
`w26-registry-reload` remains sole boot/canonical owner; `w26-build-finish`
retains aggregate/build rules. No compiler, boot, canonical/aggregate run,
installation, nested agent, schedule or git write was used.

## Verification

```sh
PYTHONDONTWRITEBYTECODE=1 python3 tests/astra_wave28/test_collision_temporal_model.py
PYTHONDONTWRITEBYTECODE=1 nice -n 10 build/venv/bin/python build/w28-collision-oracle/audit-cowx4ojz/audit.py
python3 tools/repo_guard.py tree
```

The first command runs without private inputs (12 tests). The private audit
checks the seven source/copy hashes, both predecessor frozen-copy manifests and
evidence hashes, and performs bounded offline replays without running the
predecessor verifiers that write in their directories. It writes only its own
`result.json`. Both replays and the repository byte guard passed. No shared
aggregate gate was duplicated; that remains with its exclusive owner.
