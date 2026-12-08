# w23-public-cpp status

STATUS: done — w21-header-check informational C++ inclusion gaps resolved for
all three owned headers. Scoped `D2R_RESTRICT` macro in
`runtime/include/d2r/video_driver.h`; `extern "C"` guards added to
`platform/apple/apple_session.h` and `runtime/include/d2r/seh_activation.h`.
No struct layout, function signature, enum value or implementation change;
`runtime/src/seh_activation.c` byte-identical (hash frozen before/after).
CPU/lifter coordination: w23-seh-integrate is terminal (their status: no
compiler active, cpu.c/cpu.h were read-only to them); SEH API source remains
quiescent; see outbox FYI. No Apple CMake changes (w22 owner). No git writes,
no installs, no delegation, no shared outputs; inherited worktree dirt
preserved.

## Current task

Resolve w21-header-check informational findings: (1) C++ inclusion of
`apple_session.h` failed transitively in `video_driver.h` on unguarded C99
`restrict` (video_driver.h:142,146,150,158,160); (2) `apple_session.h` and
`seh_activation.h` declared functions without `extern "C"`, so a C++ consumer
would reference mangled symbols.

## Last verified results (2026-10-07)

All under `nice -n 10`, `-Wall -Wextra -Werror`, gcc 16.1.1 / clang 22.1.8
(g++/clang++ same), private run dir
`build/w23-public-cpp/run-1791398192-412308-3lqf8o/` (verify.sh, verify.log,
frozen_before/after.txt).

1. Standalone probes, all three headers: C11 gcc+clang PASS; C++ g++/clang++
   PASS both plain-include and public_header_verify-style extern-"C"-wrapped.
2. Actual C++→C links against real gcc-compiled objects, both g++ and clang++:
   - `seh_activation`: link PASS, run PASS — documented path executed:
     `init(NULL)=1 (INVALID)`, `init(&reg)=0`, `enter=0 gen=1`,
     `validate=0`, `leave=0`; recovery trio referenced by address.
   - `apple_session`: link PASS against the full real closure
     (apple_session.c + game_session.c + apple_lifecycle.c +
     apple_user32_input.c + apple_controls.c + user32_host_input.c +
     sdl_input.c + dsound_adapters.c + cpu.c + address_space.c + mixer.c +
     user32shim.c + dispatch.c + winshim.c + pe_image.c; SDL3 via
     pkg-config; zero stubs), run PASS — `destroy(NULL)=1`.
3. Existing C build preserved (private BUILD_DIR):
   `palette_test` PASS (runtime palette; exercises the D2R_RESTRICT
   prototypes), `seh_activation_test` PASS (canonical w20 suite).
4. Header checker reclassified:
   `python3 tests/astra_wave21/public_header_verify.py` →
   `seh_activation PASS externC=True … C++/g++=PASS C++/clang++=PASS`,
   `apple_session PASS externC=True … C++/g++=PASS C++/clang++=PASS`,
   `frozen source drift: none`, `overall: PASS`, exit 0 (run
   `build/w21-header-check/run-1791398326-415944-tlgqu0vf`).
5. Frozen inputs byte-identical before/after every run
   (frozen_before.txt == frozen_after.txt). `repo_guard tree` clean.

## READY TO COMMIT

- runtime/include/d2r/video_driver.h   (M, was committed at wave 1)
- platform/apple/apple_session.h       (untracked new file, edits ride on it)
- runtime/include/d2r/seh_activation.h (untracked new file, edits ride on it)
- docs/fleet/status/w23-public-cpp.md
- docs/fleet/outbox/w23-public-cpp.md

(build/w23-public-cpp/ is ignored; run artifacts stay private.)

## Verify commands for the orchestrator

```sh
python3 tests/astra_wave21/public_header_verify.py   # overall: PASS, exit 0; externC=True for all four modules
make BUILD_DIR=build/w23-public-cpp/mk-verify-$$ build/w23-public-cpp/mk-verify-$$/palette_test build/w23-public-cpp/mk-verify-$$/seh_activation_test
build/w23-public-cpp/mk-verify-$$/palette_test        # runtime palette: PASS
build/w23-public-cpp/mk-verify-$$/seh_activation_test # seh activation: PASS
```

(The standard `make test runtime` also covers both C suites via
RUNTIME_TEST_SRC / test-seh-activation.)

## Limitations

- Header compile/link + documented no-input run paths only: `destroy(NULL)`
  and the seh init/enter/validate/leave bookkeeping path; no behaviour
  testing of session/audio lifecycle, no boot, no Apple launch, no guest
  resume, no multiplayer claim. Native boot menu/hero/save and the 15/46
  reviewed targets remain recovered; no world frame claim (w22-world-unit is
  the exclusive boot owner).
- `d2r_apple_session.h` transitive includes `apple_lifecycle.h` and
  `apple_user32_input.h` remain unguarded (not my files); they are included
  outside my guard and their own declarations stay C++-mangled. Documented in
  outbox as a non-blocking observation for their owners.
- Checker `results.json` records `contract_mismatch: true` for
  seh_activation/apple_session because the runner still hardcodes
  `expect_externc: False`; proposal outboxed to w21-header-check (their file).
- The checker's own link stage has `impl: []` for these two modules, so its
  C++-link evidence for them comes from this agent's private run, not the
  checker; proposal to add impl closures is outboxed.
- No behaviour/ABI change is claimed: C compilation units see byte-identical
  prototypes (`D2R_RESTRICT` → `restrict` under C11).
