# Fleet wave 9 — large Opus fleet (plan)

Baseline (commit 379471b, 2026-10-07): boot probe runs Game.exe entry
natively through **23,679 Win32 calls**, 310/334 imports bound, stage
`registry_install` (#9). Ends via CRT invalid-parameter →
`TerminateProcess(0xC000000D)` right after two `CreateFileA` misses
(FILE_NOT_FOUND, then PATH_NOT_FOUND) in the empty probe sandbox, preceded by
`MessageBoxA("Diablo II Error", "Halt")`. Next blocker: realistic
install/save sandbox. Reproduce:
`python3 tools/recomp/run_boot.py --plan entry --timeout 120 --out build/<you>`.

All agents follow docs/FLEET.md (strict file ownership, no git writes,
gcc+clang -Werror, never leave broken files in shared build paths).
Cross-agent requests go through named sections in docs/reversing/BOOT_PROGRESS.md
("## Requests to lifter", "## Requests to adapters", …) and the harness docs.

| # | Agent | Model/effort | Owns | Goal / proof |
|---|---|---|---|---|
| 1 | boot-lead | Opus xhigh | run_boot.py, boot_probe.c, dispatch.c, build_game.py, recover_*.py, boot tests, BOOT_PROGRESS.md, BOOT*.md, metadata/boot/* | Realistic sandbox (install dir + MPQ symlinks + registry + save dirs), guest path logging; loop the probe past registry_install → WinMain → D2Gfx init (wire d2gfx_driver per VIDEO_SEAM.md) → first presented frame; batch-fix via metadata/boot/menu_path.toml. |
| 2 | lifter | Opus xhigh | pcodelift.py, test_pcodelift.py, cpu.{h,c}, cpu_test.c, LIFTER.md | Service boot-lead requests first; general fixes for all menu-path hazards; eliminate lift-traps + DIFFTEST bugs by affected count; indirect-site telemetry (recomp-tooling rank 2). |
| 3 | difftest | Opus high | tools/recomp/difftest/*, DIFFTEST.md, SEEDED_ACCEPTANCE.md | Full sweep vs current lifter (regressions = P0); re-triage DT-xxx; oracle coverage for interior entries, x87 (full 80-bit), boot-path call chains; fast incremental mode. |
| 4 | seh | Opus xhigh | seh.{h,c}, seh_test.c, SEH.md | Guest SEH: FS:[0] chain walk, _except_handler3/4 scope tables, C++ EH (0xE06D7363), RtlUnwind, non-local resume into lifted code (setjmp checkpoints or continuations), UnhandledExceptionFilter; integration proposals for dispatch/pcodelift/winshim. |
| 5 | x87 | Opus high | fp80.{h,c}, fp80_test.c, third_party/softfloat/, FP80.md, X87_VERIFICATION.md | Vendor Berkeley SoftFloat 3e (BSD); per-context x87 state; helpers for every x87 pattern used; exactness vectors (incl. Unicorn); which x87 functions are on the boot path; CRT precision control. |
| 6 | adapters | Opus high | all *_adapters lanes except user32/gdi32, winshim.*, teb.h, adapter docs/tests | Service boot-lead requests first; Win32-exact semantics for everything the probe calls (paths, CreateFile dispositions, SHGetFolderPath, LoadLibrary choices → GDI/no Glide); remaining 24 unbound (IOCP, events, file mapping); verify the boot-created thread actually runs; find what the 10k Sleep/GetTickCount loop waits on. |
| 7 | win-ui | Opus high | user32shim.*, user32_adapters.*, gdi32_adapters.*, platform/host input/video/main, USER32.md, HOST.md | Full window lifecycle + WndProc order via d2r_call_guest_wndproc; message pump over host queue; GDI blit paths of the 1.14b GDI backend → SDL; `d2r_game` host mode (game thread + main-thread pump). |
| 8 | gfx-harness | Opus xhigh | platform/host/gfx_harness.c, tools/recomp/run_gfx.py, tests/gfx_harness_test.py, GFX_HARNESS.md | Run the game's OWN D2Gfx/D2CMP code via custom entries with the native driver: palette + DC6 draw → PNG; pixel-exact vs runtime/src/dc6.c + d2pal.c. |
| 9 | storm-harness | Opus high | platform/host/storm_harness.c, tools/recomp/run_storm.py, tests/storm_harness_test.py, STORM_HARNESS.md | Run the game's OWN Storm SFileOpenArchive/ReadFile (+ a D2Common table loader) on the user's MPQs via custom entries; bytes identical to runtime/src/mpq.c. |
| 10 | asset-finisher | Opus high | untracked dt1/ds1, cof/animdata/unitcomp, d2s/excel, mixer/wavfile/sdl_audio, cine_* + their docs; platform/host/host.mk additions | FIRST make `make runtime` green (fix/move broken tests, post DEPS/LDLIBS lines); then finish each area with real-data smoke (town render, BA composite, logo cinematic + audio, sfx/music dump, d2s round-trip, table counts). |
| 11 | naming | Opus high | version_match.py, test_version_match.py, mac_twin.py, port_names.py, metadata/version_map/, metadata/names/, VERSION_MAP.md, NAMES.md | 1.14d↔1.14b map (file/line + monotone order + call graph), 1.14b source-file/module attribution (Win anchors + Mac paths), transfer community names → metadata/names/game114b_names.toml; Ghidra/lifter name application; Mac platform-seam facts. |

Orchestrator: verify each report (re-run its VERIFY commands), commit per
agent, keep `make poc test runtime` green, relay cross-agent findings, re-run
the probe after each boot-relevant commit and record it in BOOT_PROGRESS.md.
