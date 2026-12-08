# w28-audio-abi

STATUS: PARTIAL mission; evidence package complete. Exact guest-side #1/#2
identities and stdcall contracts verified; neither has private DSOUND DLL
export verification. Production catalogue still marks both unknown. No claim
of gate removal, real-game audio, 3D/EAX support or successful boot activation.

READY TO COMMIT:
- docs/reversing/GAME_AUDIO_IMPORT_ABI.md
- metadata/abi/game_audio_imports_verified.json
- docs/fleet/status/w28-audio-abi.md
- docs/fleet/outbox/w28-audio-abi.md

Only assigned files and private build/w28-audio-abi were written. No git writes,
installs, nested agents, schedules, runtime/catalogue edits, compiler runs,
duplicate fixture, boot/canonical or aggregate runs. Existing dirty work
preserved. w26-registry-reload remains sole boot/canonical owner;
w26-build-finish retains aggregate/build rules.

Verification from repository root:

```
$ nice -n 10 python3 build/w28-audio-abi/verify.py
PASS: 35 frozen evidence/source hashes
PASS: exact PE imports DSOUND.dll #1 IAT 0x006cd05c; #2 IAT 0x006cd060; no named DirectSound imports
PASS: 32 SDK COM arities match adapter; 17 interface-qualified guest callsites retained
PASS: callback stdcall/16; both export mappings explicitly unverified; production catalogue gate remains
Live source drift: []
$ nice -n 10 python3 tools/repo_guard.py tree
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

The private verifier needs the retained ignored evidence directory
build/w28-audio-abi/evidence-6CDq6vKv. Ghidra's executable SHA256 matches the
frozen PE; snapshots include source hashes and read-only callsite listings.
The automated checks do not replace manual receiver/argument review. No SDK
signature is treated as ordinal export proof. See owned outbox for exact
catalogue, registration precedence, gfx borrowed-table and output-lifetime
handoff to boot owner. Facts and hashes only in the tracked ABI package.

NEXT: obtain a hash-identified DSOUND export artifact or explicit catalogue
owner acceptance of bounded guest-side identity evidence, then have authorized
owners apply generated-contract and production binding integration changes.
