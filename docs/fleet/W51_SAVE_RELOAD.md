# W51 save and reload: orderly save observed, reload incomplete

STATUS: partial. Exactly two 180-second normal user32 diagnostics used with the
unchanged frozen W47 probe/archive. W49's initial scratch save loads into camp;
run2's Save and Exit writes a checksum-valid 980-byte save and returns to the
main menu. The scripted reload does not leave that menu. No third run, synthetic
save repair, production change, build, relift, git write, schedule, or nested
agent was used. Timeout is not strict acceptance; no movement/combat claim.

## Findings and remaining blocker

Read docs/FLEET.md, docs/fleet/README.md, W49_CHARACTER_CREATE.md and TASK,
W47_BOOT_ASSETS.md, and W48_SINGLEPLAYER.md. No applicable AGENTS.md was found.
The task's `fleet/README.md` resolves here as `docs/fleet/README.md`.
W49's read-only verifier passed before this work. Its actual camp and main-menu
PNGs were inspected. Only frozen source was read for input syntax; the current
shared boot_probe.c, being changed by the audio owner, was not used.

Run1 privately copies W49's four scratch save files, selects Single Player at
(400,307), captures selected WFortyNineAsh (Level1 Barbarian), and sends Return.
The actual `02-load-result.png` shows camp, Warriv and the Barbarian. Escape
opens the actual menu in `03-escape-menu.png`; Save and Exit Game is centered
near (400,260). The run leaves that menu open until watchdog timeout; its D2S
is unchanged. This establishes that the initial W49 save is loadable, not only
that its header/checksum is plausible.

Run2 starts from another private copy of the same W49 initial save. It repeats
load, captures camp, opens Escape and clicks the inspected Save and Exit
coordinate. `04-after-save-exit.png` visibly shows the main menu. The observer
preserves all scratch save files during a scripted 20-second pause and before
the `reload-begin` input marker. The D2S is now 980 bytes, retains the character
name, and has matching declared length and checksum 0x595c018c. This is evidence
of an orderly game-session Save and Exit, not clean process termination.

The authored reload sequence wrongly expected character selection after exit
and supplied only Return. Both `05-reloaded-or-blocker.png` and
`06-later-camp-or-blocker.png` still show the main menu. This is an input-plan
mismatch, not a demonstrated game reload defect. A successful round trip of the
newly saved 980-byte character is NOT established. Do not confuse run1's load of
the 335-byte creation save with reload after orderly Save and Exit. All input
was preloaded by the frozen probe; no runtime script mutation or memory edit
was used to disguise the mismatch. Both budgets are spent.

## Exact files, saves and provenance

All paths below are repository-relative, under ignored `build/w51-save-reload/`.
Runs are `run1/` and `run2/`. Each retains command.json, report.json, exact
single-player.txt, input-timeline.txt, stdout/stderr, bounded trace, path and
registry logs, PPM/PNG shots and final frame. Each private guest save directory
is `runN/sandbox/W51ScratchSave/`; pre-run copies are `runN/saves-before/`.
The important retained orderly save is:

`build/w51-save-reload/run2/saves-after-exit/WFortyNineAsh.d2s`

The same snapshot directory retains .key, .ma0, .ma1 and .map companions.
`run2/saves-after-exit.json` has exact hashes/sizes; `exit-observer.json` has
stdout prefixes before/after copying, proving capture precedes reload input.
`runN/saves-before.json`, `runN/saves-after.json`, and sandbox-changes.json retain
before/after hashes and enumerate all final guest-created save/log files.

Initial D2S:335 bytes;checksum 0x079546bc;
SHA256 `d8cb3989aa9d4f68cd99260acb72cbd725ecc0e3e0e5dd2156e41102ce60e7ab`.
After orderly exit:980 bytes;checksum 0x595c018c;
SHA256 `e0771b8c5d63d862a18dfe80928cc183bc4347e5828c6819a0faad462685aeb1`.

Probe SHA256:
`1fb26dcd9d7de329b74f046ef8c5c628a5af5cb4a26012fbb7d7e7ad6b3d35c1`.
Archive SHA256:
`527cdcff8e48c0b418caecffaded0c0280448ea655c04dcc8771d46a1dd2559c`.
The executed probe and its 68 recorded original inputs are rechecked, alongside
293 inherited files preserving W49 evidence, original saves, and upstream pins.
Exact input scripts are run1-input.txt and run2-input.txt, copied byte-for-byte
into each run and sealed in evidence.json. command.json records original argv;
its inherited FD numbers are invocation-local and must not be replayed directly.

The13 installation assets are reflinked once into private `assets/`, chmod0400,
and referenced by private read-only symlinks in each sandbox. BnetLog.txt and
all writable saves/profile/log files are private, with no writable hardlinks.
Copies use `cp --reflink=always` and never fall back to full bulk copies. The
W49 originals and user installation remain unchanged. InstallPath and private
NewSavePath are the only registry seeds. No Battle.net/network action was
scripted; incidental initialization/cleanup is not a claimed network session.
The default bounded trace is used; no trace-all or archive/source rebuild.

