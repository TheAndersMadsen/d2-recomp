# W49 character creation: fresh Barbarian reaches the camp

STATUS: done for the bounded character-creation/world-entry research task. Two
180-second diagnostics used, both against the unchanged W47 recovered probe and
archive. New W49 captures visibly establish world entry with `WFortyNineAsh`;
this is not inherited historical town/combat acceptance. Both watchdog results
remain rc=4 / blocked / `kind=timeout seconds=180`, not strict startup acceptance.
No character movement, combat, orderly Save and Exit, or reload was tested.
No third diagnostic is authorized by this brief.

## Observations and inputs

Before selecting coordinates, inspected W48's actual `00-menu.png` and
`02-later.png`: Single Player at (400,307), Barbarian at (400,300).
Run1 uses these normal user32 clicks, waits for the class animation, and sends
`text WFortyNineAsh`. Frozen boot_probe.c implements text as one WM_CHAR per
character; no guest-memory edit or patch was used. Run1 `03-named-form.png`
was then explicitly inspected: Barbarian selected, exact name visible,
Expansion checked and Hardcore unchecked, OK centered at (690,555).
Only after that inspection was run2's creation click authored.

Both runs: menu shot at present300; Single Player mouse events300/302/304;
class shot506; Barbarian mouse events506/508/510; selected form592;
13 text characters at592; named form622. Run1 ends its input with shot822,
35/35 expanded steps, no save. Run2 clicks OK at622/624/626, captures the
camp at688 and888, completes43/43 steps. Both post-creation images and the
final frame were visually inspected. The later camp capture shows Warriv,
the Barbarian, terrain, tents, and health/mana interface. No gameplay image
was fabricated: PNG conversion is lossless, with every RGB byte verified.

Run1: elapsed180.069560781 seconds;845013932 import calls;845014537 shim
calls;unresolved0;3838 GDI presents. Run2: elapsed180.037610428 seconds;
224749283 import calls;224749393 shim calls;unresolved0;4283 GDI presents.
The actual final blocker is the configured watchdog timeout after world entry;
no earlier world-entry failure was observed.

The existing metadata creation script's old D2.LNG comment does not describe
this run: path log request131071129 loads D2.LNG successfully, handle50000001.
The initial d2s read at131068471 correctly finds no scratch character;
request131069736 creates it for writing, handle0c. Companion key creation
is recorded at131269706. Stale last-error values on successful calls do not
turn these returned handles into failures.

## Exact evidence and save locations

All paths below are repository-relative. Output directories are exactly:

- `build/w49-character-create/run1/`
- `build/w49-character-create/run2/`

Each retains command.json, report.json, entry.stdout.txt, entry.stderr.txt,
entry.trace.txt, entry.paths.txt, entry.registry.txt, input-timeline.txt,
single-player.txt, sandbox-before.json, entry.frame.ppm/png and entry.shots/.
Run1 shots:00-menu,01-hero-before,02-selected-form,03-named-form,04-later.
Run2 shots:00-menu,01-hero-before,02-selected-form,03-named-form,04-after-create,
05-world-or-blocker. Every shot has both original PPM and converted PNG.

New saves (no existing user character was copied or opened):

- `build/w49-character-create/run2/sandbox/W49ScratchSave/WFortyNineAsh.d2s` (335 bytes)
- `build/w49-character-create/run2/sandbox/W49ScratchSave/WFortyNineAsh.key` (1142 bytes)
- `build/w49-character-create/run2/sandbox/W49ScratchSave/WFortyNineAsh.ma0` (0 bytes)
- `build/w49-character-create/run2/sandbox/W49ScratchSave/WFortyNineAsh.map` (24 bytes)

