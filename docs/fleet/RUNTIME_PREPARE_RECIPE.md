# Portable runtime-prepare recipe — post-quiesce game_runtime (24-wrap, no private runner)

Owner: `w40-runtime-recipe-update`, successor of the terminal historical
`w37-portable-runtime-recipe` recipe. This is the single documented standalone
reproduction of the **current pre-entry runtime-prepare verification**
([GAME_RUNTIME_PREPARE.md](GAME_RUNTIME_PREPARE.md), completed through the w37
thread-group adoption and the w39 owner-thread quiesce) that needs **no
ignored private runner**: it publishes the exact source closure, compiler
flags and the GNU ld `--wrap` set registered as `GAME_RUNTIME_WRAPS` in the
Makefile (**24 wraps**) as plain shell commands over the tracked worktree
inputs. Nothing is installed, no runner/checker/Makefile/header/runtime file
is edited, and no helper is copied into a tracked deliverable.

Rules observed by every command: run from the repository root, one nice-10
compiler at a time, fresh unique output directory per run under
`build/w40-runtime-recipe-update/`, C11 `-Wall -Wextra -Werror`. The fixture
loads an **authored** synthetic PE through the real loader and never executes
guest entry; no game archive is linked and no Blizzard bytes are used. The
fixture's stderr line about `USER32.dll!ChangeDisplaySettingsA` registration
is intentional fault injection, not a failure.

## Scope and exclusions

- The **current** pre-entry closure was sealed by root after the completed
  w39 quiesce: `build/w39-runtime-quiesce/verify-03bjpbxk` (GCC + Clang +
  clang sanitizer all passed, `drift.json` `[]` at sealing). The w37
  thread-group adoption (`w37-runtime-thread-adoption`) and the owner-thread
  quiesce (`w39-runtime-quiesce`) are completed owners; see
  [FLEET_WAVE40.md](../FLEET_WAVE40.md).
- `runtime/src/user32_adapters.c` and `runtime/src/user32shim.c` are owned
  and **actively upgraded** by `w40-user32-exit` (cooperative stop across
  USER32 callback boundaries), and other core inputs may drift at any time.
  At this task's freeze the live worktree differs from the sealed
  `verify-03bjpbxk` `inputs.json` in the USER32 files plus
  `runtime/src/dispatch.c` and `runtime/include/d2r/crt_native.h` (measured
  in the probes below; the shared tree keeps moving), so **every drifted
  closure file is excluded from every current claim** until its owner's
  upgrade is committed and a fresh sealed run is taken. The authoritative
  current drift list is the `worktree-drift.json` recorded next to each
  live-lane run under `build/w40-runtime-recipe-update/`.
- The registered Make targets `test-game-runtime-prepare` and
  `test-game-runtime-prepare-sanitize` build the same closure with the same
  24-wrap `GAME_RUNTIME_WRAPS` set. This recipe stays Make-free and edits no
  Makefile/checker (registration owned by `w40-focused-registration`); it
  documents the portable command equivalent of the registered targets.
- No aggregate/canonical build; no boot or gameplay run; no live activation.
  Nothing tracked is written except this doc and
  `tests/astra_wave37/test_runtime_prepare_recipe.py`.
- Per fleet etiquette run **one compiler per round**; do not re-run the whole
  gcc/clang/sanitizer failure matrix — the retained sealed snapshots below
  already carry that evidence, and repeating it proves nothing new.

## Input closure

Compiled inputs, in this exact order (unchanged since the w33 recording;
`game_runtime.h` plus every file under `runtime/include` close the include
side and are covered by the two `-I` flags):

- module: `platform/host/game_runtime.c`
- authored fixture: `tests/astra_wave33/game_runtime_prepare_test.c`
- core: `runtime/src/dispatch.c`, `runtime/src/cpu.c`,
  `runtime/src/address_space.c`, `runtime/src/pe_image.c`,
  `runtime/src/winshim.c`, `runtime/src/user32shim.c`
