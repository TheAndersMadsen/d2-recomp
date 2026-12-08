# Explicit build supplements

`tools/recomp/build_game.py` already supports repeatable `--supplement PATH`.
The default remains canonical P-code plus canonical gaps when present (or the
seeded fallback). It does **not** discover recovery directories. Explicit legacy
`--supplement` replaces the implicit gaps list; `--no-supplement` disables it.
Those legacy modes retain their existing behavior.

Use `--supplement-manifest PATH` for a complete, hash-pinned supplement list.
It cannot be combined with `--supplement`, `--no-supplement`, `--proof-only`, or
the internal oracle mode. Supply the base export, metadata and image explicitly:

```sh
nice -n 10 python3 -B tools/recomp/build_game.py \
  --pcode build/MY-FREEZE/base.jsonl --meta build/MY-FREEZE/meta.json \
  --image build/MY-FREEZE/Game.exe \
  --supplement-manifest build/MY-FREEZE/supplements.json \
  --out build/MY-PRIVATE-NEW-RUN/game -j 1
```

The paths above are placeholders. The supported way to author a reviewed
manifest is `tools/recomp/make_recovery_manifest.py`, whose contract, usage,
limits and synthetic tests are documented in
[docs/fleet/RECOVERY_MANIFEST.md](../fleet/RECOVERY_MANIFEST.md) (verified
against that source before linking). It pins explicitly named inputs only:
there is still no automatic manifest creation, directory scan, recovery,
promotion or canonical archive replacement, and no documented command
overwrites the accepted canonical archive. Re-authoring to an existing
destination confirms byte-identical output or refuses; it never silently
replaces a manifest. The build output must be beneath ignored `build/`.
World/canonical owner authorization is still required for canonical output.

Schema version 1 (illustrative placeholders, not executable hash values):

```json
{
  "schema_version": 1,
  "pcode_sha256": "LOWERCASE_SHA256_OF_BASE_EXPORT",
  "meta_sha256": "LOWERCASE_SHA256_OF_METADATA",
  "image": {
    "sha256": "LOWERCASE_SHA256_OF_EXACT_PE",
    "image_base": 4194304,
    "machine": 332
  },
  "supplements": [
    {
      "path": "decoded.jsonl",
      "sha256": "LOWERCASE_SHA256_OF_DECODED_FILE",
      "entries": [4198416],
      "provenance": {
        "description": "Bounded reviewed recovery; reference its acceptance scope",
        "path": "recovery.json",
        "sha256": "LOWERCASE_SHA256_OF_ACCEPTANCE_EVIDENCE"
      }
    }
  ]
}
```

All hashes are required, lowercase 64-digit SHA256. Image base, machine and
entries are JSON integers. Paths in supplement/provenance rows are relative to
the manifest directory, or absolute. Base/image/metadata paths come from the
CLI, with their contents pinned by the manifest. Each `entries` inventory must
exactly match that supplement's function entries; metadata-only seed supplements
use `[]`. Each row requires a nonempty provenance description and an existing,
hash-verified evidence file. Evidence is recorded, not interpreted as proof of
semantic correctness or official approval. Unknown schema versions, duplicate
JSON keys, missing files, changed hashes, wrong PE identity and inventory
mismatches fail closed before lifting.

Manifest mode copies inputs to a unique temporary directory inside `--out`,
checks the copies against the manifest, then loads those same copies. It removes
the temporary directory after loading or validation failure. It does not reopen
mutable source files for lifting. Keep the caller's original frozen inputs for
later reproduction. Tool/runtime freezing remains the caller's responsibility.

The list is complete: **include canonical gaps explicitly** if needed. Identical
supplement file bytes deduplicate by SHA256 in first-seen order, even through
aliases; every row's hash, inventory and evidence is validated before dedupe.
Distinct files with the same function entry are rejected even when only JSON
formatting differs. Repeated entries inside a file are rejected. The existing
lifter rejects overlapping instruction starts against base/earlier supplement
bodies. Jump-table metadata and alternate seeds retain existing merge semantics;
this is not an instruction-byte-range or semantic equivalence validator.

`build_report.json.provenance.supplement_manifest` records the manifest hash,
original/resolved input paths and hashes, row provenance, deduplicated rows and
unique supplement count. Normal input/tool/compiler provenance remains present.
Successful loading does not renew historical boot, oracle, or whole-image proof.

Two accepted recovery-supplement lists exist; each group is identified by its
`decoded.jsonl` under `build/game/recovery/`.

- **Older five — w21 terminal baseline.** `w19-input-state-0`,
  `w20-input-state-2`, and `w21-input-state-{1,3,4}`: 15 supplement entries,
  15/46 reviewed targets, no world frame.
- **Accepted seven — w22-world-unit terminal.** The five above plus
  `w22-unit-type-creation` and `w22-gfx-unit-type-switch`, exactly as the
  w22-world-unit outbox regeneration instruction (2026-10-07) requires. The two
  w22 groups add 9 entries (24 supplement entries total; known46
  dispatch/defined-symbol coverage 25/46, `complete=false`, against canonical
  archive `7fcfcedf741c1ac26b278a61d83b9517713ce12e7cb77abda3bdb7428dd0e495`).

The canonical decode-only gap export is **not** one of those supplements: it is
pinned separately as a manifest's first row (`--gaps`, default
`build/ghidra/game114b_gaps.jsonl` when present; `--no-gaps` omits it
deliberately). A five-group manifest therefore carries 6 rows, the seven-group
one 8. Default `build_game.py` inputs still omit every overlay; a rebuild is
only correct with canonical gaps plus every supplement of the selected list.

Hashes do **not** prove any of this. SHA256 pins and entry inventories
establish identity and detect drift; evidence hashes are neither a semantic
verifier nor a trust signature, and a manifest that loads cleanly renews no
historical boot, oracle or whole-image proof. Which list — five, seven, or a
later one — is authorized for a rebuild is a world/canonical-owner decision
(sole boot/canonical owner as of wave 28: w26-registry-reload); this document
records both lists and makes no acceptance decision.

Authored validation (no game inputs):

```sh
nice -n 10 python3 -B tools/recomp/test_build_game.py
```

Tests use unique private directories under `build/w23-overlay-build/tests/`,
one compiler at a time, and cover actual synthetic archive/dispatch generation,
provenance, identity/hash rejection, collisions, duplicates, source mutation,
seed metadata and legacy build/cache behavior. The manifest authoring tool
`tools/recomp/make_recovery_manifest.py` has its own synthetic regression
suite, `tests/astra_wave24/test_recovery_manifest.py` (authored fixtures only;
several tests validate generated manifests through the real consumer loader
without lifting, compiling or booting) — see the linked
[RECOVERY_MANIFEST.md](../fleet/RECOVERY_MANIFEST.md) for its contract.
Aggregate fleet gates and any real-game rebuild/boot remain with their assigned
owners.
