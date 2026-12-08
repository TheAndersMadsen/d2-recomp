# Five save tables bound to the actual 1.14b target

The five-table provenance audit is **verified for the exact local target
executable**. The separate rebuilt 1.14d candidate remains **incomplete**.
The machine-readable facts are in
[the manifest](../../metadata/assets/d2s_114b_tables.json).
This result closes the five-member provenance gap described in
[D2S_TABLE_PROVENANCE.md](D2S_TABLE_PROVENANCE.md); it does not certify a
complete installation, current runtime integration, or publisher authenticity.

## Evidence chain

A fresh read of the existing LoD installer tome, using the frozen, unchanged
MPQ reader, establishes both branches of the chain:

- Installer: 490,397,999 bytes, SHA256
  `8f8613c4b658f50a031ec2936a1012ddb3f187cb4b0c3c769c23fceaa47e00cc`.
- Its `PC\Game.exe` equals the actual `priv/game/1.14b/PC/Game.exe`
  byte for byte: 3,590,120 bytes, SHA256
  `0680e266b1fbbc8e7815b0a7c4f67267de38fd9063fceeae2da0306389a52178`.
  The single fixed-version signature at file offset 3,450,116 reports
  file version `1.14.1.68` and product version `1.14.1.256`.
  These are recorded raw version facts, not an inferred retail-letter mapping.
- Its `Common\patch_d2.mpq` equals the existing
  `build/drlg-harness/installer-patch_d2.mpq` byte for byte:
  3,915,305 bytes, SHA256
  `81470b762c497a8fcaf9a09990c0e869a4175395ef1fae13bd85cfec7b688ddc`.
- All five selected TXT members exist in that one nested archive. Their
  exact member names, sizes, hashes, flags and offsets are in the manifest.
  All five equal the earlier libd2 test inputs, including Misc, ItemTypes
  and ItemStatCost, which wave21 did not audit.

Thus selection for this exact executable can use the installer patch first,
without a base-table fallback, mixed versions or any 1.14d update. The proof
is common installer membership plus exact executable and archive equality;
neither the installer directory name nor libd2's version assertion is used
as version proof. The executable is also the default target in the inspected
`tools/recomp/run_boot.py`; no boot was run here.

Frozen reader SHA256:
`12cb6453f66d3b4f85f8af87091b18f8540cbbd0e874e8fd1d7429f45455de4a`.
This is one decoder implementation, not independent decompression evidence.
The installer and target were rehashed after extraction and unchanged.
No source archive was written, replaced or downloaded.

The byte equality transfers the identity of the inputs in wave20's frozen
659-item / 9888-check-per-compiler evidence; it does not rerun those checks
against current runtime code. Runtime enforcement of the manifest is not
implemented. Preserve existing schema validation and unknown-item policy.

## Separate incomplete 1.14d update

The rebuilt intake report still says `incomplete` and its delta decoder is
`unimplemented`. The manifest preserves every matching case-variant target
record instead of treating classic full-payload records as final LoD proof.
The unresolved LoD steps for the selected set are:

- Armor, L2: source CRC32 `a5b36575`, 82,472 bytes; result 76,370 bytes;
  reported source match `d2exp.mpq`.
- Misc, L48: source CRC32 `9410a26f`, 53,630 bytes; result 55,821 bytes;
  reported source match `d2exp.mpq`.
- Weapons, L127: source CRC32 `5510a227`, 127,186 bytes; result 118,029 bytes;
  reported source match `d2exp.mpq`.
- ItemTypes, L31: source CRC32 `9ba7da77`, 8,359 bytes; result 8,775 bytes;
  no source match in that report's current-chain search.
- ItemStatCost has a LoD full payload at L29. That does not resolve the other
  four deltas or the whole archive.

The smallest missing format operation is consuming `PatchHeader.payload`
after the already parsed 24-byte BNUpdate wrapper when `is_full` is false,
applying it to the exact size/CRC-matched source, and producing verified
result bytes. `tools/intake.py:walk_chains` currently records
`delta_unimplemented` and retains bytes. This audit does not establish the
inner delta opcode grammar; naming a specific codec or implementing guessed
copy instructions would exceed the evidence. ItemTypes additionally needs
correct source resolution, and case-insensitive classic/LoD target-chain
reconciliation is a separate prerequisite to final-selection certification.
None of these steps blocks the installer-derived 1.14b bundle above.

Before promoting a future decoder, its owner needs authored fixtures for
known source-to-result deltas, source size/CRC mismatch rejection, truncated
and invalid instructions, bounded source/output accesses, and exact output
size checks. Test equal-size changed output so size equality cannot pass as
identity. Add ordered full→delta, delta→full and case-variant target tests,
plus missing-source rejection for ItemTypes. Finally compare private outputs
against an independently established result, preserving all input hashes.
No archive rewrite is proposed before those gates pass.

## Verification and limits

Run from the repository root:

```sh
nice -n 10 python3 build/w22-table-five/run-9k335nqt/audit.py
python3 build/w20-table-compat/run-ivkwo404/audit.py --assets-only
python3 tools/repo_guard.py tree
```

The first command freshly reads the installer and target, compares all five
members and the metadata manifest, and writes evidence to a unique ignored
`audit-*` directory. Actual output includes:

```text
Manifest verification: target, installer, archive, decoder, 5/5 tables and incomplete delta records match
Patch raw stored payloads: 5/5 byte-identical; no compression or encryption
Existing complete table source hashes: 5/5 match
Live source comparison skipped by explicit --assets-only
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

The raw-payload line describes the earlier malformed candidate audited by
wave20, not the compressed installer. Full new output is retained in
`build/w22-table-five/run-9k335nqt/verify.log`.
No C was authored, no compiler or shared aggregate build was run, and no
runtime or boot output was changed. Aggregate verification stays with its
assigned owner. Native menu/creation/save remains the reported frontier;
there is no new world proof or branch-recovery claim, real-save acceptance,
Apple launch or multiplayer evidence. The 335-byte initial-save limit is
unchanged. BIN/TXT equivalence and publisher signature validation are outside
this bounded TXT provenance result.
