# w31-headers-next status

STATUS: done — wave-31 public modules added to the fleet's public-header
checker (my owned `tests/astra_wave21/public_header_verify.py`, successor to
terminal w25-cpp-fail-closed). The now-stable public headers `d2s_initial.h`,
`cine_frame_copy.h` and `game_audio_binding.h` are new REQUIRED modules, each
with standalone C11 probes (gcc + clang), contract-stated `extern "C"` C++
probes (g++ + clang++), and real C++→C link+run checks on documented
no-input paths only — exact implementation closures, no stubs, authored
bytes, binaries executed. All three headers already state `extern "C"`; no
header edits were needed, none made (NOT in scope, and deliberately not
modules: active cine/session-bridge headers — `cine.h`,
`cine_frame_session.h`; `build/w31-cine-bridge` is a peer namespace).
w25's fail-closed semantics are preserved unchanged (required missing impl
source / impl compile failure = hard FAIL; explicitly optional prereqs keep
truthful SKIP; apple_resources stays the only optional module). Five private
negative controls prove it, including the required missing-sources family:
guard-removal (A), starved closure → undefined refs (B), missing required
source on d2s_initial (C), impl compile failure on cine_frame_copy (D),
missing required source on game_audio_binding (E). Positive checker run
green on gcc 16.1.1 + clang 22.1.8 (g++/clang++ same), SDL3 3.4.16 via
pkg-config, overall PASS exit 0, frozen drift none. Inherited dirty worktree
preserved; no runtime/header/CMake/Makefile edits, no git writes, no
installs, no delegation.

## Current task

Serve the w31-headers-next brief: successor public checker after the
completed w25 fail-closed wave; scoped checks for the three now-stable
public headers, reading each intended C++ contract first.

## Contracts read before authoring (intended C++ contracts)

- `runtime/include/d2r/d2s_initial.h` — pure read-only v96 base-header
  inspection; `NULL pointers return ERR_ARG`, `len < 335 returns
  ERR_TRUNCATED`, any error zeroes non-NULL `*out`, input unchanged,
  reuses public `d2r_d2s_checksum` (d2s.h), no allocation/file IO.
- `platform/host/cine_frame_copy.h` — opt-in host helper; `extern "C"`
  stated; rejection paths (NULL args/destination, zero dimensions, unknown
  format, unsupported effective flags) documented to preserve every guest
  byte; real arena required for the OK path (not exercised here).
- `platform/host/game_audio_binding.h` — opt-in host ownership; `extern "C"`
  stated; merge_targets is pure (allocates a sorted union, rejects
  null-function/unsorted/colliding entries, outputs unchanged on failure,
  caller owns result); `close(NULL)` documented harmless; undecided
  registration does nothing; lifecycle requires external serialization
  (never activated here).

## Last verified results (2026-10-07)

All under `nice -n 10`, `-Wall -Wextra -Werror`; private runs under
`build/w31-headers-next/` (output dir moved from w25's; grep confirms
nothing in Makefile/CMake/CI references either dir).

1. Positive checker (run `run-1791403190-591464-lukyaopb`, exit 0, all
   seven modules PASS, C++ link PASS(run) on both compilers, drift none).
   Real link+run evidence for the new modules, g++ AND clang++:
```text
d2s_initial:     inspect(NULL,0,NULL)=2  inspect(NULL,0,&info)=2 zeroed=1
                 inspect(16)=2 zeroed=1
                 inspect(335)=0 state=1 truncated=1 name='w31-headers-next'
                 inspect(765)=0 state=3 truncated=0   (input unchanged asserted)
cine_frame_copy: copy(all-NULL)=1  copy(NULL mem, zeroed descriptors)=1
                 copy(NULL mem, NULL-capable pixels)=1
game_audio_binding:
                 merge(empty base)=0 count=34   merge(2 base)=0 count=36
                 merge(null fn)=-1  merge(unsorted)=-1  merge(collision)=-1
                 merge(NULL out)=-1  register(NULL,UNDECIDED)=-1
                 register(NULL,APPROVED)=-1  attach(NULL)=-1
                 attach_sdl(NULL)=-1  detach(NULL)/close(NULL)=ok
```
   Closures (hashed in `results.json`): d2s_initial ← `d2s_initial.c` +
   `d2s.c` (public `d2r_d2s_checksum` genuinely linked); cine_frame_copy ←
   `cine_frame_copy.c` + `address_space.c`; game_audio_binding ←
   `game_audio_binding.c`, `sdl_audio.c`, `dsound_adapters.c`, `mixer.c`,
   `dispatch.c`, `winshim.c`, `cpu.c`, `pe_image.c`, `address_space.c`
   (the exact set wave-26 proved links, GAME_AUDIO_BINDING.md), explicit
   pkg-config SDL3 (`--libs sdl3 -> -lSDL3`, logged).
