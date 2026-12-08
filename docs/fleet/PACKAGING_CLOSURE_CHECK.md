# Packaging closure check — IP1 gameplay-input-generator package

Owner: `w34-commit-closure-check` (wave 34). Date: 2026-10-07.
Verdict: the three-file package is **commit-ready as an exact file set**
(file-disjoint, unregistered, guard-clean, drift 0 vs the W32 pins), with
**one inherited boot-lineage dependency that staging order must respect**:
the owner suite is 19/19 green only in trees that carry the boot lineage's
modified `boot_probe.c` parser; at a HEAD base exactly 2 schema-cross-check
tests fail. Details and evidence below.

## The package under check

`docs/fleet/INTEGRATION_PACKAGES_W32.md` IP1 gameplay trio
(w29-gameplay-scripts via the shared privatebuild history, §0):

| File | Git | sha256 (live, this check) |
|---|---|---|
| `tools/recomp/make_gameplay_input_plan.py` | ?? new | `837b20e22a9ae76f61297f664f5a0375866c326f5a066fce0b72565496450e25` |
| `tests/astra_wave29/test_gameplay_input_plan.py` | ?? new | `8717fcbc9f2035cf6ae40e467ada8624488ed3de3a82c54c07759578fd2f5920` |
| `docs/fleet/GAMEPLAY_INPUT_PLANS.md` | ?? new | `d0dc74be985cee886e698a86da245a8411fb8f36418591fb019701fb9964a84a` |

All three are byte-identical to the W32 package pins — **drift 0** since the
W32 snapshot. Re-hashed immediately before writing this doc.

## Method (read-only git, no production edits, disposable trees)

