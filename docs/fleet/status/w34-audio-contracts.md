# w34-audio-contracts

STATUS: DONE — authorized production metadata integration only. Exact DSOUND
#1 stdcall/3/12 and #2 stdcall/2/8 accepted with bounded bundled DLL provenance
and sealed guest/SDK evidence. Both return HRESULT integer/32; callback pointer
kind is guest_code_pointer. Reference-loaded Windows DLL remains unverified.
No sound-enabled boot, canonical rebuild, generated shared table or registration.

READY TO COMMIT / FILES (only these owned complete files):
- metadata/win32-import-contracts.json
- tests/astra_wave34/test_dsound_contracts.py
- docs/fleet/DSOUND_CONTRACT_ACTIVATION.md
- docs/fleet/status/w34-audio-contracts.md
- docs/fleet/outbox/w34-audio-contracts.md

VERIFY (repository root; exact commands and actual output):

```sh
python3 -B tools/recomp/import_contracts.py validate
```
```text
import_contracts: valid — 334 contracts; 316 verified, 15 partial, 3 unverified
```

```sh
python3 -B tests/astra_wave34/test_dsound_contracts.py
```
```text
Frozen output: build/w34-audio-contracts/verify-2xvyxeh4
gcc: PASS DSOUND generated ordinals: stdcall 3/12 and 2/8; ESP/EIP; HRESULT EAX bits; unknown/arity/convention rejection
clang: PASS DSOUND generated ordinals: stdcall 3/12 and 2/8; ESP/EIP; HRESULT EAX bits; unknown/arity/convention rejection
..Source drift: []

----------------------------------------------------------------------
Ran 2 tests in 1.460s

OK
```

```sh
nice -n 10 python3 -B build/w34-audio-contracts/integration-i0wua13_/verify_integration.py
```
```text
PASS metadata delta: exactly DSOUND #1/#2 and two provenance sources; 332 other contracts unchanged
Expected integration drift: ["metadata/win32-import-contracts.json"]
PASS sealed Game.exe and four pinned SDK input hashes
PASS sealed PE audit: only DSOUND ordinal #1 stdcall/3/12 and #2 stdcall/2/8; no named imports
```

```sh
python3 -B tests/astra_wave33/test_audio_export_catalogue.py
```
```text
..
----------------------------------------------------------------------
Ran 2 tests in 0.001s

OK
```

```sh
python3 -B tools/recomp/test_import_contracts.py
```
Actual final output (all individual test lines were `ok`):
```text
----------------------------------------------------------------------
Ran 33 tests in 0.019s

OK
```

```sh
python3 tools/repo_guard.py tree
```
```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

The public new test calls the actual generator against a frozen production
catalogue, compiles its result with actual dispatch/CPU/PE/memory sources and
an authored ordinal PE/shim harness. GCC and Clang are sequential, nice 10,
C11/O1/Wall/Wextra/Werror. Unknown installed contracts, arity mismatch and cdecl
mismatch refuse calls; success/high-bit HRESULT values preserve EAX bits and
ESP/EIP, EBX and stack canaries. It is ABI transport, not adapter/sound proof.
The generated runtime table does not encode return types or signedness; metadata
checks cover those, and dispatch checks their 32-bit transport.

Final frozen closure, compiler identities/argv/logs, contracts.c, inputs.json and
drift.json: build/w34-audio-contracts/verify-2xvyxeh4/. Prior
verify-gqhjtvvg also passed before the final metadata prose/formatting adjustment.
No failed verification run. Initial broad reads were truncated and two file
globs/lookups missed paths; subsequent targeted reads supplied the inputs.

Integration drift includes only the intentionally edited production catalogue;
332 other rows and existing sources remain identical. ABI evidence/docs unchanged.
No applicable AGENTS.md found in repository ancestry or owned scopes. No private
CAB replay: completed w33 proof is inherited, with its hash/provenance linkage,
sealed Game.exe and SDK hashes independently checked here. Local integration
verifier needs existing private Game.exe/SDK files; public tests need no vendor
bytes. Compiler/system dependencies are external, not frozen toolchain binaries.

Output-location limitation: the pre-existing 33-test import suite used its own
self-cleaning build/codex-import-contracts temporary directories. This deviated
from the requested unique output subtree; no shared persistent outputs changed.
All newly retained artifacts are in build/w34-audio-contracts. No aggregate,
canonical rebuild, boot, git writes, installs, nested agents or schedules.
`make poc test runtime` deliberately omitted under explicit no-aggregate scope.

PROPOSALS: w33combatobservation owns later production regeneration and MIX
activation. Complete target union through gfx/dispatch lifetime; preserve broad
Bink registrations, explicitly replace DSOUND after competitors; select one
output owner; join guest and output callbacks before adapter/arena teardown.
Detailed steps in docs/fleet/DSOUND_CONTRACT_ACTIVATION.md and outbox. Optional
standalone test lane proposed to w34buildmedialanes; no build edits made.

NEXT: separately authorized boot-owner milestone using the actual regenerated
catalogue and no--ns guest run. No physical sound, Apple device, 3D/EAX or Bink
movie audio acceptance is claimed. Historical production-unknown statements in
prior evidence remain historical; readiness=false is documentary, not enforced.
