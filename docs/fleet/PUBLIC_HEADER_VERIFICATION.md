# Public header standalone verification (w39-provider-headers)

Maintained by w39-provider-headers (successor to w36-headers-cine; before
that w31-headers-next; originally authored by w21-header-check,
fail-closed semantics by w25-cpp-fail-closed). Scope: the four wave-21/23
public headers, the three now-stable wave-31 public headers
(`d2s_initial.h`, `cine_frame_copy.h`, `game_audio_binding.h`), the three
now-stable wave-36 cine public headers (`cine.h`, `cine_frame_session.h`,
`cine_decoder_bridge.h`) and, new this wave, the three now-completed cine
public APIs: `cine_binding.h` (checked twice — once as the documented
LIFECYCLE-ONLY build with no opt-in define and no new dependencies, once
as the documented OPT-IN PLAYBACK build with the exact flag
`-DD2R_CINE_BINDING_PLAYBACK` over the real decoder closure),
`cine_playback_provider.h` (same exact opt-in flag, which its
implementation `#error`s without) and `cine_surface_owner.h` (no flags;
the documented owner + arena + `-pthread` closure) — fourteen module
entries over thirteen distinct headers. All are checked for standalone C11
compilation with GCC and Clang, and C++ compilation where the header
itself states an `extern "C"` contract (all fourteen entries do). Where
that contract is stated, a C++ caller is additionally linked against the
published C implementation objects and executed, proving the linkage end
to end (a missing `extern "C"` would surface as mangled undefined symbols
at link time).

Explicitly NOT in scope: the NEWLY ACTIVE wave-39 surfaces —
`cine_surface_provider_bridge.{h,c}` (w39-surface-compose) and the w39
apple-session/game-runtime APIs (their owners) — adding them now would
invite churn against active edits; implementation changes; a full audit of
every public header in the repo; boot/runtime execution; and full API
lifecycle behaviour (the link checks exercise documented no-input paths
only; see Limitations). No header edits were needed or made: every checked
header already states the `extern "C"` contract itself.

## Runner

`tests/astra_wave21/public_header_verify.py` (Python stdlib only). Each run
authors its translation units into a unique directory
`build/w39-provider-headers/run-<time>-<pid>-<rand>/` (probes,
implementation objects, link mains, binaries, `verify.log`,
`results.json`). Headers and implementation sources are hashed before and
re-hashed after the run; any change is reported as drift and fails the
run. Absence of the explicitly optional module's header (`apple_resources`)
is classified `SKIP`, not a failure. (Earlier run history remains under
`build/w36-headers-cine/`, `build/w31-headers-next/`,
`build/w25-cpp-fail-closed/` and `build/w21-header-check/`; none of those
directories is written any more.)

New runner capability (w39, purely additive): a module may declare
`probe_cflags` — exact opt-in flags applied to every authored TU of that
module (C11 probes, C++ probes and the C++ link mains alike). Modules
without `probe_cflags` behave exactly as before.

## Failure semantics (unchanged since w25 — fail closed)

| condition | required module | explicitly optional module |
|---|---|---|
| header absent | FAIL | SKIP (truthful: unavailable ≠ failure) |
| C11 compile fails (gcc or clang) | FAIL | FAIL |
| stated `extern "C"` contract contradicts the expected contract (guard added or removed by surprise) | FAIL | FAIL |
| contract-stated C++ compile fails | FAIL | FAIL |
| C++→C link fails (undefined/mangled symbols) or linked run exits non-zero | FAIL | FAIL |
| required implementation source absent | **FAIL (prereq)** | SKIP (truthful reason recorded) |
| implementation source fails to compile | **FAIL (compile impl)** | SKIP (truthful reason recorded) |
| compiler tool unavailable | SKIP | SKIP |

For a required contract-stated module the C++→C link proof is part of the
published contract; when it cannot be attempted (source absent, compile
failure, empty closure) the module fails closed. Optionally-published
modules keep the SKIP classification with the exact reason recorded in
`results.json`.