Snapshot base `80c922e556af` (unchanged), 397 dirty/untracked paths at
check time. Two temporary trees under `/tmp/opencode/w34-commit-closure-check/`
(read-only `git archive HEAD` + exact file copies; every one of the other
dirty paths — all active owners' files — excluded):

- **treeA** = HEAD tracked content + exactly the 3 package files.
  This is precisely what a package-only commit contains.
- **treeB** = treeA + the boot lineage's modified
  `platform/host/boot_probe.c` (live bytes `3e609b9a…`).

Tree contents were byte-verified (package hashes in treeA equal the live
pins; `boot_probe.c` in treeA equals HEAD `89b8d88d…`, in treeB equals live)
before every run.

## Results (exact commands and output)

```sh
# treeA (HEAD base + 3 package files) — the package-only-commit simulation
cd treeA && PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 -B \
  tests/astra_wave29/test_gameplay_input_plan.py
# → Ran 19 tests in 0.400s  FAILED (failures=2)
#   FAIL: test_schema_comment_and_commands_exist (...SchemaCrossCheckTests)
#   FAIL: test_bounds_and_key_names_exist (...SchemaCrossCheckTests)

# treeB (treeA + modified boot_probe.c)
cd treeB && PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 -B \
  tests/astra_wave29/test_gameplay_input_plan.py
# → Ran 19 tests in 0.402s  OK

# shared worktree (current dirty tree, parser present)
PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 -B \
  tests/astra_wave29/test_gameplay_input_plan.py
# → Ran 19 tests in 0.229s  OK

# doc ↔ CLI closure (treeB, the doc's exact regeneration recipe + table diff)
python3 -B tools/recomp/make_gameplay_input_plan.py --list
# → character-stats inventory-open-close npc-dialogue save-exit town-movement
python3 -B tools/recomp/make_gameplay_input_plan.py --out <run>/plans-none
python3 -B tools/recomp/make_gameplay_input_plan.py --prefix reload \
  --out <run>/plans-reload
# → all 10 sha256 in GAMEPLAY_INPUT_PLANS.md's frozen table: 10/10 MATCH

python3 tools/repo_guard.py tree        # clean — 0 violations
python3 tools/check_test_registration.py --candidate <each package file>
# → UNREGISTERED ×3 (expected; optional-lane registration is the
#   build-rules owner's decision)

# the committed gate (this package's companion checker)
PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 -B \
  tests/astra_wave34/test_packaging_closure.py
# → shared tree: Ran 7 tests in 0.470s  OK
# → treeA (HEAD base): Ran 7 tests  FAILED (failures=4), each naming the
#   dependency: 32 missing boot_probe.c schema pins, --input/--state-dir
#   missing from run_boot.py, owner suite gate 19-run/2-failures
```

## Minimal actual closure

**Package files (3)** — the complete commit set; nothing else is required to
avoid breakage (no tracked path references them; `docs/FLEET_WAVE29.md` and
the W32 package doc mention them but are themselves untracked).

**Inherited dependencies (not in the package — do not stage with it):**

| Dependency | State | Why the package needs it | Kind |
|---|---|---|---|
| `platform/host/boot_probe.c` | **M** (HEAD `89b8d88d…` → live `3e609b9a…`, 780+/51−), boot lineage sole owner (`w33-combat-observation`, IN PROGRESS, READY: none) | The owner suite's `SchemaCrossCheckTests` pins schema facts (`"scripted input (--input FILE)"`, `4096u`, `"%15s %95s %31s %1s"`, `0x8000u`, 14 command strings, 14 key names) that exist **only in the modified file — HEAD has no `input_load()` parser at all** | test-level: committed suite runs **17/19** until the parser commits |
| `tools/recomp/run_boot.py` | **M** (HEAD `32abda0d…` → live `3201ac3c…`), same owner | The doc's run recipe uses `--input`/`--state-dir`; HEAD's runner has neither. Nothing in the package executes the runner | doc-level only; becomes runnable when the runner commits |
| `build/privatebuild/gameplay-input-plans/run-f6q8aqir/`, `build/w24-world-play/run-3fneosm3/`, `build/w26-registry-reload/run-kwkc5589/` | gitignored, all exist today | Frozen outputs + provenance evidence referenced by doc/generator text | reference-only; dangle after `git clean build/`, no functional effect |

## Verdict for root — staging options

- **Option A — commit the 3 package files now.** Safe: file-disjoint from
  every tracked path, UNREGISTERED, guard-clean. The committed tree shows
  the owner suite at 17/19 (exactly the 2 schema-cross-check tests fail,
  nothing else affected) until the boot lineage's parser lands.
- **Option B — stage together with, or after, the boot lineage's
  `boot_probe.c` (+ `run_boot.py`) commit.** 19/19 immediately. This is the
  cleaner ordering and is what `tests/astra_wave34/test_packaging_closure.py`
  enforces: its schema/runner/gate tests stay green in either shared tree
  state today and fail with the dependency **named** (never a mystery) in a
  HEAD-base tree.

The committed checker (`tests/astra_wave34/test_packaging_closure.py`,
sha256 `27d748388b618c96fa047a0221db52f7802d3dda396fa6ba6998413fd5e4e82f`)
pins the package bytes, re-derives the doc's hash table through the
generator, checks every doc recipe flag, gates on the owner suite's
`Ran 19 tests … OK`, and pins the boot_probe schema facts. If a successor
legitimately edits a packaged file: re-run this checker + the owner suite,
then re-pin bytes/count deliberately.

## Limits

- Python-suite verification only: no C compilers run, no game run, no boot
  acceptance claimed or implied — the plans remain review-only metadata by
  design (`GAMEPLAY_INPUT_PLANS.md` §Limits).
- Snapshot valid at base `80c922e556af`, 2026-10-07, 397 dirty paths and
  moving; re-hash immediately before `git add`.
- Temp trees under `/tmp/opencode/w34-commit-closure-check/` are disposable
  evidence (every output is quoted above); no private helper state needs to
  survive this check.
- Nothing staged, committed, or cleaned; no `privatebuild` file touched (§0
  rule respected); no active owner's file read-modified or copied into any
  tracked path.