- the fourteen real lane adapters: `runtime/src/kernel32_memory_adapters.c`,
  `runtime/src/kernel32_process_adapters.c`,
  `runtime/src/kernel32_files_adapters.c`,
  `runtime/src/kernel32_sync_adapters.c`,
  `runtime/src/kernel32_text_adapters.c`, `runtime/src/advapi_adapters.c`,
  `runtime/src/user32_adapters.c`, `runtime/src/gdi32_adapters.c`,
  `runtime/src/misc_adapters.c`, `runtime/src/audio_stub_adapters.c`,
  `runtime/src/import_gap_adapters.c`,
  `runtime/src/kernel32_boot_adapters.c`,
  `runtime/src/socket_stub_adapters.c`, `runtime/src/winsock_adapters.c`

Link wrapper set — **24 wraps**, identical to `GAME_RUNTIME_WRAPS` in the
Makefile and sealed in `verify-03bjpbxk`: the twenty recorded at w33
(failure injection at actual mutation boundaries; each `__wrap_` forwards to
`__real_`, so **no stub replaces a real registrar** — all fourteen adapters
above are linked and execute):
`d2r_register_kernel32_memory`, `d2r_register_kernel32_process`,
`d2r_register_kernel32_files`, `d2r_register_kernel32_sync`,
`d2r_register_kernel32_text`, `d2r_register_advapi`,
`d2r_register_user32`, `d2r_register_gdi32`, `d2r_register_misc`,
`d2r_register_audio_stubs` (lane module `audio_stub`),
`d2r_register_import_gap`, `d2r_register_kernel32_boot`,
`d2r_register_socket_stubs` (lane module `socket_stub`),
`d2r_register_winsock`, `d2r_register_shim`,
`d2r_register_shim_ordinal`, `d2r_dispatch_add_image`,
`d2r_registry_import`, `d2r_kernel32_files_set_current_directory`,
`munmap`;
plus the four thread-group/quiesce boundaries introduced by the completed
w37 thread-group adoption and w39 quiesce: `d2r_mem_unmap`, `pthread_join`,
`d2r_thread_group_begin`, `d2r_thread_group_end`.

## Historical difference — the recorded w33 20-wrap command no longer links

The frozen w33 snapshots (`verify-rmis7b8n`, `verify-unw0q_yo`) recorded a
**20-wrap** closure. The upgraded authored fixture now also forwards to
`__real_d2r_thread_group_begin`, `__real_d2r_thread_group_end`,
`__real_pthread_join` and `__real_d2r_mem_unmap`, so replaying the old
20-wrap command against the current worktree stops at link (probe
`build/w40-runtime-recipe-update/old20wrap-probe-w40r1/`, 2026-10-07):

```text
game_runtime_prepare_test.c:(.text+0x3f0): undefined reference to `__real_d2r_thread_group_begin'
game_runtime_prepare_test.c:(.text+0x450): undefined reference to `__real_d2r_thread_group_end'
game_runtime_prepare_test.c:(.text+0x4e8): undefined reference to `__real_pthread_join'
game_runtime_prepare_test.c:(.text+0x558): undefined reference to `__real_d2r_mem_unmap'
exit 1
```

That failure is the expected **historical difference**, not a recipe defect:
the current closure is the 24-wrap set above. The w33 command remains valid
only for the w33 sealed snapshots under `build/w33-runtime-prepare/`
(HISTORICAL, below).

## Lane 1 — pre-entry prepare, worktree (GCC, WORKTREE/SEALED-SNAPSHOT-labeled)

