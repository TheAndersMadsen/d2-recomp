# w33-runtime-prepare

STATUS: implementation DONE for the bounded pre-entry module; adoption/build
registration and guest lifecycle remain PARTIAL and assigned to other owners.
No live boot/app integration, canonical rebuild, global aggregate, git write,
nested agent, installation or schedule. Only the six authorized files changed.

READY TO COMMIT (standalone module and tests, not product launch acceptance):

- platform/host/game_runtime.c
- platform/host/game_runtime.h
- tests/astra_wave33/game_runtime_prepare_test.c
- docs/fleet/GAME_RUNTIME_PREPARE.md
- docs/fleet/status/w33-runtime-prepare.md
- docs/fleet/outbox/w33-runtime-prepare.md

The API calls real dispatch/contracts/registrars, copies launch configuration,
tracks attempted stages, performs pre-entry rollback, never frees the borrowed
arena, and retains one runtime token through caller resource-release retries.
Only the original host thread may retire/destroy it. No run function exists.
The resource owner must verify same-byte PE/complete closure provenance and
must destroy resources successfully before destroying the retired handle.

VERIFY — exact commands from repository root:

```sh
python3 build/w33-runtime-prepare/verify.py
build/w33-runtime-prepare/verify-rmis7b8n/gcc
build/w33-runtime-prepare/verify-rmis7b8n/clang
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 build/w33-runtime-prepare/verify-rmis7b8n/sanitize
python3 tools/repo_guard.py tree
```

The first command creates new unique frozen output. Final invocation printed:

```text
RUN /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w33-runtime-prepare/verify-rmis7b8n
gcc compile rc 0
gcc test rc 0
clang compile rc 0
clang test rc 0
DRIFT []
```

Each of GCC, Clang and the separately compiled sanitizer fixture printed:

```text
d2r-user32-adapters: registering USER32.dll!ChangeDisplaySettingsA failed
PASS validation, legacy exclusion, partially installed image rollback
PASS second-seed failure removes imported registry and persistence
PASS all 14 actual registrars fail after partial registration and retire
PASS post-registration cwd mutation rollback
PASS 3 sequential prepare/retire cycles, copied config, input, persistence,
     owner-thread/token exclusion and retry after actual arena release failure
```

The first line is expected injected failure, not a warning or ignored test
failure. Sanitizer compile rc 0 and test rc 0, no sanitizer/leak diagnostics.
Exact expanded compiler invocations are in `gcc.command`, `clang.command` and
`sanitize.command` under that run. They use the frozen `source` directory as cwd
and one nice-10 compiler at a time. `inputs.json` seals the source/header set.
The post-test drift check was `FINAL DRIFT []`, stored in `final-drift.json`.
A later handoff audit failed its no-drift assertion with
`FINAL DRIFT ["runtime/src/winshim.c"]`; `handoff-drift.json` records this
subsequent observation. The concurrent delta adds an empty-member early return
inside d2r_thread_group_join_barrier. This module never calls that API. The
owned implementation/tests still match the passing snapshot. Do not claim the
latest moving Winshim source was tested; rerun a fresh snapshot for adoption.

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Failures/drift retained explicitly: `verify-o07a1w8s` compiled but both tests
aborted on a mistaken assertion that d2r_teb_current() returns NULL. The actual
API lazily binds a static host TEB. Corrected the fixture to assert preservation
of the host TEB and absence of a guest CPU. `verify-7_jk8826` passed GCC/Clang.
`verify-8111ont1` passed both plus sanitizers after registry validation changes,
but later live drift affected winshim.c/winshim.h (concurrent child-group work).
That snapshot and `final-drift.json` remain immutable evidence. Refreshed
`verify-rmis7b8n` includes those changes and passes all three configurations.
None of these fixtures establishes guest-wide quiescence or restart after entry.

PROPOSALS: exact unapplied boot-owner prepare-only patch in
[GAME_RUNTIME_PREPARE.md](../GAME_RUNTIME_PREPARE.md), also retained as
`build/w33-runtime-prepare/verify-8111ont1/adoption.patch`. The proposed copy
`boot_probe.proposed.c` was checked with these exact command patterns (both
expanded invocations are in `<compiler>.proposal.log`):

```sh
nice -n 10 gcc -std=c11 -Wall -Wextra -Werror -fsyntax-only -Ibuild/w33-runtime-prepare/verify-8111ont1/source/runtime/include -Ibuild/w33-runtime-prepare/verify-8111ont1/source/platform/host build/w33-runtime-prepare/verify-8111ont1/boot_probe.proposed.c
nice -n 10 clang -std=c11 -Wall -Wextra -Werror -fsyntax-only -Ibuild/w33-runtime-prepare/verify-8111ont1/source/runtime/include -Ibuild/w33-runtime-prepare/verify-8111ont1/source/platform/host build/w33-runtime-prepare/verify-8111ont1/boot_probe.proposed.c
```

```text
gcc proposal syntax rc 0
clang proposal syntax rc 0
boot proposal base unchanged: True
```

No boot source was edited, and the proposal was not linked/run. Build owner
must register the module and linker-wrapper fixture; header owner owns checker
registration. Outbox provides exact dependencies and target-owner requests.

NEXT: w32-bridge-exit reviews the opt-in pre-entry proposal against its chosen
accepted closure; w32-build-finish registers the authored test. Exit unwind,
cooperative child stop/join/group-end and verified guest safe points remain
explicit blockers before live product startup/retirement. Preserve Apple gates,
MIX/DSOUND acceptance gates and all other active ownership.

Handoff drift addendum: the final recorded comparison in
`build/w33-runtime-prepare/verify-rmis7b8n/handoff-drift.json` contains THREE
paths: `runtime/src/winshim.c`, `runtime/src/audio_stub_adapters.c`, and
`runtime/include/d2r/audio_stub_adapters.h`. The last two changed during handoff
with the separately owned opt-in Bink playback API. Its legacy lifecycle-NULL
setter now also removes frame callbacks. No playback binding is installed by
this module. These deltas were read, not recompiled or accepted; all green
claims above refer to the sealed `verify-rmis7b8n` source snapshot. The earlier
single-file observation remains historical, not the final drift inventory.
