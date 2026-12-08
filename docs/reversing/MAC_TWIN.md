# MAC_TWIN — the macOS 1.14b client as a naming oracle

`tools/recomp/mac_twin.py` uses Blizzard's macOS 1.14b client
(`priv/game/1.14b/MAC/Diablo II`, private) to attribute the functions of the
PC `Game.exe` 1.14b to their original source files and modules. Both binaries
are the same game version built from the same source (gcc vs MSVC), and both
keep `__FILE__` / `__LINE__` arguments at Fog assert / alloc / error call
sites — so source files and exact call-site lines are recoverable on both
sides and serve as matching anchors. Everything is derived at run time from
the private binaries; only facts (addresses, names, file paths, counts) are
persisted, under the gitignored `build/mac_twin/`. No code bytes or
disassembly are written outside `build/`.

## Pipeline

1. **Export** — `mac_twin.py` doubles as a Ghidra post-script
   (`ghidra-export`): a per-instruction listing (mnemonic, operands,
   references) per function to JSONL for each binary. The Windows export is
   seeded with the canonical relocation-seeded function set
   (`build/ghidra/game114b_meta.json`) so features line up with the rest of
   the pipeline.
2. **Features** — per function: referenced strings, float constants, large
   immediates, and callees with recovered argument slots (stack pushes, ESP
   slots, register loads).
3. **Direct attribution** — `__FILE__` strings passed to *reporter* callees
   (assert/alloc/error), with `__LINE__` taken from the argument slot whose
   values vary most; paths are normalized (`canon_src`) to
   `module/file.cpp` form.
4. **Mac ↔ Windows matching** — iterated to fixed point: round 0 scores
   pairs by shared rare features (IDF-like: feature weight / document
   frequency, capped at 4 documents); later rounds add call-graph evidence
   from already-matched neighbours. A pair is accepted only when it is the
   mutual best on both sides, clears a threshold, and beats the runner-up by
   a margin; attributed functions veto cross-file pairs, and an
   instruction-count sanity ratio penalizes wild size differences.
5. **Path resolution and fill** — Windows `__FILE__` strings resolve to
   module-qualified Mac paths (suffix match, ties broken by (file,line)
   anchor pairs). MSVC pools identical `__FILE__` strings across modules, so
   ambiguous paths are resolved per function during matching; remaining
   functions between two same-file anchors inherit that file (`fill_runs`),
   and the D2Gfx front end / per-mode driver tables are seeded from the
   driver-interface calls (front-end table pointer, per-mode selector —
   addresses below).

## Outputs (all under `build/mac_twin/`, gitignored)

| file | content |
|---|---|
| `win114b_attrib.json` | per Windows function: `source_file`, `module`, `file_how`, `lines`, `mac_addr`, `confidence`, `evidence` |
| `mac114b_attrib.json` | per Mac function: `source_file`, `module`, `how` |
| `win_paths.json` | raw Windows `__FILE__` → full path + how it was resolved |
| `coverage.txt` | per-module coverage table and address-order module layout |
| `seam.json` | D2Gfx driver tables on both sides, Win32 import → Mac stand-in votes, Mac link-order module layout |

`file_how` vocabulary (also embedded in the attribution `meta`): `direct`
(function passes this `__FILE__` itself), `mac-direct` / `mac-fill` (via the
matched Mac function / its same-file run), `win-fill` (inside a same-file run
in Game.exe address order), `module-fill` / `module-seed` (module only).
Match `confidence`: `high` = shared (file,line) key or strong rare-feature
score, `medium` = rare strings/immediates, `low` = call-graph propagation.

## Measured results (2026-10-07 snapshot; `run.log`, `coverage.txt`)

Inputs: Windows 13,226 non-thunk functions (1,384 with `__FILE__` refs);
Mac 11,385 functions (1,252 with `__FILE__` refs).

- **Hold-out precision** (matching re-run with no (file,line) keys and no
  file veto, then scored against both sides' own `__FILE__`): 1,005 pairs,
  306 scoreable — 306 agree, 0 disagree.
- **(file,line) anchor keys**: win 2,146, mac 2,161, shared 1,899,
  unique-both 1,844 → 1,119 distinct anchor pairs.
- **Final matches**: 3,237 Mac↔Windows pairs (1,173 high / 152 medium /
  1,912 low); file conflicts among final matches: 0; module-qualified file
  agreement over direct/direct pairs: 1,114 / 1,114.
- **Attribution**: 6,423 / 13,226 (48.6%) Windows functions have a source
  file (1,360 direct, 18 mac-direct, 1,145 mac-fill, 3,900 win-fill);
  11,193 (84.6%) have at least a module; 267 distinct files. Mac side:
  4,072 (35.8%) file-attributed.
- **CRT / runtime-library exclusion**: Ghidra Function-ID-named library
  functions are neither match candidates nor attributed — 442 FID-named
  functions, 0 matched, 0 given a game file; the statically-linked runtime
  block 0x684a4a–0x6b2e50 (927 functions) holds no attribution and no
  match.
- **D2Gfx seeds**: 265 module seeds from the driver interface
  (table pointer 0x7c0d48 / Mac 0x467000; per-mode selectors 0x72c0d0 /
  Mac 0x3d5390), 0 conflicts with file attribution; front-end functions
  49 (win) / 50 (mac).
- **Platform seam** (`seam.json`): 33 Win32 imports with an accepted Mac
  stand-in (candidate present in ≥60% of aligned call-site gaps with a
  unique best vote), 64 weak candidates kept for reference — e.g.
  `USER32!wsprintfA` → Mac `_sprintf` (324 votes), `KERNEL32!GetTickCount`
  → a Storm function.

`selftest` (run by `python3 tools/recomp/mac_twin.py selftest`, exit 1 on
failure) re-checks the snapshot invariants: hold-out precision, CRT
exclusion, runtime-block emptiness, zero file conflicts, direct/direct
agreement, and the anchors WinMain 0x402040 (no game file; the Mac build has
its own shell) and D2Gfx init 0x4f2870 (module `D2Gfx`).

## Consumers and caveats

- `port_names.py` reads `win114b_attrib.json` for the module / source-file
  ranges in `metadata/names/game114b_modules.toml` and the ±0.05 module
  agreement/conflict adjustment when picking names; method summary also in
  `docs/reversing/NAMES.md`.
- `win-fill` / `mac-fill` / `module-fill` attributions are inference (no
  direct anchor); the modules TOML `how` counts say so per run.
- Matching quality depends on the canonical seeded function universe; the
  hold-out `low` bucket is small (174), so `low`-confidence pairs are
  best-effort.
- This is static attribution evidence only — no gameplay, networking or
  determinism claim follows from it.

## Reproduce

```sh
tools/ghidra/run_headless.sh -k mac114b "priv/game/1.14b/MAC/Diablo II" \
    tools/recomp/mac_twin.py ghidra-export build/mac_twin/mac_insns.jsonl
MAXMEM=16G tools/ghidra/run_headless.sh -k mactwin_win114b \
    priv/game/1.14b/PC/Game.exe tools/recomp/mac_twin.py ghidra-export \
    build/mac_twin/win_insns.jsonl build/ghidra/game114b_meta.json
python3 tools/recomp/mac_twin.py all        # features + match + outputs
python3 tools/recomp/mac_twin.py selftest   # invariant checks only
```
