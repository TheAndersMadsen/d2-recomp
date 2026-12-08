# Waypoint close/reopen — bounded integration evidence

2026-10-11, root with waypoint_resume and save_state_check. Starting revision
2a61b7c6. Run4 reproduced grid opening, closed with Escape, hover-confirmed the
pad and reopened by ordinary click (500,310). Root and waypoint_resume viewed
closed/reopened captures independently. Only Rogue Encampment is available.
No runtime patch, injected packets, save edits or rebuild were needed.

## Reproduction and identity

Command from project root:

```sh
nice -n 10 python3 build/waypoint-resume/run_cycle.py run4 metadata/boot/single-player-waypoint-cycle.txt
```

Use a NEW run name for another attempt; runner refuses existing directories.
Private runner differs from run_private.py only in guest timeout120 and host
ceiling130 seconds. Private reflink sandbox receives copied seed/probe/image;
source saves and shared archive are preserved. Initial load1.02/0.95/1.00,
available storage65,504,866,304 bytes. Session96276 finished; no job remains.

- Original1.14b Game.exe SHA256:
  `0680e266b1fbbc8e7815b0a7c4f67267de38fd9063fceeae2da0306389a52178`.
- Retained parity2 ARM64 Linux probe SHA256:
  `da0e816ec2ffae9153adeab83dd27d1191a1852b95e968d8bd2fdc69bcf29f43`.
- Seed FleetHero.d2s980B SHA256:
  `7a50a464297fdbc2c93b6dea8e6a3609913833c63b65d120f30168d36c0f9870`.
- Effective original assets and precedence are documented in
  [BOOT_INVENTORY_RESUME.md](BOOT_INVENTORY_RESUME.md); retained run uses1.14b
  patch data, not target1.14d. This is not a build of all current HEAD sources.

## Acceptance and limits

`build/waypoint-resume/run4/stdout.txt`:98/98 expanded steps executed,
2,745 final presents, unresolved0. Watchdog rc4 at120.082s is an intentional
bounded stop, not normal shutdown/save-and-exit. Outer runner exited0.

Frames `run4/{initial,closed,hover,reopened}.png` visibly show open→closed→
hover-labelled pad→open. Read-only observer UI flag at exact-image guest VA
0x79a898 changes1 at73.531s,0 at81.739s,1 at84.241s; object ID10 and nonzero
background handle persist across close/reopen. Observer samples attempted100ms
reads and suppresses read errors; it provides corroboration, not continuous
coverage or proof of resource cleanup. Static trigger context: WAYPOINT_RESUME.md.

Root rehashed actual probe/image/input against manifest and compared the frozen
input with the tracked recipe. All four actual post-run save files byte-match
`build/impl-parity2/seed/` and both manifest hash sets. An independent rolling
checksum over d2s bytes (zeroing12–15) matches stored0x966f1434. The unchanged
seed's town-only mask matches visible availability; no new save-path execution
is claimed. Travel, new destination activation, retail equivalence, other
acts/difficulties, target1.14d and Apple execution remain open.

## Evidence pins

All paths relative to `build/waypoint-resume/run4/`:

| File | SHA256 |
|---|---|
| manifest.json | `1f245ea0b13b1a3c7492e43c0406ebce4a2d44ea1078063d116e3262aff1346a` |
| observer.jsonl | `525458a4aff1c8aeff1eb0f2f3aaf96784dbd085337c66add81f86895f71e923` |
| closed.png | `0be4b132e0bb7537bc9a11641ac375ba3a4e21efd1586a54e2d52e8106adceb4` |
| reopened.png | `04f44f305aa62f29bb9b4c93c8ce204e19147bd79105aba771406470684c38ff` |
| input.txt | `43ec59340fffe128ce89b5ca094ea89401c164f21bc05a83b4767ebd705d7bf0` |

Next: [WAYPOINT_NEXT_ROUTE.md](WAYPOINT_NEXT_ROUTE.md). Establish the matching
walkfix seed's Blood Moor baseline before exploring toward Cold Plains. Its
map ID differs from this waypoint seed; neither a complete route nor RNG-state
reconstruction is established by their map IDs alone.
