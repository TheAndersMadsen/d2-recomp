# glm2-apple-phase2 — wave44 status

Date: 2026-10-08. Lane: wave44 Apple phase 2 (successor to terminal
`glm2-apple-shell`). Host: Linux aarch64, GCC 16.1.1, Clang 22.1.8, real
SDL3 dev headers via `pkg-config sdl3` (3.4.16). No Xcode, no Metal
compiler, no simulator, no device. Every claim below is Linux-host
verification; the device launch gate stays closed.

## Done

- **New test** `tests/glm_wave2/apple_phase2_test.py` (stdlib only, 13
  cases, all passing; heavy subTest matrix inside):
  1. Real-header compile checks (no stubs): `pkg-config sdl3` discovery
     with a version floor matching the CMake `find_package(SDL3 3.2
     REQUIRED)`; `app_main.c`, `display_check.c` (real-header re-check of
     the shell pair, `-DSDL_MAIN_NOIMPL=1 -UNDEBUG`) plus `apple_controls.c`,
     `apple_input_sdl.c`, `apple_user32_input.c`, each with gcc AND clang
     at C11 `-Wall -Wextra -Werror -fno-strict-aliasing`, in two phases
     (`-fsyntax-only` and full `-c` codegen; 10 objects per run) under a
     unique ignored `build/glm2-apple-phase2/` run dir. `display_check.c`
     additionally codegen'd WITHOUT `SDL_MAIN_NOIMPL` (mirrors
     `d2r-shell-check`). 22 passing compile jobs on this host.
  2. `platform/shell/sdl_shell.c` (read-only, unowned) compiled with
     `-DD2R_HAVE_SDL3=1` against real headers: **FINDING — it fails on
     both compilers for a non-SDL reason**: line 93 references
     `sh->backend_ctx_placeholder`, a struct member that does not exist
     (the real object is the file-scope `sh_backend_ctx_placeholder`,
     line 45); gcc also `-Werror`s the then-unused static. The file has
     never had a build target, so no compiler had seen it. The suite pins
     the expected failure with the exact error token and fails loudly in
     both directions (sandbox-verified: applying the one-token fix flips
     the test with instructions).
  3. CMake structural lint round 2 over `CMakeLists.txt` +
     `cmake/*.cmake`: every top-level `platform/apple/*.c|.m` appears in
     the CMake inventory (11 sources checked); every listed apple-dir
     source exists (>15 resolved); `d2rapple_controls` lists exactly the
     input trio; exactly one `MACOSX_BUNDLE` add_executable
     (`${D2R_APP_TARGET}`) with existing sources and `apple_platform.m`
     on target; the app links only defined d2r libraries and must include
     `d2rshell` + `d2rapple_session`.
  4. install()/bundle sanity: `install()` only inside
     `cmake/AbyssBuild.cmake`'s `d2r_apple_package`, always `BUNDLE
     DESTINATION` with a `COMPONENT`, never packaging check binaries,
     component libraries, `d2rcore` or `game114b`; the package function
     stays Darwin-guarded with CPack DragNDrop and `CPACK_PACKAGE_DIRECTORY`
     under the build tree; `MACOSX_BUNDLE_INFO_PLIST` wired to the
     configured plist and the identifier to the bundle-prefix variable;
     license text and generated metallib packaged into Resources.
- **Negative validation** (sandbox copies under
  `build/glm2-apple-phase2/negrun-*`, deleted after; nothing committed):
  dropping `apple_user32_input.c` from `d2rapple_controls`, pointing a
  listed source at a missing file, `install(TARGETS d2rcore ...)`,
  removing `BUNDLE` from install, moving the license out of Resources,
  and fixing the `sdl_shell.c` member bug — all six caught (exit 1).
- `docs/platform/apple.md`: new "Wave44 phase-2 verification" section
  with the real-header matrix, the pinned finding, and the round-2 lint
  scope; no-device honesty kept verbatim.
- `tests/glm_wave2/apple_shell_test.py` untouched and still green (20
  cases). `make poc test runtime` green. `tools/repo_guard.py tree`
  clean.

## Not verified here (mandatory honesty)

No Apple SDK execution of any kind: MSL/metalib compilation, Objective-C
compilation (`apple_platform.m`), the Apple-only `#ifdef __APPLE__`
source regions under real SDK headers, bundle resource placement,
signing/entitlements on device, arena behaviour on signed devices, boot
or gameplay. The sdl_shell.c fix itself: read-only for this lane — the
one-token repair is proposed, not applied.

## Proposals

See `docs/fleet/outbox/glm2-apple-phase2.md` (sdl_shell.c one-token fix
for its owner; CI wiring is root-owned).