D2S SHA256: `d8cb3989aa9d4f68cd99260acb72cbd725ecc0e3e0e5dd2156e41102ce60e7ab`.
All four hashes and the three other guest-created files (two game logs and
run2's default.key) are in `build/w49-character-create/save-changes.json`.
Run1's `sandbox/W49ScratchSave/` remains empty. These are initial creation
artifacts, not evidence of an orderly saved-session round trip.

## Isolation, provenance, storage

`diagnose.py` adapts the W48 command recipe, runs the prelinked frozen probe
without compilation, and refuses to overwrite either run. Only run1/run2 are
accepted. Scripts are authored solely in private `run1-input.txt` and
`run2-input.txt`; metadata and production files are read-only for this lane.
Guest root, profile directories and NewSavePath are isolated for each run.
Only InstallPath and `NewSavePath=sz:C:\W49ScratchSave` are seeded.

Run1 reflinks the14 W47 private installation files with `cp --reflink=always`.
Run2 references run1's13 installed assets through relative symlinks, and gets
its own reflinked empty BnetLog.txt. These references remain entirely within
W49, never point to a writable user installation, and are verified unchanged.
Both sets of14 initial files still match their before hashes. Logical storage
counts the asset files once plus symlink lengths, not another virtual copy of
the targets; it remains below2147483648 bytes. No archive build, relift,
production patch, broad trace, aggregate, installation, git write, schedule,
or nested agent was used. Scripts only select Single Player. Import counters
contain only the same five Winsock initialization ordinals as run1/W48;
these include one socket initialization call (#23), but no connect/send/recv
calls or scripted network actions. No Battle.net control was clicked.

Probe SHA256: `1fb26dcd9d7de329b74f046ef8c5c628a5af5cb4a26012fbb7d7e7ad6b3d35c1`.
Archive SHA256: `527cdcff8e48c0b418caecffaded0c0280448ea655c04dcc8771d46a1dd2559c`.
No historical archive substitution or canonical promotion is implied.
`preserved-inputs.json` pins229 inherited frozen/source/asset files, boot
metadata, and W48 PPM/PNG captures. The original probe's68 input provenance
rows are independently checked. `evidence.json` pins63 W49 evidence/recipe
files, including save hashes, and each sandbox manifest pins installed assets.

The stdlib verifier resolves repo-relative paths from its own location,
works independently of cwd, rehashes originals and evidence, checks exact
script delivery, run limits and isolated saves, enumerates all sandbox
changes, checks PNG CRCs and exact decoded PPM equality for13 captures, and
checks the logical storage ceiling. Original external asset sources must
remain available at their inherited relative layout. Verification is read-only;
it does not replay a boot. command.json FD numbers are invocation-local;
never replay them directly. Resealing is not a substitute for verification.

## Verification

Executed from repository root, and also with cwd `/`:

```sh
python3 -B build/w49-character-create/verify.py
python3 -B tools/repo_guard.py tree
```

Actual output (final verifier run, cwd `/`):

```text
PASS preserved-inputs.json: 229 unchanged files
PASS evidence.json: 63 unchanged files
PASS unchanged W47 probe and 68 original provenance inputs
PASS run1/sandbox-before.json: 14 unchanged files
PASS run1: original scripted input, timeout limit 180s, rc=4, blocker={'line': 'kind=timeout seconds=180', 'kind': 'timeout', 'pc': None, 'import': None}, stats={'import_calls': '845013932', 'shim_calls': '845014537', 'unresolved': '0'}
PASS run2/sandbox-before.json: 14 unchanged files
PASS run2: original scripted input, timeout limit 180s, rc=4, blocker={'line': 'kind=timeout seconds=180', 'kind': 'timeout', 'pc': None, 'import': None}, stats={'import_calls': '224749283', 'shim_calls': '224749393', 'unresolved': '0'}
PASS 7 recorded sandbox changes, including exact save hashes
PASS 13 real captures: PNG pixels exactly equal PPM
PASS lane logical bytes 2055940965 < 2147483648
PASS evidence integrity only; visual milestone requires inspected captures; timeout is not strict startup acceptance
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

## Proposals and next step

No production fix is supported by this result. Propose a separately authorized,
bounded successor for orderly Save and Exit plus reload of a private reflink of
this new scratch save, retaining these originals. Do not treat the timeout or
initial .d2s creation as save/reload or general gameplay acceptance.
