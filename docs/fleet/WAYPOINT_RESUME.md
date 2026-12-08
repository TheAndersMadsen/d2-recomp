# Waypoint resume: exact trigger, bounded negative probes

2026-10-11. Owner: waypoint-resume. **Partial: the grid did not open.**
Two boots used, no production changes, no rebuild of the boot executable or
lifted library. This work identifies the exact client trigger and improves
the measured approach; it does not establish a handler defect.

## Identity and scope

Read FLEET, fleet README, ARCHITECTURE, INTEGRATION_STATE and the
impl-parity2/impl-walkfix/impl-savepos status files. No retained integr-W
artifact was found by filename under docs/fleet or build. The analysis used
the ghidra-analysis skill and the existing, fully indexed program
`/Game.exe-11e940`, never a fresh binary import or whole-program analysis.

- Exact 1.14b PE SHA256:
  `0680e266b1fbbc8e7815b0a7c4f67267de38fd9063fceeae2da0306389a52178`.
  Ghidra metadata, `priv/game/1.14b/PC/Game.exe`, and the retained parity2
  frozen PE agree. Do not substitute the 1.14d analysis or PC-100x DLL.
- Exact native probe SHA256:
  `da0e816ec2ffae9153adeab83dd27d1191a1852b95e968d8bd2fdc69bcf29f43`,
  copied from `build/impl-parity2/run-wp5/boot_probe`.
  This is retained parity2 code, not a rebuild of today's HEAD.
- Sandboxes copied from parity2 run-wp5 with `cp --reflink=always -a`;
  all four saves overwritten with the pristine `build/impl-parity2/seed/`
  bundle. Seed d2s SHA256 `7a50a464297fdbc2c93b6dea8e6a3609913833c63b65d120f30168d36c0f9870`.
  Private output and save hashes are recorded in each manifest.
- Before run1: load approximately 1.09/0.99/0.58; before run2:
  1.19/1.17/0.72; filesystem had 62 GiB available. Both ran nice10,
  one at a time, with a 90-second guest watchdog and 100-second host ceiling.

## Exact client trigger (static facts)

The selected PE's packet dispatch table starts at `0x00710f70`, with
12-byte entries. Entry `0x63` is at `0x00711414`: handler `0x00459db0`,
length **21**, auxiliary field zero. Dispatcher `0x0045af40` indexes this
table by the packet's first byte and checks its length. The handler copies
21 bytes and calls `0x00499760`.

At `0x00499760`, disassembly confirms ECX=`0x14`, EDX=0, stack argument=1
for the call to UI setter `0x004515f0`. Thus it requests **open UI slot
0x14**, with cursor adjustment. The decompiler's abbreviated apparent
one-argument call is not a reliable calling-convention description.
The setter indexes the array at `0x0079a848`; slot 0x14 is
`0x0079a898`. The handler checks that the setter returns 1, retains the
packet's object ID at `0x007b7105`, and copies waypoint state from packet+5
via `0x00663700` to the allocation pointed to by `0x007b7109`.

The normal render dispatcher `0x00452580` calls waypoint renderer
`0x00499190` when `0x0079a898` is nonzero. Resource loader `0x00498d60`
loads the waygate background/tabs/icons; the background handle is at
`0x007b70f9`. Current act index is at `0x007b710e`. Initializer
`0x00498e70` allocates the waypoint state even before the grid opens,
so a nonzero `0x007b7109` is not evidence of an open grid.

These addresses are present in the retained lifted source/dispatch target
corpus. Their existence does not prove that all interaction paths execute
correctly. Raw Ghidra exports are confined to ignored
`build/waypoint-resume/{trigger,dispatcher}-analysis.json`.

## What the boots actually showed

1. `single-player-waypoint-resume.txt`: retained load/SE prefix, explicit
   move to the previously hover-confirmed `(770,335)`, 30-present settle,
   90-present left-button hold, release and 130-present settle; then a
   southeast walk `(560,430)`. **77/77 expanded steps**, rc4 at 90 seconds.
   The label reads Rogue Encampment Waypoint during the hold, but no grid
   appears. The hero stays beside the tent; the extra walk barely changes
   the framing. The first arena-discovery implementation found nothing,
   so run1 has **no guest-memory observation evidence**.
2. `single-player-waypoint-resume-route.txt`: same prefix, `(400,450)`
   south clearance, `(600,278)` east clearance, then predicted pad pixels
   `(570,163)` and `(440,275)`. **92/92 steps**, rc4 at 90 seconds.
   Shot09 shows the south click did not produce the expected vertical
   scroll. Shot10 **does** show the east approach worked: the entire pad
   is visible, with its center around **(635,350)**. The subsequent
   predicted coordinate was therefore wrong and led the hero north behind
   the tent (shot14). The grid did not appear.