## FFmpeg: explicit optional dependency, fail-closed link

Three closures now touch the published decoder `platform/host/cine_ffmpeg.c`:
the `cine` and `cine_decoder_bridge` modules (as before) and the new
`cine_binding_playback` / `cine_playback_provider` closures (the binding's
opt-in playback half links `cine_decoder_bridge.c`, which needs the real
decoder). The dependency is EXPLICIT: five pkg-config packages
(`libavformat libavcodec libswscale libswresample libavutil`) are resolved
per run and logged (cflags and libs), plus `-lm`. Resolved this run:
cflags empty (default include path), libs `-lavformat -lavcodec -lswscale
-lswresample -lavutil`. A missing FFmpeg does NOT soften anything: the
impl compile or link fails truthfully and the module FAILs (never a SKIP).
The required-impl-source rule is independent of it (negative controls H
and L prove this). `cine_ffmpeg.c`'s CLI half is `#ifdef D2R_CINE_CLI` and
stays out of every closure: no SDL is linked into the cine modules, and no
`cine_binding.c`-less routing, audio adapter, winshim-only or canonical
archive shortcut is taken.

## Modules and results (current run)

Run: `build/w39-provider-headers/run-1791407688-697157-cubmh5e5` (the
newest run over the current worktree bytes). Mid-wave drift, reported
honestly: `runtime/src/dispatch.c`, `runtime/src/user32shim.c` and
`runtime/src/winshim.c` changed while this wave was in flight (their
active owners: `2b73b301→d758edd4`, `8059d245→9488ffa1`,
`1cfe2591→58d01fa3`). The earlier green run
`build/w39-provider-headers/run-1791406565-655260-hrm92u25` froze the old
bytes (PASS, exit 0); the run cited below re-froze the new bytes and also
passes — the closure is green across both sides of the drift, and each
run re-hashes its own frozen inputs.
Tools: gcc (GCC) 16.1.1 20260430, clang version 22.1.8, g++/clang++ same
versions. Flags: `-std=c11` / `-std=c++11 -Wall -Wextra -Werror`, `nice -n
10`.

| module | header (sha256 prefix) | extern "C" stated | C11 gcc | C11 clang | C++ (contract) | C++ link |
|---|---|---|---|---|---|---|
| d2s_itemdb | `runtime/include/d2r/d2s_itemdb.h` 7c6e5a76 | yes | PASS | PASS | PASS | PASS (g++, clang++, binary executed) |
| seh_activation | `runtime/include/d2r/seh_activation.h` 1ba92780 | yes | PASS | PASS | PASS | PASS (g++, clang++, binary executed) |
| apple_session | `platform/apple/apple_session.h` e3feb62d | yes | PASS | PASS | PASS | PASS (g++, clang++, binary executed) |
| apple_resources | `platform/apple/apple_resources.h` 0854e2de | yes | PASS | PASS | PASS | PASS (g++, clang++, binary executed) |
| d2s_initial | `runtime/include/d2r/d2s_initial.h` 35228e3f | yes | PASS | PASS | PASS | PASS (g++, clang++, binary executed) |
| cine_frame_copy | `platform/host/cine_frame_copy.h` ecd024ee | yes | PASS | PASS | PASS | PASS (g++, clang++, binary executed) |
| game_audio_binding | `platform/host/game_audio_binding.h` 605ef933 | yes | PASS | PASS | PASS | PASS (g++, clang++, binary executed) |
| cine | `platform/host/cine.h` 7ad850b7 | yes | PASS | PASS | PASS | PASS (g++, clang++, binary executed) |
| cine_frame_session | `platform/host/cine_frame_session.h` 1b072d7c | yes | PASS | PASS | PASS | PASS (g++, clang++, binary executed) |
| cine_decoder_bridge | `platform/host/cine_decoder_bridge.h` 8476406f | yes | PASS | PASS | PASS | PASS (g++, clang++, binary executed) |
| cine_binding (lifecycle) | `platform/host/cine_binding.h` eee634bc | yes | PASS | PASS | PASS | PASS (g++, clang++, binary executed) |
| cine_binding_playback (opt-in `-DD2R_CINE_BINDING_PLAYBACK`) | `platform/host/cine_binding.h` eee634bc | yes | PASS | PASS | PASS | PASS (g++, clang++, binary executed) |
| cine_playback_provider (opt-in `-DD2R_CINE_BINDING_PLAYBACK`) | `platform/host/cine_playback_provider.h` 11f257e7 | yes | PASS | PASS | PASS | PASS (g++, clang++, binary executed) |
| cine_surface_owner | `platform/host/cine_surface_owner.h` 1ba0e47c | yes | PASS | PASS | PASS | PASS (g++, clang++, binary executed) |

