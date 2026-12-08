# New host integration headers verification (w42-new-host-headers)

Maintained by w42-new-host-headers. Bounded standalone compile/link smoke
for exactly the three newly completed wave-42 host integration headers:

- `platform/host/cine_graphics_lock.h` (48475276…)
- `platform/host/cine_packed_present.h` (5eff79d4…)
- `platform/host/game_runtime_session.h` (835d3e9d…)

Per header: standalone C11 include probes (gcc AND clang, `-std=c11 -Wall
-Wextra -Werror`), C++17 include probes (g++ AND clang++, `-std=c++17 -Wall
-Wextra -Werror`; all three headers state the `extern "C"` contract
themselves, verified textually — a guard added or removed by surprise fails
the module), and a REAL C-OBJECT LINK: the module's actual implementation
closure is compiled to objects with gcc and linked into a C++17 caller main
(g++ AND clang++) which is executed. Address-of references prove every
published symbol resolves unmangled through the `extern "C"` contract.

The runner follows the finished w39-provider-headers pattern
(`tests/astra_wave21/public_header_verify.py`) READ-ONLY — nothing there is
imported, edited or re-run, and its fourteen-module public surface stays
with its owner. This is a focused wave-42 addition, not a duplicate.

Explicitly NOT in scope: every other header (the published public surface
belongs to w39-provider-headers); implementation behaviour beyond the
documented no-input/NULL-rejection paths; any source/header edits (none
were needed or made — no issue surfaced in the three headers themselves);
booting; real-game retranslation; the separate accepted early-Linux
gameplay closure (no macOS/iOS release claim attaches to anything here).

## Runner

`tests/astra_wave42/host_integration_headers_test.py` (Python stdlib only).
Each run authors its translation units into a unique
`build/w42-new-host-headers/run-<time>-<pid>-<rand>/` (probes, impl
objects, link mains, binaries, `verify.log`, `results.json`); the latest
commands also land in `build/w42-new-host-headers/last-verify.log`. Probes
include ONLY the target header — that is the standalone claim. Every
compiler/link/run invocation goes through `nice -n 10` and is strictly
SERIAL (one compiler at a time; no `-j`, no aggregate build, no global
matrix). Headers and implementation sources are hashed before the run and
re-hashed after; any change is reported as drift and fails the run.

Failure semantics (fail closed, no optional modules): absent header,
contract mismatch, probe compile failure (either compiler), impl source
absent/uncompilable, link failure, non-zero executed run, unresolved
explicit dependency, or drift — each FAILs the affected module/run; exit 0
iff every module passes every stage and drift is empty.

## Closures and explicit dependencies (nm-derived this wave)

`nm -u` on the compiled implementation objects, then the exact repo sources
defining those symbols:

- `cine_graphics_lock`: `cine_graphics_lock.c` + `cine_surface_owner.c` +
  `cine_surface_provider_bridge.c` + `address_space.c`, `-pthread`.
  Symbols: `d2r_cine_surface_owner_*` (owner), 
  `d2r_cine_surface_provider_bridge_services` (bridge),
  `d2r_mem_can_access`/`d2r_mem_host_ptr` (address space).
