# w33-audio-catalogue

STATUS: DONE — bounded catalogue evidence review; production activation gated.
Reviewed bundled DSOUND 4.9.0.904 and 5.3.1.904 exports against the exact sealed
Game.exe guest/SDK evidence. Corrected the former no-DLL/unknown-export claim.
Recorded two unique hashes, archive/member/version provenance and ordinal RVAs;
four base/expansion copies are duplicates. Reference-loaded DLL unproven.
Production catalogue, generated contracts and boot remain untouched.

READY TO COMMIT / FILES (only these owned completed files):
- metadata/abi/game_audio_imports_verified.json
- docs/reversing/GAME_AUDIO_IMPORT_ABI.md
- tests/astra_wave33/test_audio_export_catalogue.py
- docs/fleet/status/w33-audio-catalogue.md
- docs/fleet/outbox/w33-audio-catalogue.md

VERIFY (repository root):

```sh
nice -n 10 python3 build/w33-audio-catalogue/review-wgr5pfv0/verify_review.py
python3 -B tests/astra_wave33/test_audio_export_catalogue.py
python3 tools/repo_guard.py tree
```

Actual output:

```text
PASS: 35 frozen evidence/source hashes
PASS: exact PE imports DSOUND.dll #1 IAT 0x006cd05c; #2 IAT 0x006cd060; no named DirectSound imports
PASS: 32 SDK COM arities match adapter; 17 interface-qualified guest callsites retained
PASS: callback stdcall/16; both export mappings explicitly unverified; production catalogue gate remains
Live source drift: []
PASS: 12 CAB hashes; 4 extracted members; 2 exact PE export/version records match revised catalogue
Expected evidence drift: ["docs/reversing/GAME_AUDIO_IMPORT_ABI.md", "metadata/abi/game_audio_imports_verified.json"]
PASS: no unrelated frozen input drift; sealed guest ABI unchanged; production catalogue unchanged
..
----------------------------------------------------------------------
Ran 2 tests in 0.001s

OK
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

The first five lines replay the prior guest verifier against the frozen
pre-review record, whose export flags were false. The following lines check
actual CAB/PE facts against the revised live catalogue with flags true.
The public test is consistency validation only, not private binary proof;
eight negative mutations cover unsupported loaded-DLL claims, missing hash
links, ABI mismatch, version mismatch, wrong export name, forwarding and
missing archive provenance. Private verifier requires the existing package.

Before editing, the copied w32 export verifier and original w28 guest verifier
both passed with empty input/source drift. Their legacy false-flag assertions
are obsolete for the revised live evidence: use verify_review.py above for
repeatability. No verification failures occurred. Initial lookups for the
unhyphenated boot-owner status/outbox and absent wave33 test directory failed;
actual boot-owner status is docs/fleet/status/w32-bridge-exit.md, read before
handoff. No applicable AGENTS.md was found in the repository ancestry/scopes.

Frozen before/after inputs and copied export artifacts live only in ignored
build/w33-audio-catalogue/review-wgr5pfv0/. No compiler, global aggregate,
canonical rebuild, vendor execution, git writes, nested agents, schedules,
installations or unrelated edits. `make poc test runtime` was deliberately
not run under this task's explicit no-global-aggregate restriction.

PROPOSALS: authorized production catalogue owner accept artifact scope and
update/regenerate exact ordinal contracts; w32bridgeexit retains sole
boot/canonical activation. Outbox names the required composition/lifetime
checks. Do not weaken dispatch's installed-catalogue failure behavior.

NEXT: production contract acceptance/regeneration, then the sole boot owner's
frozen sound-enabled guest verification without -ns. If reference-loaded DLL
identity is required by policy, first collect that run's DLL/hash/version and
module-load provenance; this evidence does not prove it.