```text
d2s_itemdb          PASS  externC=True  C11/gcc=PASS C11/clang=PASS C++/g++=PASS C++/clang++=PASS C++ link/g++=PASS(run) C++ link/clang++=PASS(run)
seh_activation      PASS  externC=True  C11/gcc=PASS C11/clang=PASS C++/g++=PASS C++/clang++=PASS C++ link/g++=PASS(run) C++ link/clang++=PASS(run)
apple_session       PASS  externC=True  C11/gcc=PASS C11/clang=PASS C++/g++=PASS C++/clang++=PASS C++ link/g++=PASS(run) C++ link/clang++=PASS(run)
apple_resources     PASS  externC=True  C11/gcc=PASS C11/clang=PASS C++/g++=PASS C++/clang++=PASS C++ link/g++=PASS(run) C++ link/clang++=PASS(run)
d2s_initial         PASS  externC=True  C11/gcc=PASS C11/clang=PASS C++/g++=PASS C++/clang++=PASS C++ link/g++=PASS(run) C++ link/clang++=PASS(run)
cine_frame_copy     PASS  externC=True  C11/gcc=PASS C11/clang=PASS C++/g++=PASS C++/clang++=PASS C++ link/g++=PASS(run) C++ link/clang++=PASS(run)
game_audio_binding  PASS  externC=True  C11/gcc=PASS C11/clang=PASS C++/g++=PASS C++/clang++=PASS C++ link/g++=PASS(run) C++ link/clang++=PASS(run)
cine                PASS  externC=True  C11/gcc=PASS C11/clang=PASS C++/g++=PASS C++/clang++=PASS C++ link/g++=PASS(run) C++ link/clang++=PASS(run)
cine_frame_session  PASS  externC=True  C11/gcc=PASS C11/clang=PASS C++/g++=PASS C++/clang++=PASS C++ link/g++=PASS(run) C++ link/clang++=PASS(run)
cine_decoder_bridge PASS  externC=True  C11/gcc=PASS C11/clang=PASS C++/g++=PASS C++/clang++=PASS C++ link/g++=PASS(run) C++ link/clang++=PASS(run)
cine_binding        PASS  externC=True  C11/gcc=PASS C11/clang=PASS C++/g++=PASS C++/clang++=PASS C++ link/g++=PASS(run) C++ link/clang++=PASS(run)
cine_binding_playback PASS externC=True  C11/gcc=PASS C11/clang=PASS C++/g++=PASS C++/clang++=PASS C++ link/g++=PASS(run) C++ link/clang++=PASS(run)
cine_playback_provider PASS externC=True C11/gcc=PASS C11/clang=PASS C++/g++=PASS C++/clang++=PASS C++ link/g++=PASS(run) C++ link/clang++=PASS(run)
cine_surface_owner  PASS  externC=True  C11/gcc=PASS C11/clang=PASS C++/g++=PASS C++/clang++=PASS C++ link/g++=PASS(run) C++ link/clang++=PASS(run)
frozen source drift: none
overall: PASS  (exit 0)
```

### Wave-39 closures (exact opt-in flags and real sources)