```sh
mkdir -p build/w40-runtime-recipe-update
out=$(mktemp -d build/w40-runtime-recipe-update/prepare-gcc-XXXXXX)
nice -n 10 gcc -std=c11 -O0 -g -Wall -Wextra -Werror -fno-strict-aliasing \
  -Iruntime/include -Iplatform/host \
  platform/host/game_runtime.c tests/astra_wave33/game_runtime_prepare_test.c \
  runtime/src/dispatch.c runtime/src/cpu.c runtime/src/address_space.c \
  runtime/src/pe_image.c runtime/src/winshim.c runtime/src/user32shim.c \
  runtime/src/kernel32_memory_adapters.c \
  runtime/src/kernel32_process_adapters.c \
  runtime/src/kernel32_files_adapters.c runtime/src/kernel32_sync_adapters.c \
  runtime/src/kernel32_text_adapters.c runtime/src/advapi_adapters.c \
  runtime/src/user32_adapters.c runtime/src/gdi32_adapters.c \
  runtime/src/misc_adapters.c runtime/src/audio_stub_adapters.c \
  runtime/src/import_gap_adapters.c runtime/src/kernel32_boot_adapters.c \
  runtime/src/socket_stub_adapters.c runtime/src/winsock_adapters.c \
  -Wl,--wrap=d2r_register_kernel32_memory \
  -Wl,--wrap=d2r_register_kernel32_process \
  -Wl,--wrap=d2r_register_kernel32_files -Wl,--wrap=d2r_register_kernel32_sync \
  -Wl,--wrap=d2r_register_kernel32_text -Wl,--wrap=d2r_register_advapi \
  -Wl,--wrap=d2r_register_user32 -Wl,--wrap=d2r_register_gdi32 \
  -Wl,--wrap=d2r_register_misc -Wl,--wrap=d2r_register_audio_stubs \
  -Wl,--wrap=d2r_register_import_gap -Wl,--wrap=d2r_register_kernel32_boot \
  -Wl,--wrap=d2r_register_socket_stubs -Wl,--wrap=d2r_register_winsock \
  -Wl,--wrap=d2r_register_shim -Wl,--wrap=d2r_register_shim_ordinal \
  -Wl,--wrap=d2r_dispatch_add_image -Wl,--wrap=d2r_registry_import \
  -Wl,--wrap=d2r_kernel32_files_set_current_directory -Wl,--wrap=munmap \
  -Wl,--wrap=d2r_mem_unmap -Wl,--wrap=pthread_join \
  -Wl,--wrap=d2r_thread_group_begin -Wl,--wrap=d2r_thread_group_end \
  -pthread -lm -o "$out/prepare"
nice -n 10 "$out/prepare"
```

This compiles the **current worktree** sources. Label any result precisely:
**WORKTREE** only while the worktree closure still matches the sealed
`verify-03bjpbxk` `inputs.json` hashes; once an active owner drifts any
closure file the worktree is **excluded from every current claim** and the
same published command instead re-verifies the sealed snapshot `source/`
copy, labeled **SEALED-SNAPSHOT** (the drift frozen in `worktree-drift.json`
next to the run — see *Recipe regression*). A portable lane run is a
point-in-time observation of whatever it compiled; because closure inputs
are uncommitted or dirty (see *No fresh HEAD claim*), no lane result proves
anything about HEAD. Expected exit 0 and the fixture PASS lines ending
`PASS actual group binding refusal, closed-handle child BUSY retention,
join-error + INCOMPLETE retry, quiesce/media/retire order, one successful
join/end` (plus the intentional USER32 stderr line).

## Lane 2 — sanitizer variant (clang, as recorded for verify-03bjpbxk)

The accepted post-quiesce snapshot recorded its sanitizer lane as **clang**
with the sanitizer flags prepended at `-O0`. Same closure, same 24 wraps:

