# glm2-apple-shell — wave44 status

Date: 2026-10-08. Lane: wave44 Apple shell (supersedes terminal
`w28-identity-repair` for the Apple-CMake lane). Host: Linux aarch64, no
Xcode, no Metal compiler, no simulator, no device. Every claim below is
Linux-host verification; the device launch gate stays closed.

## Done

- **iOS plist fix**: `platform/apple/ios/Info.plist` was missing
  `UISupportsDocumentBrowser`. Added as `true` beside
  `LSSupportsOpeningDocumentsInPlace` (File Sharing app integration).
  macOS plist needed no change: it already carries the
  `LSMinimumSystemVersion` `@D2R_MINIMUM_OS@` placeholder wired to the
  CMake 13.0 floor.
- **New test** `tests/glm_wave2/apple_shell_test.py` (stdlib only, 20
  cases, all passing) covering:
  1. Plists: plistlib parse of both Info.plist templates after simulating
     the real `@ONLY` substitutions read from `CMakeLists.txt`
     (floors 13.0/16.0, prefix `com.d2recomp`, targets `d2r-macos` /
     `d2r-ios`), plus entitlements (macOS sandbox/no-JIT keys, iOS
     optional-EVA template). Asserts every key the mission requires,
     including `UIDeviceFamily == [1, 2]` and the three Files-app keys.
  2. CMake structural lint over `CMakeLists.txt` + `cmake/*.cmake`:
     balanced if/endif, foreach/endforeach, function/endfunction,
     macro/endmacro (comment/string aware); every concretely resolvable
     referenced file exists (>20 checked); no absolute system paths in
     `target_sources`; `shaders/d2r_palette.metal` referenced by the
     Metal custom command; both platform plist templates wired via
     `configure_file`.
  3. Metal shader static checks on `d2r_palette.metal`: exactly one
     vertex function; its out struct has exactly one float4 `[[position]]`;
     every fragment's `[[stage_in]]` type equals the vertex out struct;
     texture/sampler/buffer indices unique per function; fragment variants
     agree on texture slots; all declared types are sane MSL scalars/
     vectors (no `double`).
  4. Compile check: `app_main.c` and `display_check.c` (the Linux-
     compilable subset; Apple-only APIs stay `#ifdef __APPLE__`-guarded in
     `app_main.c`) pass gcc 16.1.1 AND clang 22.1.8 at
     `-std=c11 -Wall -Wextra -Werror -fsyntax-only` against a minimal
     generated SDL3 stub header tree, written per-run under unique ignored
     `build/glm2-apple-shell/<label>-<timestamp>-<pid>/include` by an
     in-file generator. `SDL_MAIN_NOIMPL=1 -UNDEBUG` mirrors the CMake
     `d2r-app-entry-check` configuration.
- **Negative validation** (throwaway mutations, not committed): missing
  endif, missing referenced file, absolute path in `target_sources`,
  duplicated `[[texture(0)]]` inside one fragment, stage-in type
  mismatch, removed `UISupportsDocumentBrowser` — all six are caught
  (test exits nonzero). The lint is not vacuously green.
- **Cross-check vs real SDL3**: the same two sources with the same flags
  compile clean against the host's installed SDL3 headers with both
  compilers (`pkg-config --cflags sdl3`), so the stub result and the
  real-header result agree. The stub is documented in-file as NOT the
  SDL3 ABI (placeholder enum values/layouts; used-surface declarations
  only).
- `docs/platform/apple.md`: boundaries bullet now names
  `UISupportsDocumentBrowser`; new "Wave44 shell-lane verification"
  section documents the test entry point and its honesty limits.
- `make poc test runtime` green (tail in outbox report);
  `python3 tools/repo_guard.py tree` clean.

## Not verified here (unchanged, mandatory honesty)

MSL/metalib compilation, bundle resource placement, DMG/CPack, signing,
entitlement enforcement, iOS keyboard/document-picker behaviour, arena
behaviour on signed devices, and any Apple execution. The Metal library
remains packaged-but-unloaded by the SDL-renderer shell.

## Proposals

See `docs/fleet/outbox/glm2-apple-shell.md` (no owned-file changes needed;
proposals concern root-owned CI and Makefile lanes).
