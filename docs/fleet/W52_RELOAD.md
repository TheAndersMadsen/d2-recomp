# W52 reload: W51 orderly save reaches camp

STATUS: done for the bounded reload diagnostic. One run used, with a 180-second
watchdog cap, stopped early after actual camp inspection at 136.666 seconds.
The private copy of W51's orderly 980-byte save loads WFortyNineAsh into camp.
No second diagnostic was needed or run. This completes the missing observed
reload step following W51 Save and Exit; it is not full-game, combat, clean
process termination, or strict startup acceptance.

## Observed sequence

Read docs/FLEET.md, docs/fleet/README.md, W49_CHARACTER_CREATE.md and
W51_SAVE_RELOAD.md. No applicable AGENTS.md found. Before authoring input,
inspected W51's actual main-menu and character-list captures and ran its
read-only verifier successfully. No current media-preflight code was used.

All new evidence is under ignored `build/w52-reload/run1/`. The preloaded
normal user32 script explicitly clicks Single Player (400,307), clicks the
first character slot (180,130), then clicks OK (690,555). It sends no Return.
Pauses of 30 seconds at the menu, 40 seconds at the character list, and
10 seconds after explicit selection allow inspection without altering input.

Actual inspected captures in `entry.shots/` (PPM originals plus lossless PNG):

- `00-menu`: main menu; inspected before the Single Player click.
- `01-hero-list`: WFortyNineAsh, Level 1 Barbarian, Expansion Character;
  inspected before the explicit character-slot click.
- `02-selected-character`: same selected character and highlighted slot.
- `03-camp`: Barbarian beside labeled Warriv, tents, stone wall, campfire,
  terrain, and health/mana interface after clicking OK.
- `04-later-camp`: same real camp view, also inspected.

`menu-observed.json` and `hero-observed.json` retain stdout prefixes showing
inspection preceded the next click. `stop-observed.json` records camp
inspection and requests host SIGTERM. The process ended rc=-15 after
136.666305532 seconds, before watchdog expiration. The frozen parser correctly
labels that process outcome `incomplete (rc=-15)`; the reload milestone comes
from the actual captures. SIGTERM does not produce final counters or a final
frame: `entry.frame.ppm` is empty, and no unresolved-count/clean-exit claim is
made. The timeline records all 31 expanded steps delivered, ending with
`INPUT done steps=31 presents=2588`.

Path log successful D2S read opens occur at imports198611554 and485941824,
both handle0c, using `C:\W52ScratchSave\WFortyNineAsh.d2s`. The first is list
inspection, the second follows the load click. No D2S write-open appears.
Stale err183 on a successful handle does not indicate open failure.

## Saves, isolation, provenance

The only save source is preserved
`build/w51-save-reload/run2/saves-after-exit/`, copied with
`cp --reflink=always` into private `run1/sandbox/W52ScratchSave/` and copied
again into `run1/saves-before/`. All five companions are retained; writable
files have independent inodes and no writable hardlinks. Before/after manifests
pin every save, and sandbox-changes.json enumerates all six save/log files
outside the initial installation manifest. W49/W51 evidence is unchanged.

Both before and after D2S: 980 bytes, version96, checksum `0x595c018c`, actual
header identity WFortyNineAsh, class4 (Barbarian), level1, expansion, non-hardcore.
Both SHA256:
`e0771b8c5d63d862a18dfe80928cc183bc4347e5828c6819a0faad462685aeb1`.
The checksum is recomputed with bytes12–15 zeroed; declared and actual lengths
match. The character-list pixels independently establish name/class/level.

