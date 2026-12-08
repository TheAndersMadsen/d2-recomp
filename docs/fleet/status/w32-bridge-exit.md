# w32-bridge-exit

STATUS: DONE — bounded observed transition from Rogue Encampment (level1) to Blood Moor (level2). Authorized sole boot/canonical successor; no production source changes or archive promotion. Named w31-town-exit status/outbox were absent; supplied w29-world-gameplay handoff and immutable exit evidence were used. No applicable AGENTS.md in the repository/ancestor paths used.

## Exact observed transition

Successful private run: `build/w32-bridge-exit/exit-route-f1rfnj5v`.
Same player unit7e1c2400, path7edf6c00 and matching owner throughout:
- cross-2: presents1978, tile(4999,4244), level1, room7e1c1900, active7e1be900.
- cross-3: presents2094, tile(5019,4245), level2, room7defc800, active7cd55700.
- cross-4/final: tile(5038,4246), level2.
Observer follows validated Path+0x1c -> active room+0x10 -> generated room+0x58 -> level+0x1d0. Every active-room backlink matches and every observed position lies inside its generated-room rectangle. Transition is established between the two captures; exact crossing tick was not sampled.

Real screenshot `exit-png/12-cross-1.png` shows player between bridge railings; `14-cross-3.png` shows player beyond the bridge; `16-route-map.png` visibly reads Blood Moor. Enemies are visible in the final scene, but no deliberate attack/kill, validated health observation or combat milestone is claimed.

## Route and preserved unsuccessful attempts

Three bounded boots, each with a fresh byte-exact full-state copy of accepted w26 final state:
1. exit-route-_qhiwy9n: six successful predecessor approach legs, entrance(230,260), diagonal deck attempt(300,380), four southeast legs. Ends(4955,4239), level1, blocked at upper end post.20 screenshots.
2. exit-route-ztxvqqqn: same approach/entrance, wider skirt(200,330) reaches(4950,4248); downward(400,370) overshoots below bridge and ends(4960,4253), level1.21 screenshots.
3. exit-route-f1rfnj5v: frame-guided replacement of downward click with(620,300) enters deck at(4958,4242). Four southeast(700,450) legs advance4978,4243 ->4999,4244 ->5019,4245 ->5038,4246.21 screenshots.
Each complete input sequence, absolute command, runner log, report/provenance, observer output, private input/output state and actual PPM/PNG captures retained. No game progress fabricated or memory altered by the observer. Collision flags were not decoded; route selection used actual frames, movement and room geometry. No demonstrated runtime blocker, so no boot_probe/run_boot production fix was made.

## Preservation and limitations

All five predecessor artifact seals and both w29 exit-run seals unchanged. Accepted canonical SHA2567fcfcedf741c1ac26b278a61d83b9517713ce12e7cb77abda3bdb7428dd0e495, seven world overlays and accepted w22 closure preserved exactly. Sole frozen delta from w26 remains the byte-identical w29 private read-only observer; even its source was not revised. Each run has complete stable compiler provenance and no unfrozen dependency. One nice10 compiler per run, sequential, unique frozen outputs. No new C implementation or separate GCC/Clang cross-check claimed.

All three runs rc0, guest ExitProcess(0), unresolved0, no blocker/timeout. Strict false solely `status guest-exit`, deliberately unchanged. All9 registry records byte-identical; input and resaved SaveHero980 independently checksum-valid. Save-exit clears player.62 PNGs independently decoded and compared byte-for-byte with captured PPM pixels. Three85-artifact seals cover evidence and private tools; do not rerun seal.py or regenerate these runs.

Shared live tree differs from frozen closure in16 recorded paths (live-drift.json), including active runtime/audio/cine/SDL work. No upgrades adopted, no shared files overwritten, no accepted archive rebuilt. No git writes, nested agents, schedules, installations, recovery or global aggregate. w29-build-register retains aggregate ownership. Repository guard clean.

## Commands actually run and results

`python3 build/w32-bridge-exit/run.py`, `run2.py`, `run3.py`: each `runner rc 0` and the unique directories above. Underlying recorded commands run `nice -n 10 python3 -B <frozen>/tools/recomp/run_boot.py --plan entry --timeout 120|180 --install-data <accepted-install> --input <private-input> --lib <frozen-lib> --out <unique-output> --state-dir <private-full-state>`; see each command.txt for exact absolute argv.

`python3 build/w32-bridge-exit/screenshots.py exit` after each run: PASS20 /21 /21 pixel-exact actual screenshot conversions.
`python3 build/w32-bridge-exit/seal.py`: SEALED85 for each of three directories.
`python3 build/w32-bridge-exit/verify.py`: all preservation/cleanup/registry/save/room/pixel/seal checks pass; final:
```
PASS EXACT TRANSITION level1 (4999,4244) -> level2 (5019,4245); final (5038,4246) level2; same player/path/owner
```
Full output: build/w32-bridge-exit/verify-final.log.
`python3 build/w29-world-gameplay/verify_exit.py`: all five predecessor seals and both exit evidence seals pass; predecessor remains honestly level1 only. Output retained in predecessor-verify.log.
`python3 tools/repo_guard.py tree`: `repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`.

READY TO COMMIT (root alone):
- docs/fleet/status/w32-bridge-exit.md
- docs/fleet/outbox/w32-bridge-exit.md

Reverify with the two read-only verifier commands and repository guard above. Private-only deliverables live under build/w32-bridge-exit; no production files changed.

PROPOSALS: none required outside owned scope. NEXT: independently validate player/enemy health and target identity before a separately authorized bounded combat milestone; preserve successful bridge route and strict guest-exit classification. No further boot planned in this task.
