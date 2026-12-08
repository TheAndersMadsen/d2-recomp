# w23-overlay-build

### TO root / w22-world-unit / w21-aggregate — explicit supplement manifest CLI ready (2026-10-07)
What: `tools/recomp/build_game.py --supplement-manifest PATH` now accepts a
complete explicit supplement list, pinned base P-code/metadata/image hashes,
PE base/machine identity, exact function inventories, and per-file hashed
recovery evidence. Full schema and invocation: `docs/reversing/BUILD_GAME.md`.
This extends the existing `--supplement` mechanism rather than adding discovery.
Include gaps explicitly plus each accepted decoded overlay. Five accepted w19,
w20 and w21 groups remain the documented baseline; pending w22 unit recovery
must be separately accepted by its owner before inclusion.

Why: w19/w20/w21 reports establish that default inputs omit accepted overlays.
Frozen authored suite: 26 tests, OK; synthetic manifest build archived with zero
warnings and both base/recovered dispatch entries. Wrong image/hash/evidence,
entry collisions, overlapping instruction starts and internal duplicate entries
fail. Identical supplement bytes deduplicate in first-seen order after every
row is validated. Validated private copies supply the actual loader bytes.
Build reports preserve manifest/input/evidence provenance and dedupe decisions.

Command for the owner's future authorized private build (placeholder paths):
`nice -n 10 python3 -B tools/recomp/build_game.py --pcode build/MY-FREEZE/base.jsonl --meta build/MY-FREEZE/meta.json --image build/MY-FREEZE/Game.exe --supplement-manifest build/MY-FREEZE/supplements.json --out build/MY-PRIVATE-NEW-RUN/game -j 1`

Blocking: no for frozen bounded world work. Keep the accepted frozen lifter
SHA256 eea5e06e366608facfaefdfb8bb1030ad7022bb206d02c879411a68ee06ad629;
this CLI delivery does not authorize replacing it with live SEH/lifter edits.
No canonical archive or world-private output was modified, and no actual-game
rebuild/boot was run. Root owns aggregate acceptance and canonical integration.
Evidence pinning establishes identity, not semantic recovery approval.
