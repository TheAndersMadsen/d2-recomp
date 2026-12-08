# Source-only smoke (w35-source-only-smoke)

Owner: `w35-source-only-smoke` (wave 35). Date: 2026-10-07.

A lightweight, explicit, curated smoke recipe that proves three existing
**stdlib-only tools** work from staged source **without the private game**:
no `priv/` access, no C compile step, no game run. It reuses the published
recipes and owner suites verbatim — this wave adds **zero new C fixtures**
and touches no tool owned by another agent.

## What is smoked (three curated items, reused commands only)

| Item | Tool | Owner suite | Reused recipe |
|---|---|---|---|
| gameplay input generator | `tools/recomp/make_gameplay_input_plan.py` | `tests/astra_wave29/test_gameplay_input_plan.py` | [GAMEPLAY_INPUT_PLANS.md](GAMEPLAY_INPUT_PLANS.md) |
| ownership index | `tools/fleet_owner_index.py` | `tests/astra_wave33/test_fleet_owner_index.py` | [OWNER_INDEX.md](OWNER_INDEX.md) |
| save fixture runner planning | `tools/run_fleet_fixture.py --list` | `tests/astra_wave26/test_run_fleet_fixture.py` | [FOCUSED_FIXTURES.md](FOCUSED_FIXTURES.md) |

The runner's real compile lanes are **out of scope here** (they need a C
compiler and the runtime sources; run them via `tools/run_fleet_fixture.py`
exactly as published in FOCUSED_FIXTURES.md). This smoke covers planning
(`--list`) plus the runner's own self-test, whose real-compile classes skip
cleanly when no compiler is on PATH.

## The smoke, in one command

`tests/astra_wave35/test_source_only_smoke.py` stages the exact dependency
manifest below from the **current worktree bytes** into a unique per-run
minimal tree (`build/w35-source-only-smoke/smoke/<UTCstamp>-<rand>/tree/`,
gitignored), then proves inside that tree:

1. **generator**: `--list` names exactly the five plans; regeneration into
   two independent output dirs is byte-identical across both prefixes; each
   `.meta.json` sha256 binds its script bytes; the owner suite passes
   (19 tests, OK) inside the staged tree;
2. **ownership index**: runs `--stdout` only (the tool writes nothing,
   snapshot-verified) over the staged tree with an authored synthetic
   manifest — absent paths are reported, never conflicts; the embedded
   roster contains no `priv/` path (the tool only stats listed paths, so it
   cannot scan `priv/`);
3. **fixture runner planning**: `--list` shows exactly the six regressions
   plus the labelled opt-in control; the runner self-test passes inside the
   staged tree;
4. **bounds**: the staged tree has no `priv/` and no `build/game/` at all
   and stays under 2 MiB — no all-tree copy, no private bytes.

A manifest file missing from the staging source is a named
**MISSING_DEPENDENCY** (the test skips naming the path and role) — it never
masquerades as a smoke failure, and missing private evidence is simply not
needed: the tree has no `priv/` and everything passes without it.

```sh
PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 -B \
  tests/astra_wave35/test_source_only_smoke.py    # → Ran 10 tests ... OK
```

## Exact dependency manifest (16 files)

Staged from the **current worktree (dirty, 405 moving paths)** at
2026-10-07 (re-pinned 20:18 UTC). This is an explicit staged-bytes claim,
**never** a "HEAD clean checkout" claim — see the dependency notes. A fresh
checkout that stages exactly these files (plus the directory scaffolding
`build/ docs/fleet/ docs/reversing/ platform/host/ tools/recomp/
tests/astra_wave26/ tests/astra_wave29/ tests/astra_wave33/`) gets a green
smoke; the smoke writes this table machine-readable as
`staged-manifest.json` in every run dir.

**Concurrent-edit note (observed live, why this section exists):** while
this doc was being written, the ownership-index owner's lineage
(`w35-owner-refresh` succession now in the embedded roster) edited both
`tools/fleet_owner_index.py` (`b6cfb77c…` → `4d0a3db4…`) and its self-test
(`00094acd…` → `31b9a80d…`, 25 → 33 tests, mid-flight). One smoke run
failed its live-vs-staged hash check because of exactly this; the check now
reports such cases as a named `STAGE_DRIFT` skip (re-run to re-pin), and
the pins below describe the bytes the final verified run staged.

