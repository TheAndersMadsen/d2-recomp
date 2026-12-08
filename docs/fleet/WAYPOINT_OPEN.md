# Waypoint grid opening — verified bounded integration milestone

2026-10-11, root with waypoint_resume and save_state_check. The prepared
measured-pad interaction opened the Act I waypoint grid using ordinary guest
input. No production code changes, rebuild, injected packets or forced flags.
This supersedes the unexecuted-candidate status in WAYPOINT_RESUME.md.

## Identity and execution

- Input recipe: `metadata/boot/single-player-waypoint-resume-candidate.txt`.
  Name retained for continuity; comments now identify the verified result.
  Run3's frozen input contains the old comments; executable commands are equal.
- PE: original 1.14b Game.exe SHA256
  `0680e266b1fbbc8e7815b0a7c4f67267de38fd9063fceeae2da0306389a52178`.
- Native probe: retained parity2 executable SHA256
  `da0e816ec2ffae9153adeab83dd27d1191a1852b95e968d8bd2fdc69bcf29f43`.
  This is a frozen Linux ARM64 build, not a fresh build of all current sources.
- Seed: runtime-generated FleetHero.d2s, 980 bytes, SHA256
  `7a50a464297fdbc2c93b6dea8e6a3609913833c63b65d120f30168d36c0f9870`.
- Command executed from the project worktree:
  `nice -n 10 python3 build/waypoint-resume/run_private.py run3 metadata/boot/single-player-waypoint-resume-candidate.txt`
- Manifest: `build/waypoint-resume/run3/manifest.json`; load 2.14/1.74/1.19,
  available filesystem bytes 65527808000. Private reflink sandbox and copied
  seed; original inputs untouched. No background process remains.
- Result: all 81/81 expanded input steps, 2,028 presents, unresolved=0;
  rc4 watchdog after 90.054 seconds. rc4 is the bounded stop, not a normal quit.

## Independent acceptance

Root and waypoint_resume both viewed `build/waypoint-resume/run3/use.png`:
full Act I panel, Rogue Encampment available, all other Act I destinations
gray, heading "No Other Waypoints Activated". The hero approached the pad
following the east-clearance step, then the measured (635,350) interaction.
Earlier failures were approach/input-confounded; no handler repair is justified.

The read-only observer records UI slot 0x14 at guest VA 0x79a898 changing
from 0 to 1 at 72.229s, object ID 10, then nonzero background handle at
72.329s. Offsets apply only to the exact PE above; static trigger details
are in WAYPOINT_RESUME.md. Observer logs changes at attempted 100ms reads,
with read errors suppressed; screenshots provide independent visible evidence.

save_state_check independently decoded the seeded bytes and compared the
actual post-run bundle. Root reran:
`python3 build/save-state-check/verify_run3.py` -> exit0, bundle unchanged,
d2s byte-identical, no different offsets. Independent checksum 0x966f1434
matches stored. Difficulty bytes 80 00 00: Normal active, Act I. Each
five-byte waypoint mask is 01 00 00 00 00 (index0 only); relevant travel
shorts remain zero. Visible Normal Act I availability agrees with that mask.
This does not establish travel, saving, other difficulties' UI, retail save
compatibility, 1.14d gameplay, or native Apple execution.

## Evidence pins

- manifest.json: `15c4dd7cab9ae6946fb4655974e68fc13c9dbfa4d10f443c1593aa0e08090f7e`
- use.png: `deb7c314fd110d99b327c965b0e505d8882f890ac5ed243cf6630dbb17bd1f3a`
- observer.jsonl: `fb59082296e695ed1532f73b11f56386f39398d535f76c9942300a37fb116661`
- frozen input.txt: `5ddef78673b6b5bc08fe0313a53620881c71df00bf783de75e9cde6bb3cfea03`

Root checked the actual executable/image/input hashes, manifest save equality,
81/81 input log and the independent post-run byte audit. No compilation was
needed; the existing aggregate gate remains the previously recorded pass.
Reproduction uses a NEW run name because the private runner refuses existing
output directories. Preserve run3 and the shared archive.

## Next

Reproduce the opening from the same seed in a fresh sandbox, then close/reopen
the panel. A later gameplay milestone must activate a second destination and
exercise actual travel plus save/reload; opening a town-only panel proves none
of those later steps. Use normal gameplay, not edited unlock bits, as acceptance.
