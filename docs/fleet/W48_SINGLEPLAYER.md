# W48 Single Player: frozen W47 build reaches Select Hero Class

STATUS: completed the requested post-menu visual milestone. One 180-second
diagnostic, using the unchanged W47 probe and the unchanged authored
`metadata/boot/single-player.txt`, reaches **Select Hero Class / Barbarian**.
No second diagnostic, compiler, archive rebuild, relift, production edit,
network play, install, git write, nested agent or aggregate was used.
This is new W48 evidence, independent of historical town/combat closures.
No character was named or created; world entry and save/reload are untested.
The watchdog timeout remains blocked, not strict startup acceptance.

## Evidence and input

Private evidence: `build/w48-singleplayer/run1/`.

- `entry.shots/00-menu.ppm` and lossless PNG: menu at present 300.
- `entry.shots/01-after-sp.ppm` and PNG: Select Hero Class / Barbarian at 366.
- `entry.shots/02-later.ppm` and PNG: same class-selection screen at 566.
- `entry.frame.ppm` and PNG: final capture at the bounded stop.
- `entry.stdout.txt`, `input-timeline.txt`: exact input delivery and counters.
- `entry.trace.txt`, `entry.paths.txt`, `entry.registry.txt`, `report.json`:
  retained diagnostic evidence. Default bounded trace, not trace-all.
- `command.json`: actual process argv; inherited descriptor numbers are local
  to that invocation. Replay through the recipe, never paste those descriptors.

The W47 real menu was visually inspected before execution: Single Player is
centered at (400,307). The existing script waits 300 presents, captures the
menu, clicks there via normal scripted user32 mouse motion/down/up with two
presents between events, then captures after 60 and another 200 presents.
Both post-click PNGs were visually inspected and show the class-selection
screen. The script completes all 12 expanded steps. PNGs are lossless stdlib
conversions of probe PPMs, not illustrations or synthetic gameplay images.
The portable verifier compares every decoded RGB byte to the original PPM.

## Isolation and provenance

The 13 installed files plus its empty `BnetLog.txt` from the preserved W47
sandbox were reflinked
with `cp --reflink=always` into the new private sandbox. No user saves or
profile state were copied. Fresh profile directories were created. Registry
seeds are the established InstallPath plus
`HKCU\Software\Blizzard Entertainment\Diablo II\NewSavePath=sz:C:\W48ScratchSave`;
that scratch directory is inside the new sandbox. Even fallback profile paths
remain inside this sandbox. No original sandbox or game install was run writable.

`preserved-inputs.json` pins the inherited 190 frozen files, 12 asset sources,
13 W47 installation files, two W47 captures, and the authored script (218 rows).
`sandbox-before.json` pins those 14 new sandbox files (13 installed plus the
empty log). `evidence.json` pins
lane recipes, manifests, logs, captures and runtime-created sandbox files,
excluding the installed bulk already pinned separately and the seal itself.
Paths are repo-relative; the verifier resolves them independently of cwd and
requires the original external asset source layout for those inherited pins.
It does not replay a boot or rebuild anything.

Executed probe SHA256:
`1fb26dcd9d7de329b74f046ef8c5c628a5af5cb4a26012fbb7d7e7ad6b3d35c1`.
Recovered archive remains
`527cdcff8e48c0b418caecffaded0c0280448ea655c04dcc8771d46a1dd2559c`,
not historical accepted `7fcfcedf741c1ac26b278a61d83b9517713ce12e7cb77abda3bdb7428dd0e495`.
No canonical promotion or broad gameplay acceptance follows from this result.

## Reproduction and next action

`python3 -B build/w48-singleplayer/diagnose.py` is the one-shot preparation and
execution recipe; it refuses to overwrite run1. The recorded run is retained,
so this command intentionally cannot replay over it. No diagnostic budget is
spent by the verifier:

```sh
python3 -B build/w48-singleplayer/verify.py
python3 -B tools/repo_guard.py tree
```

The next useful authorized successor would use a new bounded sandbox with
`metadata/boot/single-player-create.txt`, grounded in these captured controls,
to test actual naming/creation and report the first observed world-entry stop.
There is no demonstrated production defect at the class-selection stopping point.

## Final observed stop and verification output

Actual stop: rc=4, `kind=timeout seconds=180`, elapsed 180.068 seconds,
855006642 import calls, 855007104 shim calls, unresolved=0, 3838 GDI presents.
The final 800x600 frame was visually inspected and still shows Select Hero Class.
The script ends without selecting/naming a character, so this is a bounded stop
waiting for more input, not demonstrated world-entry failure. Path request
66047068 successfully reads the seeded NewSavePath; request 66047081 searches
`C:\W48ScratchSave\*.d2s` and returns ERROR_FILE_NOT_FOUND in the empty scratch
save directory. No save was created. Registry/default gateway initialization
is not evidence of a Battle.net connection; no network action was scripted.

Actual `python3 -B build/w48-singleplayer/verify.py` output:

```text
PASS preserved-inputs.json: 218 unchanged files
PASS sandbox-before.json: 14 unchanged files
PASS evidence.json: 23 unchanged files
PASS unchanged W47 probe and 68 original provenance inputs
PASS executed input equals authored Single Player script
PASS one 180s diagnostic: rc=4 timeout; unresolved=0; 12/12 input steps; isolated scratch saves
PASS 4 real captures: PNG pixels exactly equal PPM
PASS lane logical bytes 2031760958 < 2147483648
PASS evidence integrity only; visual milestone requires inspected captures; timeout is not strict startup acceptance
```

Actual `python3 -B tools/repo_guard.py tree` output:

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Logical bytes include all reflinked assets and evidence and remain below 2 GiB;
the small verification output file increases the size slightly after that line.
No aggregate was run, per this lane's explicit constraint.