Both runs completed their script and left all four save files byte-equal
to their seeded versions. The rc4/watchdog end state is expected for a
bounded live session; it is not a success verdict for the waypoint task.

Run2's read-only child-memory observer located the arena through the exact
retained native executable's symbols and verified MZ at guest 0x400000.
It attempted reads every 100 ms but **logs changes only**, not heartbeats:
there are two records (0.101 s and 30.243 s). In the recorded values,
UI flag, selected waypoint object ID, and background handle remain zero;
only the waypoint-state allocation pointer becomes nonzero. This evidence
does not establish uninterrupted sampling or exclude a sub-100-ms
transition, and does not prove that packet 0x63 was absent or rejected.

**Cause assessment:** the old hover evidence proves object identification,
not successful approach or packet delivery. The tent-side framing and the
new failed south step demonstrate a substantial input/pathing confound.
A long press alone did not solve it. No runtime patch is justified yet.
The new east approach supplies a measured next aim, not a verified open.

## Unexecuted candidate and next discriminating probe

`single-player-waypoint-resume-candidate.txt` is explicitly **UNEXECUTED**.
It reproduces run2 through the east-clearance shot, then targets measured
`(635,350)` instead of the incorrect projected `(570,163)`. It requires a
new boot charter; this lane has exhausted its two-boot allowance.

On a future successful open, capture the grid and compare enabled locations
with the actual saved mask at `0x283 + 24*d` (five bytes, 39 used bits).
The section header begins at 0x279; the per-difficulty record at
`0x281 + 24*d` has a two-byte 0x0102 header. Current seed enables Rogue
Camp only. Preserve the other 17 bytes per record and the 0x2c9 trailer.
Coordinate act-travel acceptance with the act byte at 0xa8+d and quest
travel shorts; an Act I grid alone does not prove Act II travel.

If a hover-confirmed close-range interaction still fails, the precise
probe proposal is to trace **0x0045af40 for first packet byte 0x63**, then
`0x00459db0`, `0x00499760`, and the return from `0x004515f0`, recording
ECX/EDX, packet length, object ID, and `0x0079a898`. This distinguishes no
response, rejected open, and later closing. Use private instrumentation;
do not force the flag or inject a fake packet as gameplay acceptance.
No change to any shared production file is proposed on current evidence.

## Reproduction and verification

Private runner (retained under build, no compilation):

```sh
nice -n 10 python3 build/waypoint-resume/run_private.py run1 metadata/boot/single-player-waypoint-resume.txt
nice -n 10 python3 build/waypoint-resume/run_private.py run2 metadata/boot/single-player-waypoint-resume-route.txt
```

The original directories must remain intact; the runner deliberately
refuses an existing output directory. A new reproduction must use a new
run name and an explicit boot allowance. The exact spawned argv, descriptor
bindings, identities, resource checks and before/after saves are in each
`manifest.json`. `run_private.py` was corrected after run1 to use symbol-
based arena discovery; this explains the observer difference.

```sh
python3 build/waypoint-resume/verify.py
```

Actual output:

```text
run1: rc=4 steps=77/77 saves=unchanged frozen-input=equal observer-change-rows=0
run2: rc=4 steps=92/92 saves=unchanged frozen-input=equal observer-change-rows=2
binary identity: retained parity2 boot_probe exact; PE 0680e266b1fbbc8e7815b0a7c4f67267de38fd9063fceeae2da0306389a52178
candidate: UNEXECUTED; grid opening: NOT PROVEN
```

Evidence SHA256:

| Private artifact | SHA256 |
|---|---|
| run1/manifest.json | c94fd1f517d41bf13695c177120d7d68015a6e584b8fb3e2d391b3d4fe43e915 |
| run2/manifest.json | cdd4bc0b44af6c1fc63f61a6a35ecdde456812c38f2ef072b7cd504adb702cbb |
| run1/held.png | 6bf67d3bce4738e9657e187addfc18e6b91b3139463c46b42668137e2115581f |
| run2/east.png | ae7a42081ed5061b4e119a1feda8a0afdbf44f3ff0d7d368db288c44cf344566 |
| run2/observer.jsonl | 96287c956831f71507eb34e3e7838c3d30807e5f01a2f06a75bfe3cec2307453 |

`nice -n 10 python3 tools/repo_guard.py tree`:
`repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`.

`nice -n 10 make -j1 poc test runtime > build/waypoint-resume/gates.log 2>&1`
completed **exit 0**. Final output includes `wavfile_test: 59 checks, 0
failures`, `PASS runtime/wavfile`, `runtime winshim: PASS`, and
`PASS runtime/winshim`. No production source changes were made by this lane.