Executed frozen W47 recovered probe:
`build/w45-archive-recovery/rebuild-114b-4y319t59/frozen/build/entry-diagnostic-EVh5SJ/boot_probe`.
Probe SHA256:
`1fb26dcd9d7de329b74f046ef8c5c628a5af5cb4a26012fbb7d7e7ad6b3d35c1`.
Archive SHA256:
`527cdcff8e48c0b418caecffaded0c0280448ea655c04dcc8771d46a1dd2559c`.
Recorded compiled probe source `inputs/d01_host/boot_probe.c` SHA256:
`3e609b9a99b85952ad62d3ba5df3510f1b6bc97ad17e424a0d5aaae451a92c03`.
Frozen run_boot.py SHA256:
`3201ac3cd114480e33d72bddf9910860d3d7c89294e7345d724d1b7ceb1111bd`.
The 68 original provenance inputs and 400 inherited files are independently
rehash-verified. No archive rebuild, relift, production/source edit, aggregate,
git write, schedule, nested agent, guest-memory edit or network/Battle.net
interaction was performed. Only normal Single Player input was scripted.

Thirteen installation assets use symlinks to existing private W51 chmod0400
asset copies; BnetLog and all profiles/saves/logs are private. Asset targets
are verified read-only and unchanged. Lane logical storage is approximately
17.5 MB, below 2 GiB, with no additional bulk asset copy. Text logs are each
below16 MB. Only InstallPath and private NewSavePath registry seeds are used.

## Read-only verification

`verify.py` resolves repository paths from its own location, works from any
cwd, never boots/writes/reseals, and validates preserved inputs, sealed evidence,
provenance, command isolation, observation ordering, save checksums/identity,
private inodes, read-only asset targets, log/storage bounds and every capture's
PNG CRCs and exact decoded RGB equality with the original PPM. `seal.py` is a
one-time evidence recorder that refuses overwrite, not a verification shortcut.
Command.json contains invocation-local FD numbers and must not be replayed
verbatim. Required inherited asset/source locations must remain available.

Executed from repository root and again from `/`:

```sh
python3 -B build/w52-reload/verify.py
```

Actual initial verifier output:

```text
PASS preserved-inputs.json: 400 unchanged files
PASS evidence.json: 47 unchanged files
PASS frozen probe/archive/source and 68 original provenance inputs
PASS run1/sandbox-before.json: 14 unchanged files
PASS run1/saves-before.json: 5 unchanged files
PASS run1/saves-after.json: 5 unchanged files
PASS one diagnostic: timeout cap180s; observed camp then SIGTERM rc=-15 elapsed=136.666s; menu/list inspected before next input
PASS run1/saves-before/WFortyNineAsh.d2s: WFortyNineAsh level1 expansion Barbarian length=980 checksum=0x595c018c sha256=e0771b8c5d63d862a18dfe80928cc183bc4347e5828c6819a0faad462685aeb1
PASS run1/sandbox/W52ScratchSave/WFortyNineAsh.d2s: WFortyNineAsh level1 expansion Barbarian length=980 checksum=0x595c018c sha256=e0771b8c5d63d862a18dfe80928cc183bc4347e5828c6819a0faad462685aeb1
PASS sandbox-changes.json: 6 unchanged files
PASS 5 real PPM/PNG captures: exact RGB equality and CRCs
PASS bounded logs; lane logical bytes 17436111 < 2147483648; assets linked read-only
PASS evidence integrity; visual reload supported by inspected camp, not timeout/strict/full-game/combat acceptance
```

Also reran both upstream read-only verifiers after the diagnostic; full actual
output is retained in `build/w52-reload/upstream-verification.txt`:

```sh
python3 -B build/w49-character-create/verify.py
python3 -B build/w51-save-reload/verify.py
python3 -B tools/repo_guard.py tree
git check-ignore build/w52-reload/verify.py
```

W49:229 preserved files,63 evidence files,13 capture pairs passed unchanged.
W51:293 preserved files,91 evidence files,13 capture pairs passed unchanged.
Both also passed their save/provenance/isolation/storage checks.

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
build/w52-reload/verify.py
```

No production change is supported or proposed. No build/aggregate tests run,
as explicitly excluded for this diagnostic-only lane. Next: boot-lead can
record the W51 orderly-save → W52 observed-reload milestone; broader gameplay
or strict acceptance remains separate work.
