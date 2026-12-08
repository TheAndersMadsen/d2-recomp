# Ghidra metadata-export pipeline

Purpose: recover per-module metadata (functions, sections, imports/exports,
strings) and whole-binary raw P-code from a Windows PE as JSON, for the
d2-recomp static recompilation workflows. Ghidra 12.1.4 does auto-analysis +
function recovery. The canonical post-script `tools/ghidra/seed_functions.py`
adds candidate entries, runs `analyzeChanges`, then executes the current
`export_meta.py` and `export_pcode_jsonl.py` scripts. Their JSON schemas stay
unchanged. An unseeded auto-analysis export is a baseline, not the function
set to feed the lifter or dispatcher.

For focused instruction decoding and function decompilation through REA's
Ghidra provider, use the pinned local workflow in [REA.md](REA.md).
It records artifact identities and checks cleanup of its temporary analysis.

## Usage

```sh
# one-off: throwaway project, import + full auto-analysis + export_meta
tools/ghidra/run_headless.sh <binary> <out.json>      # e.g. build/game_meta.json

# Persistent project: baseline metadata to discover seed candidates.
# Use a fresh generation directory for each seeded run; do not overwrite one
# being consumed. These example output paths must not already exist.
MAXMEM=16G tools/ghidra/run_headless.sh -k game114b priv/game/1.14b/PC/Game.exe \
    build/ghidra/game114b_next/baseline_meta.json
python3 tools/recomp/boot_trace.py codeptrs --code \
    build/ghidra/game114b_next/baseline_meta.json priv/game/1.14b/PC/Game.exe \
    -o build/ghidra/game114b_next/seeds.json
MAXMEM=16G tools/ghidra/run_headless.sh -k game114b priv/game/1.14b/PC/Game.exe \
    tools/ghidra/seed_functions.py build/ghidra/game114b_next/seeds.json \
    build/ghidra/game114b_next/meta.json build/ghidra/game114b_next/pcode.jsonl \
    build/ghidra/game114b_next/summary.txt
# Validate this generation before switching canonical references (below).

# any other post-script:
tools/ghidra/run_headless.sh [-k PROJ] <binary> tools/ghidra/<script>.py [args...]
```

The candidate source may instead come from another independently maintained
analysis. `seed_functions.py SEEDS META JSONL SUMMARY [tools/ghidra]` accepts
exactly four arguments, or five for compatibility with the generated legacy
post-script. The optional exporter directory must be this checkout's
`tools/ghidra`; arbitrary export scripts are not substituted.

`SEEDS` is either an object mapping `"0x..."` candidate VAs to lists of
evidence-slot addresses (the `boot_trace.py codeptrs` output), or a list of
integer / `"0x..."` candidate VAs. Addresses must be unsigned 64-bit values;
booleans, floats, plain decimal strings, negative values, and malformed
objects are rejected. Candidates are sorted and deduplicated. All candidates
must lie in the program's executable memory before any seeding occurs.
Evidence slots record provenance; the script does not verify their contents.

Source and output paths must resolve within this checkout's ignored `build/`
or `priv/`, including through symlinks. Source, metadata, JSONL, summary, and
the automatic `seed_failed.json` beside metadata must be distinct. All four
output paths must be fresh. Existing files are preserved. The script skips
existing function entries, disassembles missing instructions, attempts
function creation, then analyzes the changes. `seed_failed.json` records
creation failures **before** that analysis; it is not the post-analysis
residual-candidate list.

Exporters write to temporary files on each destination's filesystem. Only
after both finish and all outputs are nonempty are complete files published
using exclusive hard links. This requires a filesystem supporting hard links.
An export failure publishes nothing; a failure during publication can leave
some complete files, without the final `d2r-seed: [OK]` marker. Consumers must
wait for that marker and validation of the entire generation. File publication
is atomic individually, not a transaction across the metadata/JSONL pair.
Validation failures should be inspected in a fresh generation directory.

### Persistent (keep) projects

`-k PROJ` uses `/tmp/opencode/ghidra-keep/PROJ/` and does **not** delete it at
the end. The first run imports + analyzes the binary and *saves the analyzed
program into the project*; every later `-k PROJ` run against the same binary
reopens the saved program and **skips auto-analysis** (PyGhidra checks
`shouldAskToAnalyze`), so repeated exports cost seconds, not minutes.
`-f` wipes the persistent project first to force a fresh re-analysis.

