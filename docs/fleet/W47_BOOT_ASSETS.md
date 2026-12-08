# Wave 47 boot assets: recovered snapshot reaches the real main menu

STATUS: **done for the bounded boot/assets investigation**. One of two permitted
180-second diagnostics used; no rebuild, runtime edit, workaround, stub override,
shared output write, or canonical promotion. The next observed stop is the probe's
180-second timeout while the game waits for input, not another asset failure.
Single Player, world entry and save/reload remain untested in this snapshot.

## Result

Evidence: `build/w47-boot-assets/run1/`. The unchanged recovered probe entered
0x006854f2 with `Game.exe -w -ns`, loaded the user's assets, and rendered the
Diablo II LoD main menu, visibly including Single Player and **v 1.14b**.

- Process rc4; parsed status `blocked`; blocker `kind=timeout seconds=180`.
- 360194234 import calls; 360194571 shim calls; unresolved0.
- 3929 GDI presents; actual800x600 PPM capture, visually inspected via lossless PNG.
- 322/334 imports prebound;12 still unbound but not encountered unresolved.
- 347 path/registry requests,62 failures. A failed optional query is not itself
  a boot blocker; stale Win32 last-error values also occur on successful calls.
- Final call tail repeats PeekMessageA at0x004f7c4a, GetTickCount at0x004f7c8d /
  0x004f7c93 and Sleep(0) at0x004f7cfa. No scripted input was supplied.

Capture: `build/w47-boot-assets/run1/entry.frame.png` (game pixels, ignored only).
PPM SHA256 `e7d72ffb4e56e8770f73af77969de897df24ef97c6d76c59171ded9180f5dba5`.
PNG SHA256 `e07d714add621cbae9b884dccb9384a5c73080122a8f2135906fc35df2f2824c`.
PNG RGB pixels were compared exactly against the original PPM payload.

## Why the original run exited

The original `entry-diagnostic-EVh5SJ` had an empty guest installation. Its
CreateFileA requests for required `d2data.mpq`, `d2sfx.mpq` and `d2speech.mpq`
all returned INVALID_HANDLE_VALUE / ERROR_FILE_NOT_FOUND, including three
attempts for d2data at import22441,22449,22457. It also failed expansion/patch
opens. No ReadFile import was reached; no graphics frame was presented.
Missing InstallPath caused fallback to `C:\\Game.exe` / `C:\\`.

A bounded read of the indexed1.14b Ghidra program `/Game.exe-11e940` establishes
that archive initializer0x004f8160 stores the first three archive handles at
0x007cd6a4,0x007cd690,0x007cd6ac and returns failure if a required handle is zero
in ordinary archive mode. Its caller0x00401630 checks that result at0x00401679,
cleans up archives and returns0 before video initialization when it fails.
This explains the old no-data startup return and ensuing CRT shutdown, rather
than treating all69 failed requests as equally causal. The unchanged-probe run
with real assets gets past this exact phase and renders the menu.

Evidence strength: the old run recorded `EXIT process-exit in=- args=` and rc0,
not a function-level branch trace. The archive-failure chain is grounded in its
actual missing-file requests plus original-engine static control flow and the
successful environment repair; the old probe did **not** identify the precise
final exit API/inflight arguments. Do not invent an ExitProcess argument trace.
Raw decompilation/disassembly is retained only in this lane's ignored build tree.
The optional imagehlp/dbghelp failures persist in the working run and are not the
cause of this old asset-loading exit.

## Environment and reproducibility

`build/w47-boot-assets/diagnose.py` is the exact one-shot preparation/execution
recipe; it intentionally refuses to overwrite run1. It runs the already-linked
original probe directly, avoiding both an archive rebuild and a runner relink.
`run1/command.json` retains exact argv, including inherited artifact descriptors;
those descriptor numbers are process-local, so replay through a fresh recipe,
not by pasting that argv into a shell. No second boot is needed for this scope.

