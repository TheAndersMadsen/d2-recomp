# Exact five-table bundle: current-core synthetic acceptance

The exact five tables in `metadata/assets/d2s_114b_tables.json` pass the
current `d2r_d2s_parse_ex` unknown-item policy with independently derived
traits for all 659 item codes. GCC and Clang each pass **81,921 checks,
zero failures**, both plain and with ASan/UBSan. This is real-table plus
synthetic-save coverage, **not real game-save compatibility**.

Owner: w23-save-bundle. Verified 2026-10-07. The test is
`tests/astra_wave23/save_bundle_test.c`; all tables, generated expected
arrays, source snapshots, compiler outputs and evidence remain under the
ignored `build/w23-save-bundle/` directory.

## Identity and frozen inputs

Read the full w22-table-five, w20-table-compat and w21-save-policy-check
reports and their supporting tests. Wave20's 659-item / 9888-check result
was on the preceding core. Wave21's 199/139/119 baseline and 45 negative
checks used authored tables; those suites are not claimed as fresh runs
here. The current save sources match the hashes published by wave21.

The manifest's five table names, sizes and SHA256 values were checked
before copying the existing private wave20 `existing-tables` bytes into
`build/w23-save-bundle/run-d0ab2mii/tables/`. This is exact byte identity
with the manifest, not a fallback selection or substitution for malformed
1.14d intake data. The actual local target executable was independently
read and matched against its manifest size and SHA256. The same checks
run before every compilation sequence; live target, manifest and save
sources are rehashed at completion.

Same-installer membership and executable equality are inherited from the
[wave22 provenance audit](D2S_114B_TABLE_MANIFEST.md). No installer extraction
or publisher-authenticity audit was repeated in this lane. All five table
hashes are in the [manifest](../../metadata/assets/d2s_114b_tables.json).

Frozen hashes for this run:

```text
e1568a975fabf6eb0d729267f9af5fa21934af06a4febf1707405ab20d817a17  metadata/assets/d2s_114b_tables.json
4f58604dfbb8542de539e3c38f3eeba8ea3b8c504878efdb9fc9d08aa5f71894  runtime/src/d2s.c
7bf23d3f8d619b12659dc70d62bfa832df508a4929b154ff6de17ddf9264a728  runtime/src/d2s_itemdb.c
d194ab8a0a6f9260429a120b7ea92d80c691d208577bdc473703ed308f26ebf2  runtime/include/d2r/d2s.h
7c6e5a76c48bdd96432cb69b6ccf55d8efe8e5904811a31353327ad7469a08ac  runtime/include/d2r/d2s_itemdb.h
c5d025a48cf8d449918ea787907ea6904a9b86cfa768a97d7f84f583ba82a93c  tests/astra_wave23/save_bundle_test.c
```

## Independent oracle and bounded coverage

The private Python stdlib verifier reads the exact TXT bytes with
`csv.DictReader`, tab delimiters, `QUOTE_NONE`, Latin-1 decoding, stripped
fields, and skips empty-key / Expansion marker rows. It does not call the
runtime database to obtain expected values. Armor/weapon traits come from
table membership; stackability comes from the row's `stackable` field;
tome membership uses the two format-defined tome codes. Quest inheritance
is computed as a fixed-point set: start with `ques`, then repeatedly add
types whose Equiv1 or Equiv2 is already in the set. Either item type field
can supply the quest trait. This differs from the runtime's lookup/traversal
and the earlier wave20 per-code graph walk.

The oracle asserts unique codes, valid type references and table totals:
202 armor, 306 weapons, 151 miscellaneous items, 98 types; 46 stackable,
2 tome and 27 quest codes. It generates `expected.inc` only inside a fresh
private run directory: an array of `{code, {armor, weapon, stackable, tome,
quest}}` entries consumed by the authored C harness. The stat schema loads
from the fifth table with span 359. No game-derived array is published.

Coverage in each of the four compiler/mode lanes:

- All 659 direct lookups and space-padded lookups match all five independent
  traits.
- Each code is serialized as an extended normal-quality record, both as a
  top-level item and as a socket child, in main, corpse, mercenary and
  golem containers: **5272 known-code synthetic documents**. Socket cases
  include a known companion parent. Policy-on parsing verifies counts,
  item code, every applicable trait field/value and socket parent index;
  every successful document reserializes byte-exactly.
