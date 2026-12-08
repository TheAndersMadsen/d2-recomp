# w23-overlay-build

STATUS: done for the opt-in manifest build-input implementation and authored
verification. READY TO COMMIT. No real-game rebuild or canonical promotion.

Read FLEET.md, fleet/README.md, FLEET_WAVE23.md and w19-world-target,
w20-world-state2, w21-world-inputs and current w22-world-unit status/outbox.
The existing repeatable --supplement option was retained; the new strict
--supplement-manifest option supplies a complete explicit supplement list.
Default gap inclusion and legacy flags remain compatible. No mutable-directory
search, broad recovery or silent canonical replacement was added.

Manifest mode pins base export, metadata, exact image, PE identity, supplement
hashes and exact entry inventories, and descriptive/hash-bound evidence files.
It validates and consumes private copies, deduplicates identical file bytes in
first-seen order, and rejects internal duplicate entries and existing lifter
entry/instruction-start ownership collisions. Build reports include original
and resolved paths, hashes, manifest identity and per-row duplicate decisions.
Jump tables/alternate seeds preserve the existing lifter merge semantics.

FILES / exact READY TO COMMIT:
- tools/recomp/build_game.py
- tools/recomp/test_build_game.py
- docs/reversing/BUILD_GAME.md
- docs/fleet/status/w23-overlay-build.md
- docs/fleet/outbox/w23-overlay-build.md

VERIFY actually run:

84 inputs frozen with source-before/copy/source-after SHA256 equality into
`build/w23-overlay-build/run-t2mk2l3p/frozen/`; manifest `inputs.json` beside it.
Only authored fixtures; one compiler at a time under nice10. Test fixture roots
are unique directories under this agent's ignored build tree. Exact log:
`build/w23-overlay-build/run-t2mk2l3p/tests.log`.

```sh
nice -n 10 python3 -B build/w23-overlay-build/run-t2mk2l3p/frozen/tools/recomp/test_build_game.py
```
Actual output tail:
```text
----------------------------------------------------------------------
Ran 26 tests in 2.655s

OK
```

Includes actual synthetic manifest archive generation with zero warnings,
base and supplementary dispatch preservation, wrong image/base/meta/supplement/
evidence hash rejection, PE identity mismatch, inventories, duplicate file
aliases, distinct-file collisions, instruction overlap, duplicate records,
source mutation after validation, seed metadata, CLI conflicts and explicit
legacy-default compatibility. Existing compiler cache/proof tests also pass.
No claim of recovered real-code semantics follows from authored fixture tests.

```sh
python3 -B tools/repo_guard.py tree
```
```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

```sh
git diff --check -- tools/recomp/build_game.py tools/recomp/test_build_game.py docs/reversing/BUILD_GAME.md docs/fleet/status/w23-overlay-build.md docs/fleet/outbox/w23-overlay-build.md
```
Result: rc0, no output.

Orchestrator re-run commands: the focused frozen test command above, or
`nice -n 10 python3 -B tools/recomp/test_build_game.py` for a fresh current-tree
check; repo_guard and scoped diff check above. No git writes, delegation,
installations, schedules, canonical writes or peer-owned source edits.
Inherited dirt preserved. Aggregate make poc/test/runtime remains root/aggregate
owned; not run here because shared outputs are outside this task's authority.

PROPOSALS: root/world owner may author a private manifest from reviewed, frozen
acceptance artifacts before a future authorized rebuild. Include canonical gaps
explicitly and all separately accepted overlay groups. Full CLI/schema delivered
through this agent's outbox. Keep the world owner's retained frozen lifter;
current live CPU/lifter integration requires its own acceptance.

NEXT: world owner adopts the CLI in a future private authorized rebuild and
checks accepted coverage before any canonical promotion. No actual manifest for
pending w22 recovery was generated or accepted by this agent.

Limitations: baseline 15/46 reviewed targets recovered, native menu/hero/initial
save evidence inherited; no world frame. No guest-resume, Apple launch,
multiplayer or new boot claim. Manifest evidence hashes are identity/provenance
checks, not a semantic verifier or trust signature. Only instruction starts,
not arbitrary byte-range overlap, follow the lifter's collision contract.