2. Negative controls (`build/w31-headers-next/negative_ctrl.py`, exit 0,
   `controls caught: 5/5`; in-memory mutations only, each control its own
   unique run dir):
   - A guard-removal (d2s_initial) → `contract/-=FAIL`, module FAIL,
     overall FAIL, exit 1 (run `run-1791403234-592029-3ptabp1p`).
   - B starved closure (game_audio_binding → address_space.c) → C++ link
     FAIL both compilers, exact `undefined reference to d2r_game_audio_*`
     (run `run-1791403239-592029-qrno8zv9`).
   - C missing required impl source (d2s_initial closure lists
     `runtime/src/w31_negative_missing_impl.c`, never published) →
     `C++ link/-=FAIL(prereq)`, link stage skipped yet module FAILs
     (run `run-1791403244-592029-v2ww8db1`).
   - D impl compile failure (authored
     `neg_inputs/w31_compile_failure.c`, undeclared identifier) →
     `C++ link/gcc=FAIL(compile impl)` with the exact gcc diagnostic;
     module FAILs (run `run-1791403249-592029-zbm5o6hz`).
   - E missing required impl source (game_audio_binding closure lists
     `platform/host/w31_negative_missing_impl.c`) → `FAIL(prereq)` —
     proves the SDL3 optional dependency does not soften the
     required-source rule (run `run-1791403254-592029-k9tr0xqo`).
3. Frozen inputs byte-identical before/after every run: checker-reported
   drift `none` on all 7 runs today. New frozen sha256 prefixes:
   `d2s_initial.h 35228e3f`, `d2s_initial.c dd4e43d5`,
   `cine_frame_copy.h ecd024ee`, `cine_frame_copy.c c2cb9648`,
   `game_audio_binding.h 605ef933`, `game_audio_binding.c a28aee98`,
   `sdl_audio.c d01fea35`. Predecessor-frozen values unchanged
   (`d2s_itemdb.h 7c6e5a76`, `seh_activation.h 1ba92780`,
   `apple_session.h 334a3931`, `apple_resources.h 0854e2de`).
4. `python3 tools/repo_guard.py tree` → clean, exit 0.
5. `make poc` green (exit 0). `make test` currently FAILS in
   `tests.test_third_party` (catalogue counts 316/15/3 vs expected
   314/15/5) — that test, `docs/THIRD_PARTY.md`, `third_party/` and
   `tools/check_third_party.py` are all UNTRACKED peer work (`??` in git
   status), not my paths; none of my files are referenced by any make
   target or CI lane. `make runtime` not run (runtime/ and platform/ have
   extensive inherited peer edits; my changes cannot affect it).

## READY TO COMMIT

- tests/astra_wave21/public_header_verify.py   (modified: three wave-31
  modules with probes + real link mains, OUTBASE → build/w31-headers-next,
  docstring)
- docs/fleet/PUBLIC_HEADER_VERIFICATION.md     (rewritten: seven-module
  scope, wave-31 link-main evidence, 5 negative controls, w25-driver
  staleness note, history)
- docs/fleet/status/w31-headers-next.md        (this file)
- docs/fleet/outbox/w31-headers-next.md

(build/w31-headers-next/ is gitignored; negative_ctrl.py + neg_inputs/ stay
private. The wave-25 private driver under build/w25-cpp-fail-closed/ is
stale — its latest_run() reads the old output dir; use the w31 driver.)

## Verify commands for the orchestrator

```sh
python3 tests/astra_wave21/public_header_verify.py     # expect overall: PASS, exit 0; C++ link PASS(run) on all seven modules
python3 build/w31-headers-next/negative_ctrl.py        # expect: controls caught: 5/5, driver exit 0
python3 tools/repo_guard.py tree                       # expect: clean, exit 0
```

## Limitations

- Behaviour scope unchanged and NOT a lifecycle test: the C++ link checks
  prove symbol linkage end to end plus documented no-input paths only.
  d2s_initial: authored envelope bytes exercise length/error semantics only
  (INITIAL_INCOMPLETE denotes length, no provenance; no full-save
  acceptance). cine_frame_copy: NULL rejections only — the OK path, arena
  permission checks and alias rejection stay with the wave-28 owner's
  focused fixture (208 checks). game_audio_binding: the lifecycle is never
  activated — no adapter ownership, registration, PCM output or SDL
  attachment is claimed or exercised (wave-26 owner's focused fixture, 196
  checks).
- Impl objects compile with gcc only inside the link stage (existing
  design); C++ callers proven with both g++ and clang++.
- Optional-module semantics deliberately preserved: apple_resources absent
  header → module SKIP; absent/uncompilable impl of that optional module →
  SKIP with recorded reason, per the brief's "optional dependencies
  explicit" requirement.
- Runs are ordered by mtime inside each driver's own reader only; the w31
  driver reads only build/w31-headers-next/run-* it just produced.
