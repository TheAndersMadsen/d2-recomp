# metadata/ — per-module manifests

TOML manifests steering the lifter: function names/conventions, shimmed
exports, skip/trap annotations, jump-table hints. This is the contract between
the reversing fleet and the lifter.

- **Schema & semantics:** `docs/reversing/METADATA.md` (read that first)
- **Tool:** `tools/recomp/meta.py` — `init | stats | merge | validate`
- **Living example:** `example-dsetup.toml` — generated from the validated
  Ghidra export of DSETUP.dll (`build/dsetup_meta.json`; DSETUP is a
  redistributable installer helper, not Blizzard game code, so committing it
  is safe).

## Fleet workflow (per module)

```sh
# 1. Ghidra headless analysis -> export JSON (docs/reversing/PIPELINE.md)
tools/ghidra/run_headless.sh /path/to/Module.dll build/module_meta.json

# 2. Bootstrap the manifest
tools/recomp/meta.py init build/module_meta.json -o metadata/module.toml \
    --sha256 <sha256-of-binary> --entry-rva 0x<entry>

# 3. Curate during RE — edit by hand or via the Ghidra MCP service:
#    rename functions, set annotate = skip/shim/thunk_only, flip exports to
#    shim = true with a target, add [[known_global]] and [[jumptables]].

# 4. After any re-analysis, union fresh findings WITHOUT losing curation:
tools/recomp/meta.py merge metadata/module.toml build/module_meta.json
tools/recomp/meta.py validate metadata/module.toml   # keep this green
```

Manifests are committed: they are small, hand-reviewable, and deterministic
re-writes keep git diffs clean.
