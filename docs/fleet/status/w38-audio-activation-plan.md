# w38-audio-activation-plan

STATUS: DONE — read-only integration plan and bounded authored composition.
Production audio remains BLOCKED by runtime quiesce/media ordering, app owner-
thread/startup wiring, complete closure/ordinal registration/output ownership,
and separately authorized sound-enabled game validation. No production sound,
full quiescence, complete shutdown or game-completion claim.

READY TO COMMIT (root alone; only these four owned files):
- docs/fleet/AUDIO_ACTIVATION_CONTRACT.md
- tests/astra_wave38/audio_activation_contract_test.c
- docs/fleet/status/w38-audio-activation-plan.md
- docs/fleet/outbox/w38-audio-activation-plan.md

VERIFY from repository root:

```sh
nice -n 10 python3 -B build/w38-audio-activation-plan/verify.py
```

Observed final output:

```text
Frozen output: build/w38-audio-activation-plan/verify-7nw95zk6
gcc: compile exit 0
gcc: PASS audio activation: generated DSOUND ordinals, cached replacement, stdcall callback, real COM PCM, HRESULT (84 checks)
gcc: late-stub exit 1 FAIL line 167: invoke(enumerate,ea,2)==0 && callbacks==1
clang: compile exit 0
clang: PASS audio activation: generated DSOUND ordinals, cached replacement, stdcall callback, real COM PCM, HRESULT (84 checks)
clang: late-stub exit 1 FAIL line 167: invoke(enumerate,ea,2)==0 && callbacks==1
Source drift: ["tools/recomp/pcodelift.py"]
```

```sh
python3 tools/repo_guard.py tree
```

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

One nice-10 compiler at a time, GCC 16.1.1 then Clang 22.1.8; C11,
Wall/Wextra/Werror, ASan/UBSan. Actual generated production catalogue, authored
ordinal PE/callback/PCM, real binding/DSOUND/mixer/import registry. No device
opened, no guest game bytes, no async/session rerun, no full runtime lane test.
The deliberate negative control proves wrong ordinal registration order is
observable; its immediate exit does not test teardown. Positive tests release
the authored resources. No compiler failure or unexpected test failure.

Evidence retained in the unique directory above: frozen reviewed and compiled
inputs, inputs.json, generated contracts.c, per-command argv JSON/logs, compiler
versions, drift.json and handoff-drift.json. Both drift checks report only active
pcodelift.py. Claim is the frozen closure; no current-tree or core-exit acceptance.
Initial verify-oi9iwrpm passed both compilers with drift []; final run strengthened
stub-enumeration result checking and froze additional review inputs. The ignored
verify.py is a local helper, not a tracked portable runner; exact compile argv
and complete frozen closure remain available to root. Existing SDL3 required.

No applicable AGENTS.md in repository ancestry or owned paths. Fleet and wave38
read before implementation; all other ownership preserved. No git writes,
installs, nested agents, schedules, boot, canonical rebuild, accepted-seal edits
or global aggregate. Explicit no-aggregate scope supersedes FLEET's aggregate
suggestion while exit/core sources change. Repo guard is shared-tree observation.

PROPOSALS: see outbox for root assignment of runtime quiesce-only boundary,
Apple main-owned runtime/completion fence, and future complete union/ordinal/
output startup. Existing core-exit changes are explicitly NOT completed
quiescence. Runtime retire currently joins children then destroys tables without
an external media-cleanup interval; gfx uninstall afterward republishes targets.

NEXT: root assigns the runtime quiesce seam and app resource/completion owner;
validate pending/failed child barriers retain all media dependencies before any
production MIX run. Preserve current frozen gameplay work independently.