```sh
mkdir -p build/w40-runtime-recipe-update
out=$(mktemp -d build/w40-runtime-recipe-update/prepare-san-XXXXXX)
nice -n 10 clang -fsanitize=address,undefined -fno-omit-frame-pointer \
  -std=c11 -O0 -g -Wall -Wextra -Werror -fno-strict-aliasing \
  -Iruntime/include -Iplatform/host \
  platform/host/game_runtime.c tests/astra_wave33/game_runtime_prepare_test.c \
  runtime/src/dispatch.c runtime/src/cpu.c runtime/src/address_space.c \
  runtime/src/pe_image.c runtime/src/winshim.c runtime/src/user32shim.c \
  runtime/src/kernel32_memory_adapters.c \
  runtime/src/kernel32_process_adapters.c \
  runtime/src/kernel32_files_adapters.c runtime/src/kernel32_sync_adapters.c \
  runtime/src/kernel32_text_adapters.c runtime/src/advapi_adapters.c \
  runtime/src/user32_adapters.c runtime/src/gdi32_adapters.c \
  runtime/src/misc_adapters.c runtime/src/audio_stub_adapters.c \
  runtime/src/import_gap_adapters.c runtime/src/kernel32_boot_adapters.c \
  runtime/src/socket_stub_adapters.c runtime/src/winsock_adapters.c \
  -Wl,--wrap=d2r_register_kernel32_memory \
  -Wl,--wrap=d2r_register_kernel32_process \
  -Wl,--wrap=d2r_register_kernel32_files -Wl,--wrap=d2r_register_kernel32_sync \
  -Wl,--wrap=d2r_register_kernel32_text -Wl,--wrap=d2r_register_advapi \
  -Wl,--wrap=d2r_register_user32 -Wl,--wrap=d2r_register_gdi32 \
  -Wl,--wrap=d2r_register_misc -Wl,--wrap=d2r_register_audio_stubs \
  -Wl,--wrap=d2r_register_import_gap -Wl,--wrap=d2r_register_kernel32_boot \
  -Wl,--wrap=d2r_register_socket_stubs -Wl,--wrap=d2r_register_winsock \
  -Wl,--wrap=d2r_register_shim -Wl,--wrap=d2r_register_shim_ordinal \
  -Wl,--wrap=d2r_dispatch_add_image -Wl,--wrap=d2r_registry_import \
  -Wl,--wrap=d2r_kernel32_files_set_current_directory -Wl,--wrap=munmap \
  -Wl,--wrap=d2r_mem_unmap -Wl,--wrap=pthread_join \
  -Wl,--wrap=d2r_thread_group_begin -Wl,--wrap=d2r_thread_group_end \
  -pthread -lm -o "$out/prepare"
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
  nice -n 10 "$out/prepare"
```

(The frozen w33 snapshots recorded a different sanitizer shape — gcc at
`-O1` with the sanitizer flags appended after `-o`; that is part of the
historical difference and is not the current lane.)

## Clang

Clang takes **exactly the same arguments as GCC** for the plain lane (that
is how `verify-03bjpbxk/clang.command` was recorded); the sanitizer Lane 2
is itself clang-based as recorded. Running additional clang rounds here is
optional and must stay a single round — do not repeat the full
multi-compiler matrix.

## Accepted snapshot — verify-03bjpbxk (root, post-quiesce; current evidence)

`build/w39-runtime-quiesce/verify-03bjpbxk` is root's accepted run taken
after the completed w39 quiesce: GCC + Clang + clang sanitizer all passed,
`drift.json` `[]` at sealing; `inputs.json` seals every input hash and
`source/` holds the sealed closure copy. Re-run a retained binary only to
re-display recorded evidence; the binaries and sealed sources live under the
ignored `build/` tree and are **not rebuilt** by this recipe:

```sh
build/w39-runtime-quiesce/verify-03bjpbxk/gcc
build/w39-runtime-quiesce/verify-03bjpbxk/clang
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
  build/w39-runtime-quiesce/verify-03bjpbxk/sanitize
```

A green line from a retained binary proves the **sealed snapshot**, never
the worktree or HEAD.

## Historical proof — frozen w33 snapshots (HISTORICAL, do not treat as current)

Two sealed runs are retained as **historical proof** of the completed w33
pre-entry prepare (the 20-wrap closure); they are terminal evidence, frozen,
and **not rebuilt**:

- `build/w33-runtime-prepare/verify-rmis7b8n` — the terminal w33 snapshot
  (GCC + Clang + sanitizer all passed). Its `inputs.json` seals every input
  hash; `drift.json`/`final-drift.json` are empty; its
  `handoff-drift.json` records the three files that changed afterwards
  (`runtime/src/winshim.c`, `runtime/src/audio_stub_adapters.c`,
  `runtime/include/d2r/audio_stub_adapters.h`) — read, not recompiled.
