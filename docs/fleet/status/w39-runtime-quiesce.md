# w39-runtime-quiesce

STATUS: done — owner-thread quiesce boundary implemented; READY TO COMMIT.
Only the tested frozen closure is reported green. No global aggregate, core-exit
edits/activation, boot, Apple launch, translation, installs, nested workers or
git writes performed. Inherited runtime adoption and join-error retry retained.

FILES (complete):
- platform/host/game_runtime.c
- platform/host/game_runtime.h
- tests/astra_wave33/game_runtime_prepare_test.c
- docs/fleet/GAME_RUNTIME_PREPARE.md
- docs/fleet/status/w39-runtime-quiesce.md
- docs/fleet/outbox/w39-runtime-quiesce.md

Quiesce closes admission/joins children/ends group before external media cleanup,
retaining dispatch/adapters/config/process token. Retire reuses it. BUSY and
INCOMPLETE retain resources; successful stages are idempotent. Same-thread
contract, old phase values and direct-retire callers preserved. Primary and
non-group native callback completion are external prerequisites, never claimed.

VERIFY (actual commands):

```sh
python3 -B build/w39-runtime-quiesce/verify.py
python3 tools/repo_guard.py tree
```

Final run: `build/w39-runtime-quiesce/verify-xif1aspa/`. Serial nice-10 compilers;
C11 Wall/Wextra/Werror; authored PE and real runtime/core/adapters; frozen inputs
in `source/`, SHA256 in `inputs.json`, expanded argv in gcc/clang/sanitize.command,
per-command .build.log/.test.log, `drift.json`.

Actual output (repeated test output shown once):

```text
gcc compile rc 0
gcc test rc 0
clang compile rc 0
clang test rc 0
sanitize compile rc 0
sanitize test rc 0
PASS validation, legacy exclusion, partially installed image rollback
PASS second-seed failure removes imported registry and persistence
PASS all 14 actual registrars fail after partial registration and retire
PASS post-registration cwd mutation rollback
PASS 3 sequential prepare/retire cycles, copied config, input, persistence,
     owner-thread/token exclusion and retry after actual arena release failure
PASS actual group binding refusal, closed-handle child BUSY retention,
     join-error + INCOMPLETE retry, quiesce/media/retire order, one successful join/end
DRIFT []
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Expected injected diagnostic in each test log:
`d2r-user32-adapters: registering USER32.dll!ChangeDisplaySettingsA failed`.
Earlier snapshot verify-iuqbztq9 also passed; final adds an explicit authored
cleanup hook that stays untouched on BUSY/INCOMPLETE and runs once before retire.
This hook proves ordering against real runtime state, not device/media playback.

Root re-run: commands above (fresh freeze), or retained frozen binaries:

```sh
timeout 25 build/w39-runtime-quiesce/verify-xif1aspa/gcc
timeout 25 build/w39-runtime-quiesce/verify-xif1aspa/clang
timeout 25 build/w39-runtime-quiesce/verify-xif1aspa/sanitize
```

PROPOSALS: w38-runtime-build preserve four existing adoption wrappers and
coordinate public API; w39-apple-completion can use the quiesce seam only on its
runtime owner thread. Outbox records both. Future app/media owners must add
primary/non-group callback fences and actual media cleanup; no such integration
is accepted here.

NEXT: root review/commit owned files and integrate quiesce into separately
assigned host lifecycle work before activating audio.