**Packages (the curated items):**

| File | sha256 (live worktree) |
|---|---|
| `tools/recomp/make_gameplay_input_plan.py` | `837b20e22a9ae76f61297f664f5a0375866c326f5a066fce0b72565496450e25` |
| `tests/astra_wave29/test_gameplay_input_plan.py` | `8717fcbc9f2035cf6ae40e467ada8624488ed3de3a82c54c07759578fd2f5920` |
| `docs/fleet/GAMEPLAY_INPUT_PLANS.md` | `d0dc74be985cee886e698a86da245a8411fb8f36418591fb019701fb9964a84a` |
| `tools/fleet_owner_index.py` | `4d0a3db43742abe99a6bda4348992b8ea34e83dfe8fae6038d8ec687caac32db` |
| `tests/astra_wave33/test_fleet_owner_index.py` | `31b9a80d48dff427c2dccd8698cbbcbe31ed8ac37231ad0915fafce936a5c90d` |
| `docs/fleet/OWNER_INDEX.md` | `b2caccfacfe63a798885c73f40a40da5cf733b15e5ee72f0b480a3f0037ecee9` |
| `tools/run_fleet_fixture.py` | `4930d54c39ddac9e33f9b02c433b698a2c278edb2cec8967393e481975eece16` |
| `tests/astra_wave26/test_run_fleet_fixture.py` | `6c9c53b79cca2fa7260fc0c6893977ffded9a171509eb94f1513f2da5b5bfb10` |
| `docs/fleet/FOCUSED_FIXTURES.md` | `db970c0a6eed4d760e20ad073719fd44180af49d709fe3051391f97b644830b5` |

**Dependencies (needed by the packages, staged explicitly, not packages):**

| File | sha256 (live worktree) | Why |
|---|---|---|
| `platform/host/boot_probe.c` | `3e609b9a99b85952ad62d3ba5df3510f1b6bc97ad17e424a0d5aaae451a92c03` | **Modified** vs HEAD `80c922e` (HEAD git-blob `70ccd2ea…`): the gameplay owner suite's `SchemaCrossCheckTests` pin `input_load()` schema facts that exist **only in the modified worktree file**. Staging it is the explicit current-worktree claim; a HEAD-base tree fails exactly those 2 tests (w34-commit-closure-check evidence, reproduced independently there). Boot lineage owner: `w33-combat-observation`. |
| `docs/fleet/AUDIO_INTEGRATION_GAPS.md` | `0ca9127b56cd7779b642cbd5ea402642f03f747bc8e0f4d15a48ca21afb2434b` | published evidence doc pinned by the runner allowlist self-test |
| `docs/fleet/DISPATCH_INTEGRATION_GAPS.md` | `1ccdc46d0dbc979ac25d8b3dbc653fd39bb73c97580935ce6209e93116c5934d` | same; also the `dispatch-negative-remove` control's reference |
| `docs/fleet/SAVE_BOUNDARY_RESULTS.md` | `a88d5157a410def420b60389ce14ed23b0672d1d6ee2fe16409a53812db392c8` | same |
| `docs/reversing/D2S_INITIAL.md` | `c9ed7f38c6064da3c469413278dfa1b374f5e89210dec1d6fc8b4916e3f3c4f4` | same |
| `docs/fleet/CINE_FRAME_COPY.md` | `b8e516e6ce6a0f91096d6e3fea805887365976ea27da2ee37645ae0eb2bd19de` | same |
| `docs/fleet/CINE_FRAME_SESSION.md` | `42190d0f9a62dbd8315053bb5a0e736055f395097b57b905d134c8aec624c7cb` | same |

Deliberately **not** staged: `tools/recomp/run_boot.py` (also Modified, but
doc-level only — nothing in the smoke or the packages executes the runner).

## Executed verification (2026-10-07, this worktree)