- `cine_binding` (lifecycle): NO opt-in define. Real closure =
  `cine_binding.c` + `audio_stub_adapters.c` + `dispatch.c` + `cpu.c` +
  `pe_image.c` + `winshim.c` + `address_space.c`, linked with
  `-pthread -lm`. Note: the wave-23 legacy recipe omitted
  dispatch/cpu/pe_image only because its authored test defined `d2r_trap`
  itself; a real-sources closure may not, since `d2r_register_shim` lives
  in `dispatch.c` and `d2r_trap` in `cpu.c` (proved empirically: the
  short closure fails to link with exactly those undefined symbols).
- `cine_binding_playback`: the SAME header with the exact opt-in flag
  `-DD2R_CINE_BINDING_PLAYBACK` on the implementation AND every authored
  TU. Real closure = the documented CINE_PLAYBACK_BINDING.md link set:
  binding, `cine_decoder_bridge.c`, `cine_frame_session.c`,
  `cine_frame_copy.c`, the published decoder `cine_ffmpeg.c` and the
  runtime register/trap/arena/file-shim modules, with the explicit
  pkg-config FFmpeg packages plus `-pthread -lm`.
- `cine_playback_provider`: exact opt-in flag `-DD2R_CINE_BINDING_PLAYBACK`
  (the implementation `#error`s without it — negative control M pins
  this). Real closure = the provider on top of the exact playback-binding
  closure above (CINE_PLAYBACK_PROVIDER.md link set), same FFmpeg packages
  plus `-pthread -lm`. The global playback setter
  `d2r_audio_set_bink_playback` is NEVER called: no playback table is
  installed anywhere in these checks.
- `cine_surface_owner`: no flags. Real closure = `cine_surface_owner.c` +
  `address_space.c` (the CINE_SURFACE_OWNER.md documented set), compiled
  and linked with `-pthread`.

### Wave-39 link mains (what actually ran, both g++ and clang++)

All authored bytes, no stubs, exact implementation closures, real linked
binaries executed. No cine real media is read or decoded anywhere; no
arena is created; no decoder is opened by the new mains at all (the only
decoder open in the whole suite remains the documented open-failure path
on authored zero bytes inside the `cine` and `cine_decoder_bridge`
modules).

- `cine_binding` (lifecycle main): `create(NULL mem)` and
  `create(NULL mem, NULL backend)` both return NULL — the well-formed
  authored backend table is never invoked because create rejects before
  any callback; `reset(NULL)=0`, `destroy(NULL)=0` per the published
  contract; `d2r_cine_binding_callbacks` referenced by address only (the
  header documents no NULL behaviour for it, so it is never called).
  Observed: `create(NULL mem)=1`, `create(NULL mem, NULL backend)=1`,
  `binding lifecycle no-input contract paths ok`.
- `cine_binding_playback` (opt-in main): `create_playback(NULL mem)`
  returns NULL; every playback operation rejects a NULL binding
  (`do_frame/next` → `D2R_CINE_SESSION_INVALID`, `wait/copy` →
  `-1`/`D2R_CINE_COPY_INVALID`); the metadata query rejects with its
  output CLEARED per the header ("clears output on rejection";
  `metadata(NULL)=-1 cleared=1` observed over a 0xA5-poisoned output) and
  also rejects a NULL out; lifecycle `reset(NULL)/destroy(NULL)` remain
  success-0 no-ops.
- `cine_playback_provider` (opt-in main): create rejects a NULL services
  table, a table with `monotonic_ns` NULL, a table with `with_surface`
  NULL, and a complete table over a NULL arena (the inner playback
  binding cannot be created; the provider rolls back and frees) — all
  four observed `=1` (NULL returned); `callbacks(NULL)` returns the
  documented invalid all-zero table (`version=0`, `context=(nil)`, every
  function pointer NULL); `destroy(NULL)=0`. The authored clock/surface
  callbacks are never invoked. The exact 6-parameter `with_surface`
  signature (whose fifth parameter is the `d2r_cine_surface_use` scoped-
  use type) is exercised by both probe and main.