- `build/w33-runtime-prepare/verify-unw0q_yo` — the root run taken just
  before the w37 thread adoption began (GCC + Clang passed, empty drift).

```sh
build/w33-runtime-prepare/verify-rmis7b8n/gcc
build/w33-runtime-prepare/verify-rmis7b8n/clang
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
  build/w33-runtime-prepare/verify-rmis7b8n/sanitize
python3 tools/repo_guard.py tree
```

A green line from a retained binary proves the **sealed snapshot**, never
the worktree or HEAD. The w33 commands are the 20-wrap set whose worktree
replay now fails at link (see *Historical difference*); they verify only the
w33 sealed `source/` copies.

## No fresh HEAD claim until dependencies are committed

This recipe makes **no fresh HEAD claim**. At this task's freeze:
`platform/host/game_runtime.c`, `platform/host/game_runtime.h` and
`tests/astra_wave33/game_runtime_prepare_test.c` are **untracked** files,
`runtime/src/winshim.c` is modified, and `runtime/src/user32_adapters.c` /
`runtime/src/user32shim.c` (active `w40-user32-exit`) plus other drifted
core inputs are dirty against HEAD. Until the closure inputs are committed,
the reproducible artifact is this recipe plus the sealed snapshot evidence
(`verify-03bjpbxk` current; the w33 snapshots historical); a portable lane
run is a point-in-time observation of whatever it compiled. Only after the
dependency commits and a fresh sealed run may a HEAD-level claim be made.

## Recipe regression

```sh
python3 tests/astra_wave37/test_runtime_prepare_recipe.py
```

Static, deterministic, no compiler required: re-parses this doc, checks both
worktree lanes token-for-token against the literal recorded closures
(embedded authored constants, not copied helper code) — the current 24-wrap
set as sealed in `verify-03bjpbxk` and, read-only, the frozen w33 20-wrap
commands — verifies every closure input exists, that the fixture forwards
every wrapped boundary (fourteen real registrars, the six extra mutation
boundaries and the four quiesce boundaries) to its real implementation
without replacing any registrar, that commands stay portable (no
`verify.py`, no `make`, no `priv/`, outputs only under
`build/w40-runtime-recipe-update/`), that the historical difference and
snapshot labels are published, and that no fresh HEAD claim is made while
closure inputs are uncommitted. When the ignored snapshot directories exist
they are cross-checked read-only against the recorded
`gcc.command`/`clang.command`/`sanitize.command` and `inputs.json`.
Opt-in bounded live lane (`D2R_RUNTIME_RECIPE_LIVE=1`, exactly ONE nice-10
gcc compile + run, unique dir under `build/w40-runtime-recipe-update/`,
sha256 input manifest):

- **WORKTREE** label when the worktree closure still matches the sealed
  `verify-03bjpbxk` `inputs.json` hashes;
- **SEALED-SNAPSHOT** label otherwise (drift recorded in
  `worktree-drift.json` in the run dir): the same published command then
  re-verifies the sealed snapshot `source/` copy, reproducing the accepted
  post-quiesce evidence without the private runner. The worktree itself
  stays excluded from every claim.

```sh
D2R_RUNTIME_RECIPE_LIVE=1 \
  python3 tests/astra_wave37/test_runtime_prepare_recipe.py
```

## Evidence (2026-10-07, this worktree)

### Recipe regression (static, deterministic)

```text
$ python3 tests/astra_wave37/test_runtime_prepare_recipe.py
Ran 23 tests in 0.013s
OK (skipped=1)        # the one skip is the opt-in live compile lane
```

### Old 20-wrap command worktree probe (expected link failure)

`build/w40-runtime-recipe-update/old20wrap-probe-w40r1/` — the recorded w33
20-wrap command against today's worktree compiles clean, then fails at link
exactly as documented under *Historical difference*:

