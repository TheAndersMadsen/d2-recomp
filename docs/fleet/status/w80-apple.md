# w80-apple status

Task: wave-80 Apple lane — exact first Mac/iPhone run procedure; proved the
Apple CMake graph builds with the REAL generated translated-game shards on
Linux (host compiler) and links its primary host.

## READY TO COMMIT

Files (all complete, all gates green):

1. `docs/platform/MAC_FIRST_RUN.md` (new) — numbered Mac+iPhone checklist:
   prerequisites, private-bundle export/transfer, Mac library + app builds,
   free-provisioning iPhone install, MPQ/Game.exe provisioning, 9-row gap
   table (A1..A9 with owner lanes), known risks.
2. `platform/apple/scripts/export_game_sources.sh` (new) — Linux side; packs
   the private game bundle (68 shards + 7 world_* overrides + game_thunks/
   targets/contracts/game_protos.h + Game.exe + sha256 manifest) into
   priv/transfer/; refuses missing modules, warns on override-less trees.
3. `platform/apple/scripts/macos_build.sh` (new) — macOS side; libraries|app
   modes; verifies tarball+Game.exe identity, then the exact cmake/build/
   ctest commands (UNVERIFIED-ON-MAC).
4. `platform/apple/scripts/ios_install.sh` (new) — free-provisioning iOS
   build + `devicectl` install/launch; documents 7-day expiry, 3-app limit,
   paid-only entitlements (UNVERIFIED-ON-MAC).
5. `platform/apple/cmake/TranslatedGame.cmake` — game114b now also globs the
   authored `world_*.c` overrides (members of the frozen proven archive;
   shards call f_* symbols only they define) + WARNING when absent.
6. `platform/apple/checks/validate.py` — fixes a PRE-EXISTING failure: it
   required UISupportsDocumentBrowser absent while ios/Info.plist enables it
   and tests/glm_wave2/apple_shell_test.py requires it True.
7. `platform/apple/README.md` — wave-80 scripts section + doc link.

Fleet protocol: `docs/fleet/status/w80-apple.md`, `docs/fleet/outbox/w80-apple.md`
(RE w80-tcpip allowlist answer; [DONE] seam note; TO boot-lead world_* question).

## Last verified results (2026-10-12, m1box)

- Configure+build with REAL shards, gcc 16.1.1, nice -n 10, -j3:
  `game114b: 68 generated shards + 7 overrides`; build-time identity gate
  `apple game identity: OK`; game114b 19m30s; full log
  `build/w80-apple/logs/build.log`.
- `ctest --test-dir build/w80-apple/proof-081122`: `100% tests passed out of 7`
  incl. `apple-translated-linkage`; direct run prints
  `apple translated archive: PASS (13702 targets, 343 import contracts; native linkage only)`.
- Archive membership: 69 game_* + 7 world_* + targets + contracts members —
  same classes as the untouched frozen `build/game/libgame114b.a`
  (sha256 c4b27253…ccbea1 rechecked indirectly via member listing; never
  written). Artifact sha256s recorded in `build/w80-apple/artifacts.sha256`;
  the 2.1 GB RelWithDebInfo archive + objects were pruned per FLEET 5b
  (regenerable in ~20 min; hashes are the provenance).
- Export roundtrip: `priv/transfer/game-bundle-20261012T061217Z.tar.gz`
  (53,353,919 B, 82 tar entries) + manifest; hash re-verified; unpacked
  Game.exe passes `tools/check_apple_game_identity.py` (exit 0, sha256
  0680e266…2178 = RECOMP_STATE's recorded identity).
- `bash -n` all three scripts: exit 0.
- `python3 platform/apple/checks/validate.py`: PASS (after fix 6).
- `python3 tests/glm_wave2/apple_shell_test.py`: run=20 failures=0 skipped=0.
- `python3 tests/glm_wave2/apple_phase2_test.py`: run=13 failures=0 skipped=0.
- `nice -n 10 make -j1 poc test runtime`: exit 0 (97 module oks; log
  `build/w80-apple/logs/make-gate.log`).
- `python3 tools/repo_guard.py tree`: clean, 0 violations.

## Verify commands for the orchestrator

```sh
bash -n platform/apple/scripts/export_game_sources.sh platform/apple/scripts/macos_build.sh platform/apple/scripts/ios_install.sh
python3 platform/apple/checks/validate.py
python3 tests/glm_wave2/apple_shell_test.py
python3 tests/glm_wave2/apple_phase2_test.py
platform/apple/scripts/export_game_sources.sh --out priv/transfer-verify   # + hash re-check of the printed tarball
nice -n 10 cmake -S platform/apple -B build/w80-apple/verify-$$ -G 'Unix Makefiles' -DCMAKE_C_COMPILER=gcc -DCMAKE_BUILD_TYPE=RelWithDebInfo -DD2R_APPLE_CORE_ONLY=ON -DD2R_APPLE_BUILD_CHECKS=ON -DD2R_APPLE_BUILD_SHELL_CHECK=OFF -DD2R_APPLE_GAME=ON -DD2R_GAME_SOURCE_DIR="$PWD/build/game/src" -DD2R_GAME_IMAGE="$PWD/priv/game/1.14b/PC/Game.exe" -DD2R_APPLE_BUILD_PRIMARY_HOST=ON -DD2R_APPLE_BUILD_RESOURCES=ON -DD2R_APPLE_BUILD_MPQ=ON -DD2R_SDL3_PROVIDER=find_package
nice -n 10 cmake --build build/w80-apple/verify-$$ --parallel 3            # ~20 min, game114b dominates
nice -n 10 ctest --test-dir build/w80-apple/verify-$$ --output-on-failure  # 7/7
nice -n 10 make -j1 poc test runtime
python3 tools/repo_guard.py tree
```