- `cine_surface_owner` (main): create rejects NULL arena, NULL context
  and NULL gate (the gate mutex is initialized but never locked — create
  rejects before touching it); `allocate/lock/unlock/with_locked_
  destination/protect/release/close` all reject a NULL owner with -1; a
  failed lock leaves its output token untouched (poisoned sentinel
  verified intact) per "All output parameters are untouched on
  rejection"; a failed `with_locked_destination` leaves `*use_result`
  untouched (the callback never ran); `close(NULL)=-1` (owner retained
  for retry) and `destroy(NULL)=0`. Observed: `surface owner no-input
  contract paths ok`.

Frozen implementation-source hashes for the new modules (full set in
`results.json`; 45 frozen inputs, as frozen by the current run):
`cine_binding.h eee634bc`,
`cine_binding.c d3dc211b`, `cine_playback_provider.h 11f257e7`,
`cine_playback_provider.c d20e7800`, `cine_surface_owner.h 1ba0e47c`,
`cine_surface_owner.c eb707825`, `audio_stub_adapters.c 7fc91e16`,
`dispatch.c d758edd4`, `cpu.c f318e00e`, `pe_image.c 87e2bcf3`,
`winshim.c 58d01fa3` (plus the wave-31/36 closures unchanged:
`cine_frame_copy.h ecd024ee` / `.c c2cb9648`,
`cine_frame_session.h 1b072d7c` / `.c 15c79844`,
`cine_decoder_bridge.h 8476406f` / `.c 939a80bd`, `cine.h 7ad850b7`,
`cine_ffmpeg.c 520baf8b`, `address_space.c 839d0efd` — byte-identical to
the wave-36 freeze, so the ten prior modules' closures are preserved).

Full frozen hashes, exact compiler commands and diagnostics:
`build/w39-provider-headers/run-1791407688-697157-cubmh5e5/{verify.log,results.json}`
(earlier green run over the pre-drift bytes:
`run-1791406565-655260-hrm92u25/`).

## Negative controls (authored, private)

`build/w39-provider-headers/negative_ctrl.py` imports the real checker and
mutates it in memory only (nothing under `tests/` is touched); each
control gets its own unique run dir. All fourteen must be CAUGHT (module
FAIL, overall FAIL, checker exit 1):

| control | injected defect | expected hard failure |
|---|---|---|
| A | `detect_externc` reports False for `d2s_initial.h` (guard removed by surprise) | contract mismatch FAIL |
| B | `game_audio_binding` closure starved to `address_space.c` (no published symbols) | C++ link FAIL, exact `undefined reference to d2r_game_audio_*`, both compilers |
| C | `d2s_initial` closure lists a contract-stated source that does not exist | prereq FAIL (missing-sources control; fail-closed semantics from w25, pinned on a wave-31 module) |
| D | `cine_frame_copy` closure points at an authored source that fails to compile (`neg_inputs/w36_compile_failure.c`, undeclared identifier) | compile-impl FAIL |
| E | `game_audio_binding` closure lists `platform/host/w31_negative_missing_impl.c` (never published) | prereq FAIL (missing-sources control on the SDL3-dependent module: the optional external dependency does not soften the required-source rule) |
| F | `detect_externc` reports False for `cine.h` (guard removed by surprise on the decoder surface) | contract mismatch FAIL (w36) |
| G | `cine_frame_session` closure starved to `address_space.c` (no published session symbols) | C++ link FAIL, exact `undefined reference to d2r_cine_frame_session_*`, both compilers (w36) |
| H | `cine_decoder_bridge` closure lists `platform/host/w36_negative_missing_impl.c` (never published) | prereq FAIL — the explicit/logged FFmpeg dependency does not soften the required-source rule (w36) |
| I | `cine` closure points at an authored source that includes `cine.h` but fails to compile (`neg_inputs/w36_cine_compile_failure.c`) | compile-impl FAIL with the exact gcc diagnostic (w36) |
| J | `detect_externc` reports False for `cine_binding.h` (guard removed by surprise on the completed binding surface) | contract mismatch FAIL on BOTH modules sharing the header (`cine_binding`, `cine_binding_playback`) (w39) |
| K | `cine_playback_provider` closure starved to `address_space.c` (no published provider symbols) | C++ link FAIL, exact `undefined reference to d2r_cine_playback_provider_*`, both compilers (w39) |
| L | `cine_surface_owner` closure lists `platform/host/w39_negative_missing_impl.c` (never published) | prereq FAIL (w39) |
| M | `cine_playback_provider` implementation compiled WITHOUT `-DD2R_CINE_BINDING_PLAYBACK` | compile-impl FAIL with the exact `#error` diagnostic ("cine playback provider requires D2R_CINE_BINDING_PLAYBACK") — the exact opt-in flag is mandatory, not advisory (w39) |
| N | `cine_binding_playback` authored TUs compiled WITHOUT `-DD2R_CINE_BINDING_PLAYBACK` (probe_cflags emptied) | all four probe compiles FAIL on the undeclared `d2r_cine_binding_create_playback` while the lifecycle-only `cine_binding` module still PASSes — the playback probe really exercises the opt-in surface only under the exact flag (w39) |

Controls A–I are the w36 driver's controls one-for-one (same mutations,
same modules, now reading the runs this wave produces); J–N pin the same
fail-closed families — guard-removal, starved closure, missing required
source, impl compile failure — plus the two new exact-opt-in-flag
families on the completed cine public APIs.

