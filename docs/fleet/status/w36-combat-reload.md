# w36-combat-reload

STATUS: DONE / TERMINAL — one bounded fresh-session reload of the sealed w33 COMBAT output establishes live XP33 and re-saved XP33 for SaveHero. No further boot planned. No general persistence or combat-system acceptance claim.

## FILES

Ready to commit (root only):
- docs/fleet/status/w36-combat-reload.md
- docs/fleet/outbox/w36-combat-reload.md

Private evidence/scripts only: build/w36-combat-reload; immutable run reload-sh4st9x9. No shared production, boot_probe, run_boot, build rules, canonical, git, installation, schedule or agent changes. Inherited shared changes preserved. Derived game bytes remain private under build. No aggregate tests run, as instructed.

## Actual reload / save evidence

Source: build/w33-combat-observation/observe-0xvelqfy/frozen/build/state. All eight files, including registry, copied byte-exact into both fresh replay-input and session state before boot. Fresh output: build/w36-combat-reload/reload-sh4st9x9/frozen/build/state. Source remains sealed and unmodified.

Actual character-list capture identifies SaveHero, level1 Barbarian expansion character. Read-only live observations:
- loaded-world, present762: XP33, class4/id1, unit7e1c2500, path7edf6c00, statlist7e1b6300, level1 Rogue Encampment, tile4873,4228.
- reload-stable, present822: same identity/ownership, XP33.
- pause, present843: same identity/ownership, XP33.

All three validate path owner and stat owner equal to player, bounded count21, sorted unique stat keys, explicit present key0x000d0000. Runtime stat13 metadata: shift0, min0. Observation extends only the sealed private combat observer using its validated stat getter layout; never invokes guest functions or writes guest memory. The original health observer remains enabled. No invalid observer reads. No movement/attack or further combat scripted.

Six actual scripted screenshots plus final frame, all seven independently pixel-exact verified against PPM. observe-png/01-saved-character-list.png, 02-loaded-world.png, 03-reload-stable.png, 04-pause.png, 05-save-exit.png record the relevant sequence. Actual character list, world, pause and save-exit images visually inspected. save-exit shows main menu; player/client units cleared. ExitProcess precedes planned exit-result shot, which does not exist and is not claimed.

Independent bitstream decode, header checksum, and frozen full-parser validation:
- Input SaveHero985, XP33, SHA256 588353d19ab0ab74460694bc1e05b5630f5afa9070f855c808aea760f63564a5; checksum920034035.
- Re-save SaveHero985, XP33, SHA256 a35130b153e49ae07c9d4cce31a35133fc45d186980cdb76180012df5e92320b; checksum920035315.
- All twelve saved character stat entries unchanged, including stat13 XP33. Input and output are not byte-identical (differ at offsets13,48,49); each separately full-parses and byte-exact roundtrips.
- GCC and Clang each pass12/12 full parses/roundtrips including strict reject-unknown; name SaveHero, class4, level1. No partial parsing. Frozen accepted parser/tables inherited from sealed w33 validation.

## VERIFY — commands actually run

`python3 build/w36-combat-reload/prepare.py`:
```
PASS full combat output state copied: 8 files; frozen closure only private XP observer differs
```
`python3 build/w36-combat-reload/run_reload.py` (exact absolute nice10 argv in private run command.txt; accepted frozen run_boot,180-second bound; GCC/Clang and runner compilation sequential):
```
PASS GCC/Clang full private probe -Wall -Wextra -Werror
runner rc 0 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w36-combat-reload/reload-sh4st9x9
```
`python3 build/w36-combat-reload/check_save.py`:
```
PASS gcc 12/12 full parses and byte-exact roundtrips, including reject-unknown; SaveHero class4 level1
PASS clang 12/12 full parses and byte-exact roundtrips, including reject-unknown; SaveHero class4 level1
PASS independent bitstream XP33 ->33; input/output985 valid checksums; all character stats unchanged
```
`python3 build/w36-combat-reload/screenshots.py observe`:
```
PASS 7 pixel-exact actual screenshot conversions
```

Safe read-only reverify: `python3 build/w36-combat-reload/verify.py` (full actual output in verify-final.log):
```
PASS full combat output state8 files copied byte-exact; canonical7fcfcedf/seven recovery overlays unchanged; frozen runtime closure unchanged; private observer only
PASS one bounded run rc0 ExitProcess(0), unresolved0; strict false solely guest-exit; complete stable provenance
PASS live loaded-world present762 XP33 unit7e1c2500 class4/id1 level1 tile4873,4228
PASS live reload-stable present822 XP33 unit7e1c2500 class4/id1 level1 tile4873,4228
PASS live pause present843 XP33 unit7e1c2500 class4/id1 level1 tile4873,4228
PASS independent bitstream save XP33 ->33, input/output985 checksum-valid; GCC/Clang each12/12 full parses and exact roundtrips; all saved stats unchanged; registry9 identical
PASS 7 actual captures pixel-exact; character list/load/pause/save-exit inspected; post-save player cleared
PASS scoped reload/resave XP33 established; no further combat or general persistence claim
```

Additional read-only commands run, all passed:
- `python3 build/w33-combat-observation/verify.py` — predecessor-verify.log: both immutable seals,47 pixel-exact screenshots, same-target kill and savedXP33 pass.
- `python3 build/w32-bridge-exit/verify.py` — prior-bridge.log: `PASS EXACT TRANSITION level1 (4999,4244) -> level2 (5019,4245); final (5038,4246) level2; same player/path/owner`.
- `python3 build/w29-world-gameplay/verify_exit.py` — prior-exit.log: `PASS exit-route evidence seal unchanged`.
- `python3 tools/repo_guard.py tree` — `repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`.

## Drift / limits / proposals / next

Canonical SHA2567fcfcedf741c1ac26b278a61d83b9517713ce12e7cb77abda3bdb7428dd0e495 and all seven recovery overlay inputs match sealed predecessor and shared canonical paths. Frozen manifest differs only at private boot_probe.c for XP reads; accepted w22 runtime closure unchanged. Complete stable runner provenance with no unfrozen dependencies. Registry9 byte-identical. No timeout/blocker. ExitProcess(0), unresolved0; strict false solely status guest-exit remains unresolved. No production audio/cine/runtime adoption, recovery, canonical promotion, or rollback source modification.

PROPOSALS: none required in shared files; private observation scope recorded in own outbox before run.
NEXT: root independently rerun the read-only verifier and review sealed captures; accept only this specific fresh-session XP33 reload/resave result. Do not rerun prepare/run/check_save/seal against immutable evidence. Additional sessions or exit-semantics changes need separately scoped ownership.