- One binary per project: the program is stored under its file name
  (`Game.exe`), so 1.14b and 1.14d need `-k game114b` / `-k game114d`.
- Projects live only under `/tmp/opencode/` (Ghidra rejects `.`-prefixed path
  elements, ruling out the `.t3` worktree). Never point anything at
  `~/GhidraProjects/agent.gpr` — the Ghidra MCP service owns that.
- Projects are locked while a JVM has them open: don't run two exports
  concurrently against the same `-k PROJ` (throwaway runs are always safe).
- `/tmp` is volatile: after a host reboot, rerun with `-f` to rebuild.

### JVM / runtime notes

- `MAXMEM` sets the JVM max heap (default 4g); use `MAXMEM=16G` for Game.exe.
- Ghidra 12.x runs Python scripts through PyGhidra (CPython3). Plain
  `analyzeHeadless` rejects `.py` post-scripts ("Ghidra was not started with
  PyGhidra"), so `run_headless.sh` launches the `pyghidra` headless CLI.
- The wrapper always passes `--verbose`: without it the CLI suppresses all
  console logging including script tracebacks.
- **The pyghidra CLI exits 0 even when the post-script raised.** Check both
  exporter success lines and the final `d2r-seed: [OK]` line, then validate
  the outputs. Process exit status and file existence alone are insufficient.

## export_meta.json schema

| field | type | notes |
| --- | --- | --- |
| `binary` | string | Imported file name (e.g. `Game.exe`). |
| `language_id` | string | SLEIGH language, e.g. `x86:LE:32:default`. |
| `compiler_spec` | string | e.g. `windows` (MSVC) or `borlanddelphi`. |
| `image_base` | int | Preferred image base, usually `0x400000`. |
| `function_count` | int | All recovered functions, thunks included. |
| `sections[]` | objects | `name, start, end, initialized, execute, write` (VA ints). |
| `exports[]` | objects | `name, address`. Ordinal-only exports appear as `Ordinal_N`. |
| `imports[]` | objects | `library, name, address` (EXTERNAL space) + `iat` — VA of the import slot in the binary (the qword call thunks jump through), or `null` for non-IAT (e.g. Delphi) imports. |
| `functions[]` | objects | `name, entry, size, calling_convention, parameter_count, is_thunk`. |
| `strings[]` | objects | `address, value`; defined strings ≥4 chars, cap 250000 (`strings_capped` flag). |

## export_pcode_jsonl schema (JSON Lines, one function per line)

Raw instruction-level P-code (`instr.getPcode()`), **not** decompiler p-code:
no SSA, hence no MULTIEQUAL/phi/INDIRECT bookkeeping. One line per non-thunk
function; same op schema as `build/fib_pcode.json`.

| field | notes |
| --- | --- |
| `name, entry, size, op_count` | function identity (Ghidra naming, VAs in bytes) |
| `ops[]` | flat op list `{pc, next, seq, op, inputs[], out[]}`; `pc`/`next` are the instruction VA range, `seq` is the op index within the function |
| `inputs[]/out[]` | varnodes `{space, offset, size}`; `space` ∈ register/unique/const/ram. Register varnodes carry `reg` (`"EAX"`, `"AL"`, `"CF"`, `"ZF"` …) via `Program.getRegister(vn)` — note `Program.getRegisterManager()` does **not** exist on Ghidra 12.1.4. In `const` space the offset IS the value. |
| `calls[]` | sorted, per-function-deduplicated target VAs of every direct `CALL` op (target = const/ram-space input, filtered to loaded memory) |
| `jumptables[]` | one entry per `BRANCHIND` op: `{pc, targets[], resolved}` — `targets` are the resolved target VAs Ghidra knows (jump-table / computed-flow references), possibly empty. Lifters must handle `resolved: false`. |
| `"PCODEFAIL"` | op emitted when p-code generation fails for an instruction (must trap loudly) |

## Validation results (2026-10-06/07, Ghidra 12.1.4, 10-core/62 GB host)

| binary | arch/cspec | funcs (non-thunk) | p-code ops | wall (first / reuse) |
| --- | --- | --- | --- | --- |
| fib.exe (1.5 KB, MSVC) | x86:LE:32 / windows | 2 | 81 | ~4 s / ~4 s |
| Game.exe 1.14b, original auto-analysis | x86:LE:32 / windows | 10,445 | 3,102,054 | 105 s / 6 s |
| Game.exe 1.14b, seeded canonical generation | x86:LE:32 / windows | 13,226 | 3,582,720 | 206 s complete seed run |

- Original row wall = import + auto-analysis + metadata export; "reuse" = later export against the
  same `-k` project (analysis skipped, program reopened). The p-code JSONL
  walk itself is ~128 s for Game.exe; `game114b_pcode.jsonl` is 693 MB.
- Earlier smoke runs, still valid: DSETUP.dll 13 s (199 funcs), rh.exe 2 m 16 s
  (9,328 funcs); artifacts `build/dsetup_meta.json`, `build/rh_meta.json`.
- Original Game.exe 1.14b meta: 10,517 functions incl. 72 thunks, 70 exports, 334
  imports (all with IAT slot VAs in 0x6cd000–0x6cd56c / `.rdata`, 15 DLLs),
  5,504 strings (cap not hit), `.text` 0x401000–0x6ccfff r-x.
- Original Game.exe 1.14b p-code: 0 PCODEFAIL, 54 distinct opcodes. BRANCHIND 619
  (508 with resolved jump-table targets — 3,646 targets total — 111 without,
  which the lifter must handle). CALLIND 3,732. Direct CALL 61,202 ops →
  43,180 per-function unique in-binary targets. 168 functions contain x87
  float ops (FLOAT_*, INT2FLOAT, FLOAT2FLOAT, TRUNC). Full histogram + top-20
  largest functions in the backed-up original `game114b_summary.txt`.
- Seeded metadata has 13,353 functions including 127 thunks. Seeded JSONL has
  13,226 unique non-thunk entries, 3,582,720 ops, zero `PCODEFAIL`, 717
  `BRANCHIND` sites (584 with targets, 133 without), 4,321 `CALLIND`, and
  73,812 direct `CALL` ops. The original summary is retained with the original
  export backups; the canonical summary now describes the seeded generation.
- `calls[]` is deduplicated per function; register varnodes carry `reg`
  (127 distinct names in Game.exe, incl. `AC`/`C0..C3` FPU regs, `AL/AX/…`
  sub-registers, all six x86 flags).

## Quality sanity check

- Register naming verified against all 1,419 named x86 registers: flags
  (`CF/PF/AF/ZF/SF/OF`) and sub-registers (`AL/AX`…) resolve via
  `Program.getRegister(vn)`; across fib.exe p-code it matches the
  (offset,size) register map on 99/99 register varnodes (mismatches are
  SLEIGH pseudo-registers like `contextreg` that never appear in p-code).
- fib.exe end-to-end (meta + JSONL): ops byte-identical to the previous
  `build/fib_pcode.json`, plus `calls` (direct targets) and empty
  `jumptables` (no switches in that binary). Smoke artifacts kept under
  `build/ghidra/fib_*_smoke.*`.
- All 334 Game.exe imports resolve to an in-binary IAT slot; all 61,202
  direct CALL targets land inside loaded memory.

## Known limitations

- Export ordinals are not in the JSON; ordinal-only exports are just
  `Ordinal_N` names (address is still correct).
- Thunks (`is_thunk: true`) keep Ghidra's `thunk_...` names or duplicate the
  target name; they overlap real function bodies — dedupe by entry before use
  (the JSONL export already skips thunks).
- `calling_convention` is often `unknown` for stripped binaries (original
  Game.exe 1.14b export: 10,071 of 10,517) — don't rely on it for the lifter.
- `parameter_count` counts defined parameters only (0 for varargs/undefined).
- rh.exe (Delphi) import entries resolve to library call-thunks and
  `imports[].iat` is null there — IAT slot VAs are an MSVC import-table thing.
- Project state lives in `/tmp` (see keep-projects above).

## Canonical artifacts and validation

The 2026-10-07 promotion reused the completed expensive seed pass under
`build/boot/`; no Ghidra analysis or lifting was repeated. The generated
`build/boot/seed_and_export.py` matched `boot_trace.py`'s template, and its
recovery-loop AST matched the tracked entrypoint. The actual seed ordering,
metadata/JSONL entry sets, names, sizes, op counts, sequential op indices,
summary counts, log success markers, and SHA-256 identities were checked.
These checks establish reuse of the validated generation, not a new full
Ghidra execution of the promoted orchestration and path-validation code.

Canonical paths are `build/ghidra/game114b_meta.json`,
`build/ghidra/game114b_pcode.jsonl`, and `build/ghidra/game114b_summary.txt`.
They reference complete copies under `build/ghidra/game114b_seeded/` named
`meta.json`, `pcode.jsonl`, and `summary.txt`. Treat the generation as immutable.
The lifter and dispatcher owners should consume these paths. Original exports
are retained under `build/ghidra/backups/game114b_unseeded_<UTC timestamp>/`.
`build/ghidra/game114b_seeded_promotion.json` records the exact backup paths,
source and backup hashes, byte counts, input image/script provenance, and
publication status. Promotion evidence is under `build/boot/pipeline_promoter/`.

For future promotions, prepare and validate a fresh generation first. Check
that canonical consumers are idle, retain the old files under ignored backup
paths, prepare temporary symlinks alongside the canonical files, then use
`os.replace` to publish each reference. Never truncate canonical exports in
place. Already-open readers retain their old files, but a reader opening the
metadata and JSONL across the switch could mix generations. If readers cannot
be coordinated, leave the canonical files alone and hand off both explicit
generation paths. A publication manifest with `mode: deferred` identifies
this case; do not infer successful canonical promotion from directory existence.

Run the following on the canonical generation. Each diagnostic gets its own
private output directory so it does not overwrite another owner's boot index
or orphan-pointer report.

```sh
python3 - <<'EOF'
import json
d = json.load(open("build/ghidra/game114b_meta.json"))
assert d["function_count"] == len(d["functions"])
assert all(i["iat"] for i in d["imports"]), "IAT slot VAs must resolve"
expected = {f["entry"] for f in d["functions"] if not f["is_thunk"]}
seen, ops, failures = set(), 0, 0
with open("build/ghidra/game114b_pcode.jsonl") as fh:
    for line in fh:
        f = json.loads(line)
        assert f["entry"] not in seen
        assert f["op_count"] == len(f["ops"])
        seen.add(f["entry"])
        ops += f["op_count"]
        failures += sum(o["op"] == "PCODEFAIL" for o in f["ops"])
assert seen == expected
assert (len(seen), ops, failures) == (13226, 3582720, 0)
print(len(seen), ops, failures, "OK")
EOF
python3 tools/recomp/boot_trace.py codeptrs --code \
    build/ghidra/game114b_meta.json priv/game/1.14b/PC/Game.exe \
    -o build/boot/pipeline_promoter/codeptrs/remaining.json
python3 tools/recomp/boot_trace.py index \
    build/ghidra/game114b_meta.json build/ghidra/game114b_pcode.jsonl \
    --exe priv/game/1.14b/PC/Game.exe -o build/boot/pipeline_promoter/index.json
python3 tools/recomp/boot_trace.py check build/boot/pipeline_promoter/index.json \
    metadata/boot/boot_path.toml --exe priv/game/1.14b/PC/Game.exe
python3 tools/ghidra/test_seed_inputs.py
python3 tools/repo_guard.py tree
```

The seeded relocation scan reports 5,973 eligible relocated slots, 72 targets
outside its approximate function spans, and 112 inside function bodies.
Boot validation passes 31 stages / 1,045 functions / 190 imports with zero
errors or warnings. The 72 residual targets were classified by the boot
architect as CRT assembly labels; this classification does not make them
dispatchable recovered functions. The tracked synthetic tests require no
Ghidra, game image, or generated artifacts.

## Candidate evidence and coverage limits

Relocation seeding is a recovery heuristic. A relocation records an address
adjustment; an address landing in executable memory is a candidate code
reference, not proof of a callable function boundary. Data-section pointers
can identify interior labels, switch targets, or assembly fragments. The
`--code` scan additionally requires aligned targets with recognizable preceding
padding/return bytes; valid unaligned or differently shaped entries can be
missed. Function-body membership is approximated by entry plus size, which
can misclassify noncontiguous Ghidra bodies. Residual counts describe this
scanner's candidate population, not all possible control-flow targets.

Keep candidate provenance separate from recovery evidence: seed-slot lists
record where candidates came from; Ghidra's function creation and flow
analysis describe what it recognized; metadata/JSONL validation proves export
consistency; boot-stage validation checks the selected static slice. These
checks are useful independently and none proves that every function or call
has been recovered. Zero `PCODEFAIL` means the exported instructions yielded
P-code, not that every reachable instruction was exported.

Computed relative jumps, relative offset tables, pointer arithmetic, tail
entrypoints, and assembly fragments may need later recovery from instruction
flows, cross-references, or observed dispatch traps. Unresolved indirect calls
and branches still require explicit handling in the lifter/dispatcher. Do not
treat coverage of relocated code pointers as a dispatch-completeness guarantee.