## Reproduce

```sh
python3 tests/astra_wave21/public_header_verify.py            # expect overall: PASS, exit 0
python3 build/w39-provider-headers/negative_ctrl.py            # expect: controls caught: 14/14, exit 0
python3 tools/repo_guard.py tree                              # expect: clean, exit 0
```

Exit 0 iff every published module passes C11 (both compilers), every
contract-stated module passes contract C++, the C++→C link and run, no
required implementation prerequisite is absent/uncompilable, and frozen
drift is empty.

## History

- w21-header-check (2026-10-07): initial four-module verification;
  `seh_activation`/`apple_session` carried no `extern "C"` guards then
  (C++ results informational; apple_session INFO-FAIL via unguarded
  `restrict` in `video_driver.h`). Runs under `build/w21-header-check/`.
- w23-public-cpp: added the `restrict` guard macro and the `extern "C"`
  guards; proposed expect_externc=True and real impl closures (both since
  implemented by w21-header-check, now terminal).
- w25-cpp-fail-closed (2026-10-07, terminal): required implementation
  failures hard-FAIL (previously SKIP-and-PASS); four negative controls;
  run output moved to `build/w25-cpp-fail-closed/`.
- w31-headers-next (2026-10-07): added the three now-stable public
  modules `d2s_initial`, `cine_frame_copy`, `game_audio_binding` (probes +
  real C++ link mains on documented no-input paths); run output moved to
  `build/w31-headers-next/`; negative controls extended to five including
  the missing-sources family. Active cine/session-bridge headers were out
  of scope then.
- w36-headers-cine (2026-10-07, terminal): added the three now-stable cine
  public modules `cine`, `cine_frame_session`, `cine_decoder_bridge`
  (probes + real C++ link mains on documented no-input paths; the only
  decoder invocation is the documented open-failure path on authored
  bytes — no cine real media rerun); explicit pkg-config FFmpeg
  dependency with fail-closed link semantics; run output moved to
  `build/w36-headers-cine/`; negative controls extended to nine
  (A–I). The then-active routing headers `cine_binding.h`/
  `audio_stub_adapters.h` were deliberately out of scope (w36
  cine-runtime-routing owned them).
