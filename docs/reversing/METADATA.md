# Module manifests (`metadata/*.toml`) — the fleet ↔ lifter contract

Status: draft v1 (2026-10-06). Tool: `tools/recomp/meta.py` (stdlib only).
Living example: `metadata/example-dsetup.toml` (generated from the validated
`build/dsetup_meta.json`, see `docs/reversing/PIPELINE.md`).

A manifest is the curated metadata that steers the lifter for one PE module:
which functions exist, their names and calling conventions, which exports are
reimplemented natively instead of lifted, which functions to skip/trap, and
jump-table hints. It is the d2-recomp analogue of Zelda64Recomp's
syms + `modules.toml` inputs (`docs/research/recomp-toolchains.md` §5).

## Addressing

All addresses are **RVAs** — offsets from `[module] image_base`
(`RVA = VA - image_base`; the Ghidra JSON stores VAs, `meta.py` converts).
Formatted as bare lowercase hex (`0x4900`).

## Schema

```toml
[module]
name       = "DSETUP.dll"   # PE module name
kind       = "dll"          # exe | dll
sha256     = ""             # of the binary file (set via --sha256; "" = unknown)
image_base = 0x400000
entry_rva  = 0x0            # 0 = unknown (Ghidra JSON has no entry point)
image_size = 0x131ff        # optional; max in-bounds RVA, used by validate
shim_targets = []           # optional extra shim targets beyond the built-ins
source     = "dsetup_meta.json"  # Ghidra JSON that seeded this manifest

[[export]]                  # one row per exported ADDRESS (aliases collapsed)
name       = "DirectXSetupGetVersion"
ordinal    = 11             # recovered from Ordinal_N aliases; synthetic >=1000
rva        = 0x4900
convention = "__stdcall"    # auto-detected default (from the function record)
shim       = false          # true = native reimplementation, do NOT lift
target     = ""             # required when shim: metal_video, core_audio,
                            # ffmpeg_bink, ffmpeg_smack, libjpeg, winshim,
                            # net_native (extend via [module] shim_targets)
aliases    = ["Ordinal_11"] # other PE names for the same address
ghidra_name = ""            # written by merge: fresh Ghidra name when a
                            # curated `name` deliberately differs

[[function]]                # one row per function ENTRY (thunks deduped)
entry      = 0x44d5
name       = "FUN_004044d5" # Ghidra name at init; curate during RE
convention = "__stdcall"    # __cdecl | __stdcall | __fastcall | __thiscall
annotate   = ""             # "" lift normally | "shim" replace natively
                            # | "skip" omit | "rename" name pending | "thunk_only"

[[known_global]]            # curated data addresses (none at init)
name    = "sgptDataTables"  # e.g. the future 1.13d-style data-table pointer
rva     = 0x2d3a0
size    = 0x28
comment = "master data-table pointer array"

[[jumptables]]              # optional dispatch-site hints
site    = 0x401234          # RVA of the computed jump
targets = [0x401240, 0x401260]
```

## Commands

```sh
tools/recomp/meta.py init     build/dsetup_meta.json -o metadata/dsetup.toml
tools/recomp/meta.py stats    metadata/dsetup.toml
tools/recomp/meta.py merge    metadata/dsetup.toml build/dsetup_meta.json
tools/recomp/meta.py validate metadata/dsetup.toml   # exit 1 on errors
```

`init` seeds exports (ordinals recovered from `Ordinal_N` aliases; exports
without one get a clearly-synthetic ordinal ≥ 1000), functions (deduped by
entry, non-thunk record wins), conventions (per-function auto-detected,
default `__cdecl`), and a `# stats:` header line that is recomputed on every
write.

## Merge semantics (diff-and-union, never clobbers curation)

Identity: functions by `entry`, exports by `rva`.

- Rows only in the fresh JSON are **added**; rows only in the manifest are
  **kept** (with a note) — fresh Ghidra runs drop functions it can no longer
  recover, which must stay visible.
- A row whose `name` is still Ghidra-generated (`FUN_*`, `thunk_*`,
  `Ordinal_*`, `FID_conflict:*`, `Unnamed*`, `entry`) is **un-curated**: the
  fresh name and convention replace it.
- A row with a hand-set name is **curated**: name and convention are kept,
  the fresh name is recorded as `ghidra_name`, and divergences are reported
  on stdout.
- `shim`, `target`, `annotate`, `known_global` and `jumptables` data are
  never touched by merge.

## Validation

`validate` checks: required keys and types; `kind` ∈ {exe, dll}; conventions
against the known set; `annotate` against its enum; RVAs positive and within
`image_size`; unique function entries, export names and ordinals;
`shim = true` ⇒ non-empty, *known* target; every export has a `[[function]]`
at its RVA; jumptable targets are known entries. Non-fatal findings are
printed with a `warning:` prefix; errors exit 1.

## Determinism

The hand-rolled emitter writes rows in canonical sorted order with fixed key
order and stable formatting, so identical inputs produce byte-identical
files (`test_meta.py` asserts this) and git diffs show only real edits.
