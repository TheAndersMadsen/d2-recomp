# w24-overlay-manifest

STATUS: done for the explicit supplement-manifest generator, authored synthetic
suite and the one bounded current-canonical-facts check. READY TO COMMIT.
No canonical mutation, no rebuild, no relift, no acceptance decisions.

Read FLEET.md, fleet/README.md, FLEET_WAVE24.md, w23-overlay-build
status/outbox and docs/reversing/BUILD_GAME.md. Deliverable:
`tools/recomp/make_recovery_manifest.py` authors schema-version-1 supplement
manifests for `build_game.py --supplement-manifest` from explicitly named
inputs only — base pcode/meta/image are required flags, every recovery group
is an explicit repeatable `--recovery DIR`, and nothing scans
`build/game/recovery` (an unlisted sibling is never included; tested). Listing
a directory is the operator's acceptance declaration; the tool records
identity and never infers acceptance.

Guarantees implemented and tested: per-file SHA256 for decoded supplement and
recovery evidence (`recovery.json` or `--evidence DIR=PATH` override), exact
function-entry inventory parsed with the consumer's JSON/JSONL rules, PE
identity read from the image, repeated-entries and distinct-file entry
collisions rejected, canonical gaps preserved as first row (`--gaps` default
`build/ghidra/game114b_gaps.jsonl` when present, `--no-gaps` to omit),
deterministic first-seen dedupe of identical decoded bytes, drift stop
(every input re-hashed before any write; drift aborts with no output),
output confined to ignored `build/`, timestamp-free byte-reproducible
documents with identical-rewrite confirmation, and a `*.report.json` sidecar
freezing all input hashes. Optional `--check-base-pcode` parses the full base
export for exact base-overlap checking. Finding: a meta-based overlap check
would be wrong — gap entry 0x690fbd is listed in meta but not exported by the
pcode, so the consumer's `merge_supplement` stays the base-overlap authority.

FILES / exact READY TO COMMIT:
- tools/recomp/make_recovery_manifest.py
- tests/astra_wave24/test_recovery_manifest.py
- docs/fleet/RECOVERY_MANIFEST.md
- docs/fleet/status/w24-overlay-manifest.md
- docs/fleet/outbox/w24-overlay-manifest.md

Ignored artifacts (not committed): `build/w24-overlay-manifest/` — synthetic
test fixture trees, `run-canonical-check/` with freeze-before/after.json,
both generated manifests plus reports, and the consumer-check drivers.

VERIFY actually run:

```sh
nice -n 10 python3 -B tests/astra_wave24/test_recovery_manifest.py
```
Actual output:
```text
Ran 16 tests in 0.060s

OK
```
Authored fixtures only (one-function PE/P-code base, authored gap export,
authored recovery groups under unique `build/w24-overlay-manifest/tests/`
dirs); no game bytes; several tests validate generated manifests through the
real `build_game.load_manifest_inputs` consumer without lifting/compiling.
Covers: schema + consumer acceptance, byte-identical regeneration
(idempotent rewrite + equal-depth sibling), report hash freeze, drift-stop
aborts with no output, consumer rejects post-generation mutation, no
discovery of unlisted siblings, recovery-argument validation, nothing-to-pin,
build/-confinement of --out, identical-bytes dedupe first-seen, distinct-file
entry collision, repeated entries in one export, base-export entry overlap
(consumer rejection + opt-in early check), --no-gaps, missing gaps file,
description/evidence overrides.

Bounded current-canonical-facts check (one run, read-only, no canonical
mutation, no relift — consumer freeze-copy + hash/identity/inventory + merge
only; 18 inputs frozen before and after with zero drift):