- w39-provider-headers (this revision): the routing churn is settled, so
  the completed cine public APIs are now checked: `cine_binding` in both
  documented forms (lifecycle-only with no flag and no new dependencies;
  opt-in playback with the exact `-DD2R_CINE_BINDING_PLAYBACK` flag over
  the real decoder closure), `cine_playback_provider` (same exact flag,
  which its implementation `#error`s without) and `cine_surface_owner`
  (documented owner + arena + `-pthread` closure). Additive
  `probe_cflags` mechanism applies exact opt-in flags to every authored
  TU of a module; default empty, so the ten prior modules are unchanged
  (their closures re-froze byte-identical). Run output moved to
  `build/w39-provider-headers/`; negative controls extended to fourteen
  (A–I inherited one-for-one, J–N pinned on the new modules, including
  the two exact-opt-in-flag families M/N). The NEWLY ACTIVE w39 surfaces
  (`cine_surface_provider_bridge`, w39 apple-session/runtime APIs) remain
  out of scope (their owners own them).

## Limitations

- Header-level standalone compile/link only; no boot, no Apple launch, no
  multiplayer claim, and no playback claim: no playback table is
  installed (`d2r_audio_set_bink_playback` is never called), no guest
  thread runs, no import hook exists or is exercised.
- The C++ link checks prove symbol linkage end to end plus the specific
  documented no-input paths only. They are a syntax/linkage smoke, NOT a
  lifecycle test: `d2s_initial` input is authored envelope bytes (length
  semantics only, no provenance); `cine_frame_copy`'s OK path, arena
  permission checks and alias rejection are not exercised here (covered by
  the wave-28 owner's focused fixture, 208 checks); `game_audio_binding`
  init/register/attach/close lifecycle, PCM rendering and SDL attachment
  are not exercised (covered by the wave-26 owner's focused fixture, 196
  checks); `cine` demux/decode/skip/audio paths are not exercised (only
  the documented open-failure path plus the pure fit/blit/memsrc
  contract; the owner's own suites cover the rest); `cine_frame_session`
  copy OK path, clock deadline arithmetic and malformed-source families
  are not exercised (wave-29 owner's fixture, 243 checks);
  `cine_decoder_bridge` frame routing, cache, drain and real-media
  behaviour are not exercised (wave-31/32 owner's fixture, 24838
  authored checks + bounded real lane). For the new modules: the binding's
  backend callbacks are never invoked (create rejects before them; no
  arena exists), the binding playback main never opens a decoder, the
  provider main never calls its authored services, and the surface owner
  main never allocates/locks/maps anything — real allocation/lock
  lifetime and the composed provider/owner path stay with the w38 owner
  fixture and the active w39-surface-compose bridge owner. No cine real
  media was rerun.
- Implementation objects are compiled with gcc only inside the link
  stage (existing design); C++ callers are proven with both g++ and
  clang++. FFmpeg enters the three decoder-touching closures as an
  explicit, logged pkg-config dependency and fails the link truthfully
  when absent. SDL3 enters the `apple_session`/`game_audio_binding`
  closures the same way.
- `apple_resources` remains explicitly optional: its absence is SKIP, and
  an absent/uncompilable implementation of that optional module is SKIP
  with a recorded reason, not a hard failure.
- Concurrent worktree: results are valid for the frozen hashes above;
  peers' later edits are unaccepted drift by definition, re-run to
  refresh. Core sources inside these closures are actively owned
  elsewhere (e.g. `cpu.c`/`dispatch.c` by w38-exit-propagation); this run
  froze them mid-flight and proved no drift across it.
- `build/w25-cpp-fail-closed/negative_ctrl.py` (wave-25),
  `build/w31-headers-next/negative_ctrl.py` (wave-31) AND
  `build/w36-headers-cine/negative_ctrl.py` (wave-36) are now STALE, one
  generation each: they still execute the real checker (mutations are
  still caught, checker exit correctly 1), but their `latest_run()` globs
  output directories this wave no longer writes, so their assertions read
  stale `results.json` files and they under-report. Their controls are
  superseded one-for-one by controls A–I of the w39 driver above, which
  read the runs it produces; use `build/w39-provider-headers/negative_ctrl.py`.