Guest install: `C:\\Diablo II`; module `C:\\Diablo II\\Game.exe`; current directory
`C:\\Diablo II`. The only explicit registry seed is
`HKLM\SOFTWARE\Blizzard Entertainment\Diablo II\InstallPath=sz:C:\Diablo II\`.
The frozen runner's three standard profile directories were created. No settings,
saved heroes or historical state overlay were imported. The guest itself writes
normal HKCU settings inside its emulated registry.

Ten base MPQs and D2.LNG are reflinks from `priv/game/1.14d/`, verified against
the retained `build/boot-lead/install-1.14b/MANIFEST.json`. As documented by that
install recipe, those base assets are shared with1.14b; the1.14d patch is **not**
used. The correct patch is extracted from the user's existing1.14b LoD
`Installer Tome.mpq`, member `Common\patch_d2.mpq`, directly into the sandbox.
Patch SHA256 `81470b762c497a8fcaf9a09990c0e869a4175395ef1fae13bd85cfec7b688ddc`.
All copy operations require `cp --reflink=always`, never fallback full copies or
writable links into the user's install. The diagnostic uses the game's GDI
renderer and existing frozen adapters without any new bypass or success stub.

Actual repaired opens: d2data/sfx/speech imports11514/11574/11767 return handles
1/2/3; patch11895 returns4; expansion11943 returns5. HKLM InstallPath query11080
succeeds. Optional d2delta/d2kfixup remain absent; no dummy MPQs were created.

## Hashes, drift, retention

Recovered archive SHA256 remains
`527cdcff8e48c0b418caecffaded0c0280448ea655c04dcc8771d46a1dd2559c`, distinct from
historical accepted `7fcfcedf741c1ac26b278a61d83b9517713ce12e7cb77abda3bdb7428dd0e495`.
Game image remains
`0680e266b1fbbc8e7815b0a7c4f67267de38fd9063fceeae2da0306389a52178`.
Executed probe SHA256:
`1fb26dcd9d7de329b74f046ef8c5c628a5af5cb4a26012fbb7d7e7ad6b3d35c1`.

`frozen-before.json` pins190 files: recovered archive, runner and every original
entry-diagnostic file (including its old captures/logs/inputs/objects/sandbox).
All were rehashed unchanged after the boot. The original report's68 provenance
inputs also match. `asset-sources.json` pins12 source files including the original
tome; `sandbox-before.json` pins13 installed files; all remain unchanged.
The archive package's708-file seal passes before and after the run.

`shared-drift.json` records two differences among this probe's recorded input
paths mapped back to the shared tree: dsound_adapters.h and dsound_adapters.c.
This is a probe-input comparison, not a whole-tree comparison. The changes were
not adopted; this result applies only to the frozen runtime. Other lanes' dirty
changes are preserved. No generated-source reconstruction was performed.

At verification, logical lane file bytes were2026896221 (<2147483648), including
all assets and evidence; later small report/check logs add only a few KiB. Even
logical storage, without relying on physical reflink sharing, stays under2GiB.
Old runs are intact. The trace intentionally uses the frozen probe's default
100000-call limit; final counters/tail cover the end of the180-second run.

## Verification and next action

Executed:

```sh
python3 -B build/w47-boot-assets/verify.py
python3 -B build/w45-archive-recovery/verify.py --require-ready
```

Actual first focused verification output:

```text
PASS frozen-before.json: 190 unchanged files
PASS asset-sources.json: 12 unchanged files
PASS sandbox-before.json: 13 unchanged files
PASS original probe provenance: 68 inputs match report
PASS one 180s diagnostic: timeout rc=4; 360194234 imports; unresolved=0; 3929 GDI presents; 800x600 frame
PASS PNG pixels exactly match captured PPM
PASS lane logical file bytes 2026896221 < 2147483648; assets created with reflink=always
```

Seal output remains in `seal-before.txt` and `seal-after.txt`; both pass708 sealed
files,79 historical generated-source matches,78 members/13702 symbols and the
strict source-only preflight. This does not turn the new timeout into strict
acceptance or promote the fresh archive. No aggregate was run.

PROPOSAL to root/next boot owner: retain this asset environment and unchanged
snapshot, supply bounded Single Player input in a fresh private sandbox, and
report the first actual post-menu blocker. There is no demonstrated production
code defect to fix at this stopping point. Do not chase optional registry misses
or replace failed optional DLL loads with arbitrary successful stubs.
