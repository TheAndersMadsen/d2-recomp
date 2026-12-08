# Independent sealed full-save preservation review

Accepted scope: the two sealed, game-produced 980-byte SaveHero saves cited in
[REAL_SAVE_PARSE.md](REAL_SAVE_PARSE.md), using the manifest-verified 1.14b
five-table bundle and the current frozen parser/writer. No runtime defect was
found within this sample. One concrete documentation defect is reported below.
This is parser/writer evidence relevant to the retained town-session saves,
not proof of a new town interaction, quest outcome, or game acceptance of edits.

## Gap and checks

The existing w28 probe checks all bytes against game-produced input (stronger
than merely serializing a writer-built fixture), but directly compares parsed
header fields only for name, class and level. The existing d2s_test also tests
unknown bytes, padding, full synthetic documents and capacity. This review adds
a narrowly scoped independent field and edit oracle instead of repeating its
policy matrix or corruption tests.

`tests/astra_wave32/save_roundtrip_review.py` verifies the exact two pinned
SHA256s against the retained artifact seal, independently recomputes their
checksums, verifies the target executable and all five tables against the
manifest, and freezes its source inputs in a unique private output directory.
It confirms the exact 14 cross-save byte differences recorded by w28.
Only private read-only copies enter the probe; originals are never opened for
writing. The script requires these retained local artifacts and GCC/Clang;
missing artifacts fail rather than silently skip.

For each save under each compiler, strict parse with reject-unknown-items:

- Compares timestamp and stored checksum to direct little-endian reads.
- Compares all six opaque header regions, quests, waypoints, NPC bytes,
  hotkeys, menu appearance and difficulty bytes to source offsets.
- Compares 23 common item fields (including all opaque flag groups), four
  raw code bytes, no-socket ownership and top-level parent sentinel for all
  eight items against a separate bit reader at the known sample offsets.
- Checks input bytes remain unchanged by parsing, then overwrites/frees the
  input allocation before measuring and serializing the document. Its 980
  output bytes must still exactly equal the saved original. This exercises
  document ownership independently of the input buffer's lifetime.
- Authors four controlled document edits: timestamp XOR `0x01020304`, one
  opaque header byte XOR `0x5a`, first item's low opaque nibble XOR `0xf`,
  and its bit named `picked_up`. A Python byte-patch oracle requires exactly
  those seven changed bytes and no collateral differences anywhere else.
- Requires the writer to retain the old checksum, observes verification return
  `D2R_D2S_ERR_CHECKSUM`, calls the explicit checksum repair API, and compares
  the entire result against a separate Python checksum oracle. No timestamp
  update is implicit. Authored outputs remain under ignored build/ and are
  never supplied to the game.

The item starts are sample-specific facts, not a second complete item decoder.
The checks neither establish flag gameplay semantics nor validate arbitrary
item layouts. Allocation-failure behavior, broader save populations and
sanitizers were not tested in this focused run.

## Concrete defect: item flag offsets in D2S.md

The item-record paragraph in `docs/reversing/D2S.md` states identified=22,
socketed=30, ear=31, starter=32, simple=35, ethereal=36 (counting from J).
Current `parse_item_inner` and `write_item`, plus this sample's independent
bit-field comparison, use identified=20, socketed=27, ear=32, starter=33,
simple=37, ethereal=38. Personalized=40 and runeword=42 agree. `picked_up`
is bit 29; its stored difference between these saves is already correctly
reported by w28. The proposed fix is documentation only; no change to runtime
layout is justified. These files do not exercise both values of every flag.

## Verification and drift

Run from repository root:

```sh
python3 tests/astra_wave32/save_roundtrip_review.py
python3 tools/repo_guard.py tree
git diff --check -- tests/astra_wave32/save_roundtrip_review.py docs/fleet/SAVE_ROUNDTRIP_REVIEW.md docs/fleet/status/w32-save-roundtrip-review.md docs/fleet/outbox/w32-save-roundtrip-review.md
```

Actual focused result (2026-10-07):

```text
PASS target, five tables, two sealed saves and exact cross-save differences
PASS gcc: 2/2 field/ownership/roundtrip cases; 2/2 independent edited-byte and checksum oracles
PASS clang: 2/2 field/ownership/roundtrip cases; 2/2 independent edited-byte and checksum oracles
PASS original/live/frozen drift: 0
```

Evidence: `build/w32-save-roundtrip-review/run-322mv6c3/`, including
`inputs.json`, the generated authored C probe, frozen sources, read-only saves
and tables, four probe logs and private edited outputs. Exact compilation
commands are printed by the runner: sequential `nice -n 10 gcc` then clang,
C11/O1/g/Wall/Wextra/Werror. Both compiled without diagnostics. Neither the
historical verifier nor any aggregate target was rerun.

Original saves, manifest, target, tables, probe helper and live/frozen source
hashes had zero drift. No game execution, git writes, runtime/parser/itemdb
edits, canonical builds, or external installations occurred. w31-town-exit
retains boot/canonical ownership; w29-build-register retains aggregate
acceptance. Historical files-only reload/fresh-registry and strict=false
limitations remain unchanged. This review adds no new reload or full-state
persistence claim and does not upgrade the unsupported 335-byte full-parser
case.

Repository guard result: `repo_guard: clean — no Blizzard binaries/assets
tracked (0 violations)`. Scoped `git diff --check` exited 0 without output.