```text
game_runtime_prepare_test.c:(.text+0x3f0): undefined reference to `__real_d2r_thread_group_begin'
game_runtime_prepare_test.c:(.text+0x450): undefined reference to `__real_d2r_thread_group_end'
game_runtime_prepare_test.c:(.text+0x4e8): undefined reference to `__real_pthread_join'
game_runtime_prepare_test.c:(.text+0x558): undefined reference to `__real_d2r_mem_unmap'
game_runtime_prepare_test.c:(.text+0x3340): undefined reference to `__real_pthread_join'
exit 1
```

### Current 24-wrap worktree probe (WORKTREE-DRIFTED, point-in-time only)

Same Lane 1 command, unique dir
`build/w40-runtime-recipe-update/worktree-probe-w40r1/`: compiles, links and
runs green (exit 0, all PASS lines including the new group-binding one), but
the run froze `worktree-drift.json` with **4 drifted closure files** vs the
sealed `verify-03bjpbxk` inputs — `runtime/include/d2r/crt_native.h`,
`runtime/src/dispatch.c`, `runtime/src/user32_adapters.c`,
`runtime/src/user32shim.c` — so this observation is excluded from every
current claim: the USER32 files are mid-upgrade by `w40-user32-exit` and the
shared tree kept moving during this task (the drift list grew from 2 files
to 4 to 6 across three measurements in one evening — USER32 adapters/shim,
then `dispatch.c` + `crt_native.h`, then `winshim.c` + `winshim.h`).

### Opt-in bounded live compile (ONE compiler, ONE compile, ONE run)

```text
$ D2R_RUNTIME_RECIPE_LIVE=1 \
  python3 tests/astra_wave37/test_runtime_prepare_recipe.py
Ran 23 tests in 2.452s
OK
SEALED-SNAPSHOT live lane run dir:
  build/w40-runtime-recipe-update/20261007T2308CEST-vdagl_jg
```

Because the worktree closure had drifted from the sealed inputs, the lane
recorded `worktree-drift.json` (6 files at run time:
`runtime/include/d2r/crt_native.h`, `runtime/include/d2r/winshim.h`,
`runtime/src/dispatch.c`, `runtime/src/user32_adapters.c`,
`runtime/src/user32shim.c`, `runtime/src/winshim.c`), compiled the sealed
`verify-03bjpbxk/source` copy instead, ran it, and kept `gcc.build.log`,
`gcc.test.log`, the sha256 `inputs.json` and the `prepare` binary in the run
dir. The recorded run output ends:

```text
PASS 3 sequential prepare/retire cycles, copied config, input, persistence,
     owner-thread/token exclusion and retry after actual arena release failure
PASS actual group binding refusal, closed-handle child BUSY retention,
     join-error + INCOMPLETE retry, quiesce/media/retire order, one successful join/end
```

### Historical evidence (retained snapshots, quoted from recorded logs)

`verify-03bjpbxk` (accepted, post-quiesce): `gcc.test.log`, `clang.test.log`
and `sanitize.test.log` all end with the same PASS lines quoted above;
`drift.json` is `[]`. `verify-rmis7b8n` (terminal w33): `gcc.test.log`,
`clang.test.log` and `sanitize.test.log` all end with the four prepare PASS
lines (`validation, legacy exclusion ...` through `all 14 actual registrars
fail after partial registration and retire`); `drift.json` and
`final-drift.json` are `[]`; `handoff-drift.json` lists
`runtime/src/winshim.c`, `runtime/src/audio_stub_adapters.c`,
`runtime/include/d2r/audio_stub_adapters.h` (read, not recompiled).
`verify-unw0q_yo` (root, pre-adoption): `gcc.test.log` and `clang.test.log`
end with the same PASS lines; `drift.json` is `[]`. No snapshot was
recompiled for this task; the retained-binary rerun commands above
re-display recorded results only.

### Tree guard

```text
$ python3 tools/repo_guard.py tree
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```