- Each of four containers receives an unknown top-level item, an unknown
  socket child under a known parent, and an unknown parent with a known
  child: **12 negative documents**. The unknown code is first proved absent
  from the actual database. All reject with `ERR_UNKNOWN_ITEM`, with both
  strict-header settings. Counted callbacks prove rejection stops at the
  offending code: one lookup for unknown top-level/parent, two for child.
  Error documents remain safely freeable, including a second free.
- Both `parse_ex(flags=0)` and the legacy `parse` entry point accept and
  roundtrip those negative documents byte-exactly; explicit fallback checks
  also verify the selected container, unknown code and socket link.

Fixtures are constructed in memory with deliberately bounded synthetic
values and checksum validation enabled. No real save is opened or written.
Trait expectations are independent; serialization and parsing still share
the runtime implementation, so this is not an independent game-format oracle.
The unusual combinations used for coverage need not be legal game items
(for example every known code is exercised as a golem socket child).

## Reproduce and actual output

From this worktree root, run:

```sh
python3 build/w23-save-bundle/verify.py
python3 tools/repo_guard.py tree
```

The verifier uses the frozen input directory named by its own `current`
file, checks it against the live manifest/target/core, and creates a unique
`verify-*` directory. It reads the published harness. Source drift fails
explicitly rather than silently rerunning on a different implementation.
It pins the exact 81,921-check success line. Full compiler commands,
stdout/stderr, exit codes and binary hashes are in `results.json`;
`inputs.json` includes table, oracle, verifier, source and header hashes;
`drift.json` records the final checks. The private verifier and its initial
inputs must be retained for this command; a clean checkout alone cannot
run this asset-dependent test. It is not registered in default CI.

Compiler flags are C11 `-Wall -Wextra -Werror`; sanitizer lanes additionally
use `-O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined`.
`ASAN_OPTIONS=detect_leaks=1:halt_on_error=1` and
`UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1` are set for execution.
One `nice -n 10` compiler runs at a time. The C draft passed all four lanes
before publication outside `build/`; the published file was then verified
again with pinned counts.

Actual output, omitting only expanded compiler/execution command lines:

```text
Manifest target and tables: 6/6 size + SHA256 match
Independent oracle: 659 codes, 98 types; armor/weapon/stackable/tome/quest = 202/306/46/2/27
save_bundle: 659 items, 81921 checks, 0 failures
save_bundle: 659 items, 81921 checks, 0 failures
save_bundle: 659 items, 81921 checks, 0 failures
save_bundle: 659 items, 81921 checks, 0 failures
Frozen input drift: 0; live source/manifest/target drift: 0
VERIFY: PASS (gcc/clang plain + ASan/UBSan)
Evidence: /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w23-save-bundle/verify-igaolc_g
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Order: gcc plain, gcc sanitized, clang plain, clang sanitized. No warnings
or sanitizer diagnostics. Full transcript: `build/w23-save-bundle/verify.log`.
Draft evidence: `verify-kbu1ckjt/`, also passing.

## Limits and handoff

No runtime changes or runtime manifest enforcement were introduced. The
manifest still accurately records its historical wave22 limitation; its
owner can add this bounded current-core result without replacing history.
The separate incomplete 1.14d delta chain remains unresolved and unused.
BIN/TXT equivalence, full-install validity and retail authenticity are not
established by these checks.

No real game-produced save, arbitrary quality/property combination,
modded schema or import/export application flow was validated. The
765-byte minimum and unsupported 335-byte initial-save format remain
unchanged. A read-only, consented corpus of full game-produced saves is
still needed before claiming real-save compatibility.

Inherited dirt was preserved. No git writes, shared build outputs,
installations, delegation, schedules, boots, recovery runs or user-save
writes occurred. `make poc test runtime` was not run because aggregate
verification belongs to its owner and this lane forbids shared outputs.
Only the owned test, acceptance report, status and outbox were published.
Native boot/menu/hero/save and 15/46 reviewed targets remain the reported
frontier; no new world frame, guest resume, Apple launch or multiplayer
claim. w22-world-unit retains exclusive boot ownership.