```sh
python3 -B build/w24-overlay-manifest/run-canonical-check/freeze.py before
nice -n 10 python3 -B tools/recomp/make_recovery_manifest.py --pcode \
  build/ghidra/game114b_pcode.jsonl --meta build/ghidra/game114b_meta.json \
  --image priv/game/1.14b/PC/Game.exe \
  --gaps build/ghidra/game114b_gaps.jsonl \
  --recovery build/game/recovery/w19-input-state-0 \
  --recovery build/game/recovery/w20-input-state-2 \
  --recovery build/game/recovery/w21-input-state-1 \
  --recovery build/game/recovery/w21-input-state-3 \
  --recovery build/game/recovery/w21-input-state-4 \
  --out build/w24-overlay-manifest/run-canonical-check/supplements-five.json
nice -n 10 python3 -B build/w24-overlay-manifest/run-canonical-check/check_consumer.py
python3 -B build/w24-overlay-manifest/run-canonical-check/freeze.py after
```
Actual outputs:
```text
manifest: .../run-canonical-check/supplements-five.json (7813 bytes, rewritten)
rows: 6 unique supplements, 0 deduplicated, 5 explicit recovery groups, gaps pinned
supplements-five.json: schema=1 rows=6 unique_supplements=6 row_entries=222 module_functions=13448 consumer_load_seconds=27.8 manifest_sha256=ef2fcaaef7bf46a431e230f8103349b0a3886210ea71b79729f4c21e35b82e1b
supplements-world-seven.json: schema=1 rows=8 unique_supplements=8 row_entries=231 module_functions=13457 consumer_load_seconds=29.6 manifest_sha256=914eda22b8cf05c1aaa3ac9d7d6381b849954039f286ceba4014953035143ac6
CONSUMER CHECK OK (no lift, no compile, no canonical writes)
freeze-after: 18 inputs -> freeze-after.json
drifted inputs: none — all 18 frozen inputs identical before/after
```
Regeneration to the same destination reported `identical rewrite` with
matching SHA256. `supplements-world-seven.json` additionally pins the two w22
groups exactly as the w22-world-unit outbox instructs for future
regeneration; module totals 13,448 / 13,457 = base 13,226 + 207 gaps + 15
(five groups) [+ 9 w22 entries]. No acceptance claim is made for either list.

```sh
python3 -B tools/repo_guard.py tree
```
```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

```sh
git diff --check -- tools/recomp/make_recovery_manifest.py tests/astra_wave24/test_recovery_manifest.py docs/fleet/RECOVERY_MANIFEST.md docs/fleet/status/w24-overlay-manifest.md docs/fleet/outbox/w24-overlay-manifest.md
```
Result: rc0, no output.

Orchestrator re-run commands: the test command above (fast, hermetic),
repo_guard and the scoped diff check; optionally re-run the two generator
commands (byte-identical rewrite is expected and self-checked) and
`check_consumer.py` (~30s per manifest, nice10, no compiler use). No git
writes, installs, delegation, schedules, canonical writes or peer-owned file
edits. Inherited dirt preserved. Aggregate make poc/test/runtime untouched —
no shared-source or Makefile changes were made or needed.

PROPOSALS: none required. Optional (owners' discretion): w21-aggregate may add
`$(PYTHON) tests/astra_wave24/test_recovery_manifest.py` to `test-recomp`;
w23-overlay-build may reference docs/fleet/RECOVERY_MANIFEST.md from
BUILD_GAME.md as the supported manifest authoring path. The world owner picks
between the five- and seven-supplement manifests when authorizing a rebuild.

NEXT: world/canonical owner selects a manifest at an authorized rebuild;
future acceptance of new groups is one extra explicit `--recovery` argument,
with drift detectable against `freeze-after.json` hashes.

Limitations: identity/provenance validation only — not a semantic verifier or
trust signature; successful validation does not renew boot/oracle/whole-image
proof or authorize canonical promotion. Baseline inherited: 15/46 reviewed
targets, native menu/hero/initial-save evidence only; no world frame, no
guest resume, Apple launch, multiplayer or new boot claim. Manifest row paths
are relative to the manifest directory, so documents resolve within the same
build/ tree.