```text
$ PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 -B \
  tests/astra_wave35/test_source_only_smoke.py
run dir: build/w35-source-only-smoke/smoke/20261007T201846Z-d6caa3
... (10 tests: manifest ×2, gameplay ×3, ownership index ×2,
     fixture runner ×2, bounds ×1)
----------------------------------------------------------------------
Ran 10 tests in 2.998s

OK
```

Run dir contents: staged tree = the 16 manifest files + `staged-manifest.json`
(500 KiB total including the in-tree regeneration outputs); staged bytes
match the recorded manifest (sha256-verified per file by the smoke itself).

The three owner suites in the current worktree (the reused recipes, run
unmodified):

```text
$ PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 -B \
  tests/astra_wave29/test_gameplay_input_plan.py
Ran 19 tests in 0.298s
OK

$ nice -n 10 python3 tests/astra_wave33/test_fleet_owner_index.py
Ran 25 tests in 0.011s
OK
# (20:13 UTC snapshot. At ~20:17–20:19 UTC the ownership-index owner's
# lineage edited tool + self-test mid-flight — see the concurrent-edit
# note above; their suite is temporarily red in the shared tree while
# they work. This smoke does not run their suite: it exercises the tool
# CLI directly and passed 10/10 against the new bytes at 20:18:46Z.)

$ nice -n 10 python3 tests/astra_wave26/test_run_fleet_fixture.py
Ran 31 tests in 2.140s
OK
```

Planning commands (no compiler touched):

```text
$ python3 tools/run_fleet_fixture.py --list
audio  (link set: docs/fleet/AUDIO_INTEGRATION_GAPS.md)
cine-frame-copy  (link set: docs/fleet/CINE_FRAME_COPY.md)
cine-frame-session  (link set: docs/fleet/CINE_FRAME_SESSION.md)
dispatch  (link set: docs/fleet/DISPATCH_INTEGRATION_GAPS.md)
dispatch-negative-remove  (link set: docs/fleet/DISPATCH_INTEGRATION_GAPS.md)  [EXPECTED-FAIL control, opt-in only]
initial-save  (link set: docs/reversing/D2S_INITIAL.md)
save-boundary  (link set: docs/fleet/SAVE_BOUNDARY_RESULTS.md)

$ python3 -B tools/recomp/make_gameplay_input_plan.py --list
character-stats inventory-open-close npc-dialogue save-exit town-movement
```

Guard:

```text
$ python3 tools/repo_guard.py tree
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

The gameplay trio hashes equal the W32 IP1 package pins recorded in
[PACKAGING_CLOSURE_CHECK.md](PACKAGING_CLOSURE_CHECK.md) — drift 0.

## Limits (explicit non-claims)

- **No HEAD-clean-checkout claim.** Everything is staged from the dirty
  current worktree; the one Modified dependency (`boot_probe.c`) is named
  above with its HEAD/live distinction. What a *pure* HEAD checkout can
  expect is already measured by w34: the gameplay suite is 17/19 there
  (exactly the 2 schema-cross-check tests), and this smoke's generator
  planning (`--list`, deterministic regeneration, index, `--list` planning)
  does not depend on the parser.
- **No private evidence needed or scanned.** The staged tree contains no
  `priv/` directory; the index tool runs `--stdout` only and its roster
  lists no `priv/` path; the generator's only `priv` mention is its
  *output* allowlist, and the smoke points `--out` inside the staged
  `build/` only. Missing private evidence is therefore not a failure here —
  it is absent by construction.
- **No C compile, no game run, no boot, gameplay, save, device or parity
  acceptance** of any kind follows from this smoke. Real published lanes
  remain exactly those in FOCUSED_FIXTURES.md, run by their own tool.
- **No active-owner mutation.** The acceptance index, progress gallery,
  public-header checker, Makefile/`check_all.sh`, and every agent's
  status/outbox/doc are only ever read. All smoke outputs live under
  `build/w35-source-only-smoke/` (gitignored, unique per run).
- The 16 sha256 pins above describe the final verified run's staged bytes
  (2026-10-07 20:18 UTC); owners who legitimately change a pinned file
  should re-run the smoke (it re-derives and re-records the manifest each
  run) and re-pin deliberately.
