# Recovery supplement manifests (w24-overlay-manifest)

`tools/recomp/make_recovery_manifest.py` authors the schema-version-1 document
consumed by `build_game.py --supplement-manifest` (see
`docs/reversing/BUILD_GAME.md`). It fills a real gap: manifest mode requires a
complete, hash-pinned supplement list, but until now nothing could produce one
without hand-editing hashes.

## Contract

* **Explicit inputs only.** Base P-code (`--pcode`), metadata (`--meta`) and
  the exact PE image (`--image`) are always named on the command line; there
  are no canonical-path defaults. Every recovery group is an explicit
  `--recovery DIR` (repeatable, order preserved). The tool never scans
  `build/game/recovery` or any other tree: an unlisted sibling group is not
  included, and there is no discovery to turn off. Listing a directory is the
  operator's acceptance declaration; the tool records identity and never
  infers or grants acceptance.
* **Base gaps preserved.** Manifest mode replaces the legacy default
  supplement list, so the canonical decode-only gap export
  (`--gaps`, default `build/ghidra/game114b_gaps.jsonl` when present) is
  pinned as the first row. `--no-gaps` omits it on purpose;
  `--gaps-evidence` attaches a real evidence file to the gap row (default:
  the gap export itself, hash-pinned, described as identity-only).
* **Exact identity validation.** Each supplement row carries the lowercase
  SHA256 of `decoded.jsonl` and of its recovery evidence file
  (`recovery.json`, or a `--evidence DIR=PATH` override), plus the exact
  function-entry inventory parsed with the same JSON/JSONL rules the consumer
  applies. The PE identity block (`sha256`, `image_base`, `machine`) is read
  from the image itself. Repeated entries inside one export, two distinct
  files sharing an entry, missing files, and unparseable exports fail closed
  before anything is written. The consumer's `merge_supplement` remains the
  authoritative rejection of base-overlapping entries; `--check-base-pcode`
  additionally parses the full base export (~800 MB canonical) to fail early.
* **Deterministic dedupe.** Identical decoded bytes (aliases) collapse to the
  first-seen row after every row is validated; dropped duplicates are recorded
  in the generation report.
* **Drift stop.** Every input is hashed before validation and re-hashed
  before writing. Any change in between aborts with `input drift detected`
  and no output — the world owner may legitimately be mutating private
  trees concurrently.
* **Ignored-build output, reproducible bytes.** `--out` must resolve under
  this worktree's ignored `build/`. The manifest embeds no timestamps; the
  same inputs and arguments produce byte-identical output, and re-running to
  an existing destination either confirms identical bytes or refuses to
  overwrite a different file. Inputs are opened read-only.
* A `*.report.json` beside the manifest freezes every input's role, path,
  SHA256 and size, the dedupe decisions and the PE identity, so later runs
  can detect drift of the accepted reports against this freeze.

## Usage

Five documented accepted groups (w21 terminal baseline, 15/46 reviewed
targets), preserving canonical gaps:

```sh
nice -n 10 python3 -B tools/recomp/make_recovery_manifest.py \
  --pcode build/ghidra/game114b_pcode.jsonl \
  --meta build/ghidra/game114b_meta.json \
  --image priv/game/1.14b/PC/Game.exe \
  --gaps build/ghidra/game114b_gaps.jsonl \
  --recovery build/game/recovery/w19-input-state-0 \
  --recovery build/game/recovery/w20-input-state-2 \
  --recovery build/game/recovery/w21-input-state-1 \
  --recovery build/game/recovery/w21-input-state-3 \
  --recovery build/game/recovery/w21-input-state-4 \
  --out build/w24-overlay-manifest/run-canonical-check/supplements-five.json
```

The world owner's regeneration instruction (w22-world-unit outbox, 2026-10-07)
adds the two w22 groups; appending two more `--recovery` arguments to the
command above yields that seven-supplement list. Inclusion remains a decision
of the world/canonical owner; this tool and its author make no acceptance
claim for either list.

Build with the result (paths as generated under `build/`):

```sh
nice -n 10 python3 -B tools/recomp/build_game.py \
  --pcode build/ghidra/game114b_pcode.jsonl \
  --meta build/ghidra/game114b_meta.json \
  --image priv/game/1.14b/PC/Game.exe \
  --supplement-manifest build/w24-overlay-manifest/run-canonical-check/supplements-five.json \
  --out build/MY-PRIVATE-RUN/game -j 1
```

Row paths are stored relative to the manifest directory, so the manifest
resolves as long as it stays within the same `build/` tree as the recovery
groups it pins.

## Limits

* Hashes and inventories establish identity and provenance only; evidence
  hashes are not a semantic verifier and not a trust signature. A
  successfully built manifest does not renew historical boot, oracle or
  whole-image proof, and does not authorize canonical promotion.
* The generator does not parse the base export by default (hash-only);
  `--check-base-pcode` opts into that exact overlap check.
* Only instruction-start/entry collisions follow the lifter's contract; this
  is not an arbitrary byte-range or semantic equivalence validator.
* Synthetic regression tests: `tests/astra_wave24/test_recovery_manifest.py`
  (authored fixtures only; several validate generated manifests through the
  real consumer loader without lifting, compiling or booting):

  ```sh
  nice -n 10 python3 -B tests/astra_wave24/test_recovery_manifest.py
  ```
