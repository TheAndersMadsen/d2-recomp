# Wave 94 Status — `w94-playhost` (Native Playable 1.14d SDL3 Host + Apple 1.14d Kit)

- **Lane**: `w94-playhost`
- **Status**: `DONE`
- **Target**: Diablo II LoD 1.14d (`Game.exe` `631066c1649c4ea9…`, entry `0x00682985`, 371/371 IAT bound)

## Summary of Changes

1. **1.14d Adapter Binding & CMake Graph (`platform/apple/CMakeLists.txt`, `platform/apple/cmake/TranslatedGame.cmake`)**:
   - Added `runtime/src/win32_114d_adapters.c` and `runtime/src/kernel32_w_adapters.c` to `d2rgame_primary_host` (unique source ownership preserved; all 14 hash-pinned `platform/apple/*` files untouched).
   - Added `D2R_GAME_VERSION` (`auto` | `1.14b` | `1.14d`) auto-detected from `D2R_GAME_IMAGE` SHA-256 (`631066c1…` -> `1.14d`, else `1.14b`). Suppresses the missing `world_*.c` overrides warning for 1.14d (all 74 shards carry inline world targets).
   - Preserved the default fatal launch gate when `D2R_APPLE_GAME=ON` and `D2R_APPLE_GAME_LAUNCH=OFF`.
   - Wired `D2R_APPLE_GAME=ON` + `D2R_APPLE_GAME_LAUNCH=ON` to link `apple_game_launch.c` + `d2rapple_primary_host` + `game114b` into `d2r-macos` / `d2r-ios` (Apple) and `d2r-playhost` (Linux/portable SDL3).

2. **Closed Gap A1 Real Boot Runner (`platform/apple/apple_game_launch.{h,c}`, `platform/apple/apple_platform_linux.c`, `platform/apple/app_main.c`)**:
   - Implemented `d2r_apple_game_launch_run()`: loads `Game.exe` via `d2r_pe_load` + `d2r_dispatch_add_image`, registers all Win32/1.14d/user32/gdi32/winsock/DirectSound adapters (371/371 IAT bound), wraps `d2r_user32_set_backend` + `PeekMessageA` to pump live 8-bit palettized GDI presents (`d2r_gdi_present_snapshot`) into `d2r_apple_session_capture_backend`, merges `d2r_dsound_targets` when `--audio` is enabled, executes `d2r_pe_entry(img)` (`0x00682985` for 1.14d / `0x006854f2` for 1.14b) on the worker thread, and unwinds cleanly on `ExitProcess` or cooperative host stop.
   - Preserved the refusal path when compiled with `D2R_APPLE_BOOT_WIRING=1` without `D2R_APPLE_GAME_LAUNCH_REAL`, keeping `d2r-app-bootwiring-check` and `d2r-app-entry-check` green.
   - Fixed the pre-existing use-after-free in `platform/apple/checks/app_bootwiring_test.c` (`app->boot_host` read after `SDL_AppQuit` freed `app`) and registered `apple-app-bootwiring` under ctest.

3. **Export & Build Scripts + 1.14d Transfer Bundle (`platform/apple/scripts/export_game_sources.sh`, `platform/apple/scripts/macos_build.sh`)**:
   - Added `--version 1.14d|1.14b` (auto-detected from `Game.exe` SHA-256), `game_version` manifest metadata, and 0-override support for 1.14d.
   - Added `play` / `--launch` mode in `macos_build.sh` to configure `d2r-macos` with `D2R_APPLE_GAME=ON -DD2R_APPLE_GAME_LAUNCH=ON -DD2R_APPLE_BUILD_PRIMARY_HOST=ON -DD2R_APPLE_BUILD_RESOURCES=ON`.
   - Exported fresh verified 1.14d bundle to `priv/transfer/game-bundle-20261207T073309Z.tar.gz` (`53,806,804` bytes, SHA-256 `5eff8c6a9bea89722ade8b030596023b99ca477055a25ba425e93cc01ced5499`, 74 shards, 0 overrides, `Game.exe` `631066c1…`).

4. **Pre-Boot Smoke Check (`tools/first_run/smoke.sh`)**:
   - Added `--cd` mode accepting the 3 documented `CD-VARIANT` MPQs (`d2exp.mpq`, `d2music.mpq`, `d2sfx.mpq`) and proven CD-assembled 1.14d `patch_d2.mpq` (`21868019` bytes, `55174040…`), fixed symlink-aware `file_size()` (`stat -L`), updated the `RECOMP_STATE.md` check to accept 1.14d/1.14b, and pinned the fresh 1.14d transfer bundle.

## Verification Evidence

- **GCC 16.1.1 full Apple graph** (`build/w94-100pct/playhost/gcc-full`, `-Wall -Wextra -Werror`): **18/18 ctest PASS** (including `apple-translated-linkage`, `apple-combined-linkage`, `apple-app-entry`, `apple-app-bootwiring`, `apple-resource-preparation`, `apple-session-audio`, `apple-session-coordination`).
- **Clang 23.1.5 full Apple graph** (`build/w94-100pct/playhost/clang-full`, `-Wall -Wextra -Werror`): **18/18 ctest PASS**.
- **1.14d source-mode CMake configure** (`D2R_GAME_SOURCE_DIR=build/w94-100pct/lift/game/src`): `game114b (1.14d): 74 generated shards + 0 overrides`, 0 warnings, `d2r-apple-identity-check` PASS.
- **Pin & wiring regressions**:
  - `tests/astra_wave71/apple_library_build_test.py`: **PASS** (GCC + Clang, 14/14 bridge scenarios, `FROZEN_INPUT_HASHES=OK`, `LIVE_DRIFT=[]`).
  - `tests/astra_wave24/test_apple_identity_wire.py`: **8/8 OK**.
- **LIVE 1.14d SDL3 ARM64 Playhost Verification** against `priv/game/1.14d/`:
  - GCC `d2r-playhost` (`SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy --max-frames 5`): `PREFLIGHT entry=0x00682985 imports=371 bound=371 unbound=0`, `gdi_presents=5`, `DONE rc=0 exit_code=0`, exit **0**. Screenshot `live-114d-frame.ppm`: `P6 800x600`, **479,200 / 480,000 non-zero pixels (99.8%)**.
  - Clang `d2r-playhost` (`SDL_VIDEO_DRIVER=dummy SDL_AUDIO_DRIVER=dummy --max-frames 3`): `371/371` IAT bound, `gdi_presents=3`, `DONE rc=0`, exit **0**.
  - GCC `d2r-playhost --audio` (`SDL_VIDEO_DRIVER=dummy SDL_AUDIO_DRIVER=dummy --max-frames 3`): DirectSound + SDL3 audio initialized, `371/371` IAT bound, `gdi_presents=3`, `DONE rc=0`, exit **0**.
- **Pre-boot smoke check**: `bash tools/first_run/smoke.sh --cd --game-dir priv/game/1.14d` -> **50 pass, 0 fail, 2 skip**, exit **0**.
- **Static & hygiene guards**:
  - `python3 -I platform/apple/checks/validate.py`: **PASS** (`94 CMake paths, 3 plists + 2 iOS entitlement modes, MIT notice, asset guard`).
  - `python3 tools/repo_guard.py tree`: **clean (0 violations)**.
  - Build footprint: `build/w94-100pct/playhost/` = `256M`, `/srv/dev` = `57%`.