- `cine_packed_present`: `cine_packed_present.c` + `address_space.c`; no
  extra libs (`d2r_rgba_pack` is a static inline in `d2r/video_driver.h`;
  `d2r_video_backend` is completed inside that header, and the adapter
  stores a copy of the caller's table, so no backend object is needed).
- `game_runtime_session`: `game_runtime_session.c` + `game_runtime.c` +
  the w39-proven apple_session 15-source set (`apple_session.c`,
  `game_session.c`, `apple_lifecycle.c`, `apple_user32_input.c`,
  `apple_controls.c`, `user32_host_input.c`, `sdl_input.c`,
  `dsound_adapters.c`, `cpu.c`, `address_space.c`, `mixer.c`,
  `user32shim.c`, `dispatch.c`, `winshim.c`, `pe_image.c`) + the
  Makefile-proven game_runtime closure (`dispatch.c`, `cpu.c`,
  `address_space.c`, `pe_image.c`, `winshim.c`, `user32shim.c` + all
  fourteen registrar adapters; `d2r_register_shim` lives in `dispatch.c`,
  `d2r_trap` in `cpu.c`) — 31 sources total — with `-pthread -lm` and
  pkg-config `sdl3` (cflags empty, libs `-lSDL3`, logged per run; absence
  fails the affected stage truthfully). The Makefile's registrar linker
  wraps are NOT needed: no registration fixture is linked, only real
  implementations. All 31 objects compile clean under
  `-std=c11 -Wall -Wextra -Werror`.

## Modules and results (current run)

Run: `build/w42-new-host-headers/run-1791408740-728995-jqablk` (the
immediately prior run `run-1791408633-727959-yusmqk` is byte-for-byte the
same verdict — two consecutive green runs).
Tools: gcc (GCC) 16.1.1 20260430, clang version 22.1.8, g++/clang++ same
versions.

| module | header | extern "C" stated | C11 gcc | C11 clang | C++17 g++ | C++17 clang++ | impl gcc | C++ link |
|---|---|---|---|---|---|---|---|---|
| cine_graphics_lock | `platform/host/cine_graphics_lock.h` 48475276 | yes | PASS | PASS | PASS | PASS | PASS (4 objects) | PASS (g++, clang++, binary executed) |
| cine_packed_present | `platform/host/cine_packed_present.h` 5eff79d4 | yes | PASS | PASS | PASS | PASS | PASS (2 objects) | PASS (g++, clang++, binary executed) |
| game_runtime_session | `platform/host/game_runtime_session.h` 835d3e9d | yes | PASS | PASS | PASS | PASS | PASS (31 objects) | PASS (g++, clang++, binary executed) |

Frozen implementation-source hashes (sha256 prefixes, full set in
`results.json`): `cine_graphics_lock.c 741a8d59`,
`cine_surface_owner.c eb707825`,
`cine_surface_provider_bridge.c 99fbb9de`, `cine_packed_present.c
7e732a55`, `game_runtime_session.c cbe3cbfe`, `game_runtime.c 2906a635`,
`apple_session.c 38357f1b`, `address_space.c 839d0efd`,
`dispatch.c f6160425`, `cpu.c f318e00e`, `pe_image.c 87e2bcf3`,
`winshim.c 1dbac3b3` (plus the remaining closure members in
`results.json`).

Full frozen hashes, exact compiler commands and diagnostics:
`build/w42-new-host-headers/run-1791408740-728995-jqablk/{verify.log,results.json}`.

## Link mains (what actually ran, both g++ and clang++)

All authored bytes, real implementation closures, executed binaries. Only
documented no-input/NULL-rejection paths; nothing is booted, no arena is
created, no session is started, no backend hook is ever invoked, no real
game media is read:

- `cine_graphics_lock`: `create` rejects a NULL spec and (with a real spec
  address) a NULL clock callback — both before touching the gate or arena
  (both observed NULL returned); `lock_publish/unlock/release/resize/close`
  all reject a NULL handle with -1; `services(NULL)` returns the all-zero
  table per the bridge contract; `destroy(NULL)=0`.
- `cine_packed_present`: `create` rejects a non-Mode-A request, a NULL
  backend and a backend missing any required hook (name-set, zeroed-hook
  table; all three observed NULL); `resize(NULL)=-1`; `draw(NULL,…)=-1`;
  `destroy(NULL)` is a no-op. Mode/order macros `D2R_CINE_PRESENT_MODE_A`/
  `BGR0`/`RGB0` referenced.
- `game_runtime_session`: `adopt` rejects NULL handle slots, NULL hooks and
  a zeroed hooks table missing the REQUIRED steps (no runtime or session
  exists anywhere, so no fence is installed and nothing is joined);
  `borrow(NULL)=NULL`; `poll(NULL,…)=-1` with a reported message;
  `abort_unstarted(NULL,…)=-1` with a reported message;
  `destroy(NULL-ptr)=0` and `destroy(&NULL)=1` (documented idempotent
  forms).

## Reproduce

```sh
python3 tests/astra_wave42/host_integration_headers_test.py   # expect overall: PASS, exit 0
python3 tools/repo_guard.py tree                              # expect: clean, exit 0
```

## Limitations

- Syntax/linkage smoke plus the documented no-input contract paths only.
  Real lock/publish lifetime (w40 owner fixture), packed-present draw over
  a real owner (w41 owner fixture) and teardown composition with a prepared
  runtime + started session (w41/w40 fixtures) stay with their owners.
- Implementation objects are compiled with gcc only inside the link stage
  (the w39 design); C++ callers are proven with both g++ and clang++.
- sdl3 enters the `game_runtime_session` closure as an explicit, logged
  pkg-config dependency and fails the link truthfully when absent.
- Concurrent worktree: results bind to the frozen hashes above; peers'
  later edits are unaccepted drift by definition, re-run to refresh.
  `dispatch.c`/`cpu.c` are read-only consumed here (wave-42 worker-dispatch
  and exit owners own them); they are compiled, never edited.

## History

- w42-new-host-headers (2026-10-07): initial bounded verification of the
  three newly completed host integration headers; closures derived by
  `nm -u`; explicit sdl3 dependency logged; runs under
  `build/w42-new-host-headers/`. Runner is currently UNREGISTERED in
  `tools/check_test_registration.py` (proposal filed: MANUAL_ONLY curated
  entry, mirroring `tests/astra_wave21/public_header_verify.py`).
