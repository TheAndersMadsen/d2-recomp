# w36-milestone-combat

STATUS: DONE — terminal w31 milestone narrative updated with the root-verified
Blood Moor transition and single bounded combat kill. Read-only consolidation
task: no code changes, no boots, no artifact generation, no git writes. No
applicable AGENTS.md was found in the repository or ancestor directories.

## Current task

FLEET_WAVE36 mission: update `docs/fleet/VERIFIED_MILESTONES.md` (sole owned
file) from the terminal [w32-bridge-exit](w32-bridge-exit.md) and
[w33-combat-observation](w33-combat-observation.md) statuses and the exact
sealed verify logs they cite; remove obsolete "no area/combat yet" claims;
keep the kill bounded and keep the combat-save reload UNVERIFIED (root has
not accepted the new w36 combat-reload evidence); add the frozen-aggregate
vs current-mutable-tree separation; no completion percentage.

**State: complete; READY TO COMMIT below.**

## What changed in the owned file

- Header: retitled "waves 31–33 combat chain"; provenance names w32/w33
  statuses and both verify logs; ownership updated to the wave-36 roster —
  w36-combat-reload sole boot/canonical (w32-bridge-exit → w33-combat-
  observation → w36-combat-reload), build rules w36-build-frame-lanes,
  winshim retained by w35-thread-membership, Apple CMake retained by
  w28-identity-repair ([FLEET_WAVE36](../../FLEET_WAVE36.md)).
- Milestone 1 (w29 town runs): the closing "no area-exit or combat claim"
  now reads as historical to that wave and points at milestones 7/8.
- Milestone 4: now "Frozen aggregates" — keeps the wave-25 baseline
  (103 PASS / 0 FAIL / 2 INCOMPLETE, 105 rows) and adds the current frozen
  aggregate `build/privatebuild/aggregate/20261007T193307Z-cvv62sc3`
  (**117 PASS / 0 FAIL / 4 INCOMPLETE**, 121 rows; the four INCOMPLETE rows
  are `test-save-header` and `test-d2s-bundle` ×2 compilers, structural
  exit-0 skips), with an explicit frozen-hashed-sources vs live-tree
  separation (wave-34 media-lane registration and wave-35/36 work join the
  next aggregate). Still no completion percentage.
- New milestone 7: Blood Moor transition — three bounded no-source-change
  boots; two preserved level-1 failures; `exit-route-f1rfnj5v` crosses
  level1 (4999,4244) → level2 (5019,4245), final (5038,4246), same
  player/path/owner, observer chain Path+0x1c → active room+0x10 → generated
  room+0x58 → level+0x1d0; exact crossing tick not sampled; three real
  captures linked; strict false solely guest-exit; registry9/save seals
  unchanged.
- New milestone 8: one bounded combat kill — `observe-0xvelqfy`; target
  type1/id14/class5 unit7d8a4b00/path7e51e800/statlist7cdd3380 (Zombie/
  Undead); health 32768/32768 → 11776/32768 → getter-defined zero, mode12
  corpse; player attack mode7, 55/55 after; resaved SaveHero 985 bytes with
  stat13 experience 0 → **33**, all prior stats unchanged, GCC/Clang 12/12
  full parses + byte-exact roundtrips; five real captures linked; scope
  limited to one kill in one run — no death tick, no absolute damage, no
  reload, no general combat acceptance. Root verified this milestone; the
  reload successor (w36-combat-reload) is **not accepted yet** and the
  document says so explicitly.
- "Explicitly not yet verified": obsolete "Combat and area transition /
  w31-town-exit" bullet removed and replaced with a combat-persistence
  bullet (reload unverified/not accepted); audio/cine bullets refreshed to
  the wave-34 lane registrations (focused owner proof, not yet aggregate
  rows) and wave-36 cine work in flight.
- "Strict guest exit": extended with the five w32/w33 boots — all
  ExitProcess(0), 0 unresolved, strict false solely `status guest-exit`;
  semantics unchanged since w24.
- Closure/edits/commits section: w32/w33 byte-for-byte closure copies with
  16 recorded live-drift paths adopted none; private read-only observers
  only; commit state phrased as of last update.
- Footer verification section now names this task's checks.

## Last verified results (commands + key output)

All read-only, run from repo root:

1. `python3 tools/check_doc_links.py` → `scanned: 1303 files (683 markdown,
   367 C/H); 912 links/references checked; ok: 485 … broken: 1 … skipped
   private evidence paths (gitignored, by policy): 35`. The one broken link
   is `docs/BUILD.md:383 (../FLEET_WAVE36.md) — target does not exist`,
   pre-existing in a file owned by w36-build-frame-lanes (proposal sent;
   not mine to edit). No broken link in VERIFIED_MILESTONES.md itself.
2. Existence check of every `../../build/...` target cited by the document
   (stdlib script over the doc's links) → `33 unique build/ evidence
   targets cited, 0 missing` (all w32/w33 runs, captures, verify logs and
   both aggregate dirs resolve).
3. `python3 tools/repo_guard.py tree` → `repo_guard: clean — no Blizzard
   binaries/assets tracked (0 violations)`.
4. Aggregate recount from the frozen summary itself:
   `awk -F'\t' 'NR>1 {print $3}' build/privatebuild/aggregate/20261007T193307Z-cvv62sc3/summary.tsv | sort | uniq -c`
   → `117 PASS`, `4 INCOMPLETE` (0 FAIL, 121 rows incl. header).
5. Sealed verify logs read verbatim (tails):
   - `build/w32-bridge-exit/verify-final.log` ends
     `PASS EXACT TRANSITION level1 (4999,4244) -> level2 (5019,4245); final (5038,4246) level2; same player/path/owner`
     and every run line carries `strict false solely guest-exit`.
   - `build/w33-combat-observation/verify-final.log` ends
     `PASS Blood Moor target type1/id14/class5 same unit/path/stat owner: health32768 ->11776 ->0, mode12 corpse; player attack mode7; persisted experience0 ->33`
     plus `PASS both bounded runs sealed; validated observation prerequisite
     and one deliberate combat kill; no further boot`.

No evidence directory was written to, no seal regenerated, no capture
touched; the w31 narrative sections that were already correct are preserved
inherited text.

## READY TO COMMIT (root alone)

- docs/fleet/VERIFIED_MILESTONES.md
- docs/fleet/status/w36-milestone-combat.md
- docs/fleet/outbox/w36-milestone-combat.md
- outbox/w36-milestone-combat.md (mirror of the outbox entry; brief named
  this path writable)

Reverify with: `python3 tools/check_doc_links.py` (expect the single
pre-existing docs/BUILD.md broken link only), `python3 tools/repo_guard.py
tree`, and the 33-target existence recount above.

PROPOSALS: docs/BUILD.md:383 link fix (owner w36-build-frame-lanes) — see
outbox. NEXT: fold milestones 7/8 into the w36 acceptance/gallery owners'
work only after root accepts w36-combat-reload's session-reload evidence;
then the combat-persistence bullet can move from "not accepted" to its
actual verified scope.
