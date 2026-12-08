# FLEET_WAVE94 — 1.14d V6/V7 gameplay & save-reload, real SDL3/Apple playable host, P6–P8 regressions, and V8 corpus/TCP-IP

Launched 2026-12-07 by root on branch `t3/configure-recurring-scheduler-tick` (base `6e6dad47`).
Single round build directory per `AGENTS.md`: `build/w94-100pct/` (carries forward verified `lift/` from Wave 93; `build/w93-114d/` deleted).

## Lanes (strict disjoint file ownership)

| lane | role | build subdir | owned tracked files | goal |
|---|---|---|---|---|
| `w94-ctl114d` | 1.14d Gameplay & Control Engineer | `build/w94-100pct/ctl114d/` | `platform/host/boot_probe.c`, `tools/fleet/gamectl.py`, `docs/fleet/REPOINT_114D_LIVE_AUDIT.md`, `docs/fleet/status/w94-ctl114d.md` | Wire `game_control_addrs.py` 1.14d table into `boot_probe.c` & `gamectl.py`, run REPOINT_114D V6 live audit + V7 walk/NPC/Blood Moor/save-exit/reload |
| `w94-playhost` | Native Playable & Apple Host Engineer | `build/w94-100pct/playhost/` | `platform/apple/**`, `tools/first_run/smoke.sh`, `docs/fleet/status/w94-playhost.md` | Wire real 1.14d boot runtime into `platform/apple/` (close Gap A1), add `win32_114d_adapters.c` & 1.14d support, export 1.14d bundle, verify full CMake/ctest + headless SDL3 1.14d launch + `smoke.sh --cd` |
| `w94-regressions` | Suite & Regression Closure Engineer | `build/w94-100pct/regressions/` | `Makefile`, `tools/recomp/test_adapter_contracts.py`, `tools/recomp/test_shift_flags.py`, `tests/glm_wave2/gameexe_verified_sweep_test.py`, P6 excel tests, `docs/fleet/status/w94-regressions.md` | Close `w90-gates` P6 (excel API), P7 (adapter contracts), P8 (shift flags), `gameexe_verified_sweep_test` skip guards, register Wave 93 tests in `Makefile`, verify `check_all.sh` 0 real regressions |
| `w94-corpus114d` | 1.14d Differential & Multiplayer Engineer | `build/w94-100pct/corpus114d/` | `tools/recomp/build_game.py` (minimal `--unicorn-python` if needed), `docs/fleet/REPOINT_114D_CORPUS_AND_MP.md`, `docs/fleet/status/w94-corpus114d.md` | Run REPOINT_114D V8 Unicorn differential proof on 1.14d `Game.exe`, run native 1.14d↔1.14d TCP/IP loopback session, verify native C decoders against live 1.14d MPQs |

Workers never write to git; root reviews, cross-verifies, integrates, and commits.