## Read-only verification and successor

`python3 -B build/w51-save-reload/verify.py` resolves paths from its own location
and works from any cwd. It hashes original inputs, evidence, assets, all save
snapshots, checks isolated writable inodes and read-only asset targets, verifies
script delivery and 180s limits, checks actual D2S headers/checksums/names, and
compares every PNG RGB byte against its original probe PPM with PNG CRC checks.
It enumerates all sandbox changes and enforces logical storage below 2 GiB.
It never boots, builds, mutates, or reseals. Original inherited source locations
must remain available. `seal.py` is a one-time recorder and refuses overwrite;
resealing is not verification. `captures.py` only losslessly converts real PPMs.

No production fix is justified. A separately authorized successor should
privately reflink the preserved run2/saves-after-exit directory, explicitly
click Single Player at the observed main menu (400,307), inspect/select the
same WFortyNineAsh, and enter camp. It must not mutate these originals or
claim that this missing reload step already passed.

## Recorded verification

Run1: elapsed180.056878601s;112237049 imports;112237063 shim calls;
unresolved0;21/21 input steps. Run2: elapsed180.075830791s;781357045 imports;
781357500 shim calls;unresolved0;38/38 steps. Both rc4, status blocked,
`kind=timeout seconds=180`. Run2 final frame remains main menu.

Input SHA256:

- run1: `5758ecad7669fd934ecd5421c89ed7b331dcc61f97fd91dfdada779afa78bfcb`
- run2: `e62ce27ec010d040390f869e7ac6f2cb2974e1525d75396924d80da0e9322a17`

Path log run2 records the initial D2S read at import108048586 and subsequent
write opens at109582734 and109582780, both returning handle0c. There is no
subsequent D2S read after those writes. Successful opens can carry stale
last-error183; that does not negate the returned handles. Executed Winsock
counters are only #12,#23,#57,#115,#116 initialization ordinals, with no
connect/send/recv counter. No Battle.net control was selected.

Executed `python3 -B build/w51-save-reload/verify.py`; actual full output is
retained at `build/w51-save-reload/verification.txt` (the output log itself is
not part of its own evidence seal). Selected actual output:

```text
PASS preserved-inputs.json: 293 unchanged files
PASS evidence.json: 91 unchanged files
PASS assets.json: 13 unchanged files
PASS frozen probe/archive and 68 original provenance inputs
PASS run1/sandbox-before.json: 14 unchanged files
PASS run1/saves-before.json: 4 unchanged files
PASS run1/saves-after.json: 5 unchanged files
PASS run1: rc4 timeout180 unresolved0 input21/21 elapsed=180.057s
PASS run1 before D2S: length=335 checksum=0x079546bc sha256=d8cb3989aa9d4f68cd99260acb72cbd725ecc0e3e0e5dd2156e41102ce60e7ab
PASS run1 after D2S: length=335 checksum=0x079546bc sha256=d8cb3989aa9d4f68cd99260acb72cbd725ecc0e3e0e5dd2156e41102ce60e7ab
PASS run2/sandbox-before.json: 14 unchanged files
PASS run2/saves-before.json: 4 unchanged files
PASS run2/saves-after.json: 5 unchanged files
PASS run2: rc4 timeout180 unresolved0 input38/38 elapsed=180.076s
PASS run2 before D2S: length=335 checksum=0x079546bc sha256=d8cb3989aa9d4f68cd99260acb72cbd725ecc0e3e0e5dd2156e41102ce60e7ab
PASS run2 after D2S: length=980 checksum=0x595c018c sha256=e0771b8c5d63d862a18dfe80928cc183bc4347e5828c6819a0faad462685aeb1
PASS run2/saves-after-exit.json: 5 unchanged files
PASS post-exit private save snapshot precedes scripted reload: length=980 checksum=0x595c018c sha256=e0771b8c5d63d862a18dfe80928cc183bc4347e5828c6819a0faad462685aeb1
PASS sandbox-changes.json: 12 unchanged files
PASS 13 original PPM captures: exact PNG RGB equality and CRCs
PASS lane logical bytes 2056477253 < 2147483648
PASS evidence integrity only; timeout is not strict startup/gameplay acceptance
```

Also executed `python3 -B tools/repo_guard.py tree`:

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

No aggregate/build tests were run: this lane only creates private diagnostic
artifacts and reports, and its explicit brief forbids archive builds/aggregate
work. Production remains untouched by this lane.

The verifier also passed with cwd `/`, invoked by its absolute path. Its final
storage line was `PASS lane logical bytes 2056478807 < 2147483648` (includes the
completed verification log). After both runs, reran the full W49 verifier:
229 preserved inputs,63 evidence files,68 original provenance inputs, both W49
sandbox manifests and7 save/log changes all passed unchanged;13 W49 PNG/PPM
pairs passed. `git check-ignore build/w51-save-reload/verify.py` confirmed the
entire private evidence location remains ignored. Only the three owned W51
Markdown reports are new tracked-path deliverables; no git writes were made.
