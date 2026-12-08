# Fleet wave 10: Opus 5.5 + GPT-6-Astra (2026-10-07)

**Goal (user, verbatim intent):** Diablo II running **natively on the user's
iPhone** (and macOS) **with working multiplayer**. No emulation: nothing that
ships may interpret, emulate or JIT x86. Static recompilation emits native
ARM64 code. The Unicorn difftest is a dev-time oracle only.

**Approach:** static recompilation of the user's own Diablo II LoD 1.14b
`Game.exe` (priv/game/1.14b/PC/Game.exe) into portable C11, plus native host
layers. The host layers are Win32 API adapters, SDL3 video/input/audio,
BSD-socket Winsock and an Apple app shell.

**Baseline (commit 379471b):** the boot probe runs Game.exe entry natively
through **23,679 Win32 calls**, with 310/334 imports bound, and reaches stage
`registry_install` (#9). It ends after two `CreateFileA` misses in the empty
sandbox: `MessageBoxA("Diablo II Error","Halt")`, then the CRT
invalid-parameter path calls `TerminateProcess(0xC000000D)`.
Reproduce: `python3 tools/recomp/run_boot.py --plan entry --timeout 120 --out build/<you>/probe-N`.

**Prior art** (docs/research/prior-art/*). AbyssEngine (MIT, C) covers only
the intro videos and the main menu, about 4.8K LOC, dormant since 2024-04. Its
README says it is not save/multiplayer compatible. We harvest its MIT parts.
D2MOO (MIT, 1.10f gameplay reimplementation) and libd2 (MIT, 1.14d engine
core with goldens) are fact/oracle sources.

Rules: docs/FLEET.md. Coordination protocol: docs/fleet/README.md.

## Roster and file ownership

Opus = `claudeAgent / claude-opus-5-5`, Astra = `codex / gpt-6-astra`.
Anything not listed is read-only for everyone. Ask its owner through your
outbox. Ask the orchestrator for unowned files.

| Agent | Model | Owns (create/edit only these) | Mission |
|---|---|---|---|
| **boot-lead** | Opus xhigh | tools/recomp/{run_boot,build_game,recover_boot_targets,recover_shared_tails,boot_trace,menu_path}.py + their tests; platform/host/boot_probe.c; runtime/src/dispatch.c, dispatch_test.c, runtime/include/d2r/dispatch.h; tests/claude_wave4/{boot_runner_test.py,test_recover_boot_targets.py}; tests/glm_wave1/{boot_probe_test.py,boot_tail_test.py,boot_import_test.c}; docs/reversing/{BOOT,BOOT_RUNNER,BOOT_TARGETS,BOOT_PROGRESS,MENU_PATH}.md, docs/reversing/glm/BOOT_*.md; metadata/boot/**; canonical build/game/ | Critical path. Realistic install/save/registry sandbox. Drive the probe past registry_install → WinMain → D2Gfx init (native d2gfx_driver) → first frame → interactive main menu → single-player game → TCP/IP game. Integrates SEH/x87/CRT-native hooks into dispatch. |
| **lifter** | Opus xhigh | tools/recomp/pcodelift.py, test_pcodelift*.py, test_{shift,integer}_flags.py, test_x87_regressions.py; runtime/include/d2r/cpu.h; runtime/src/cpu.c, cpu_test.c; docs/reversing/LIFTER.md | Serve boot-lead first. Fix menu-path hazards in general (metadata/boot/menu_path.toml), lift traps, DIFFTEST bugs. Consume indirect-target seeds; emit SEH/x87/CRT-override hooks; apply codegen perf work from perf. |
| **difftest** | Opus high | tools/recomp/difftest/**; docs/reversing/{DIFFTEST,SEEDED_ACCEPTANCE}.md | Full sweep against the current lifter, regressions are P0. Re-triage DT-xxx. Oracle coverage for interior entries, x87 and boot-path chains. Fast incremental mode. |
| **seh** | Opus xhigh | runtime/include/d2r/seh.h; runtime/src/seh.c, seh_test.c; docs/reversing/SEH.md | Guest SEH: FS:[0] chain, _except_handler3/4 scope tables, C++ EH, RtlUnwind, non-local resume into lifted code, UnhandledExceptionFilter. Integration proposals. |
| **x87** | Opus high | runtime/include/d2r/fp80.h; runtime/src/fp80.c; tests/*/fp80_test.c, tests/glm_wave1/fp80_oracle.py; third_party/softfloat/; docs/reversing/{FP80,X87_VERIFICATION}.md, glm/FP80_VALIDATION.md | Exact x87 via Berkeley SoftFloat 3e, with a proven fast path: the MSVC CRT default precision control is 53-bit, so most sites equal IEEE double. Find every fldcw. |
| **adapters** | Opus high | runtime/src/{advapi,import_gap,kernel32_*,misc}_adapters.c, winshim.c, winshim_test.c + headers, runtime/include/d2r/teb.h; their tests in tests/{claude_wave4,glm_wave1,astra_wave2,astra_wave5}; docs/reversing/adapters/* except SOCKETS/AUDIO*/WINSOCK; docs/reversing/{SHIMS,IMPORT_CONTRACTS,ADAPTER_ACCEPTANCE}.md; metadata/win32-import-contracts.json; tools/recomp/{import_contracts,shim_coverage}.py + tests | Win32-exact semantics for everything the probe calls. Serve boot-lead first. Case-insensitive paths over case-sensitive filesystems. Remaining unbound imports. Threads. |
| **win-ui** | Opus high | runtime/src/{user32shim,user32shim_test,user32_adapters,gdi32_adapters}.c + headers; platform/host/{host_main,sdl_video,sdl_input,user32_host_input,gdi_host_bridge}.* , host_video.h, host_input.h, host_input_test.c; their tests; docs/reversing/USER32.md, docs/platform/{HOST,USER32_INPUT,GDI_BRIDGE}.md | Window lifecycle and WndProc order, message pump, GDI→SDL. `d2r_game` host mode: game thread plus a main-thread pump, as iOS requires. Touch-ready input abstraction. |
| **gfx-harness** | Opus xhigh | platform/host/gfx_harness.c; tools/recomp/run_gfx.py; tests/gfx_harness_test.py; docs/reversing/GFX_HARNESS.md | Run the game's OWN D2Gfx/D2CMP draw code through custom entries with the native driver. Pixel-exact against runtime dc6.c/d2pal.c. |
| **storm-harness** | Opus high | platform/host/storm_harness.c; tools/recomp/run_storm.py; tests/storm_harness_test.py; docs/reversing/STORM_HARNESS.md | Run the game's OWN Storm SFileOpenArchive/ReadFile and a D2Common table loader on the user's MPQs. Bytes identical to runtime/src/mpq.c. |
| **asset-finisher** | Opus high | runtime/src/{dt1,ds1,cof,animdata,unitcomp,d2s,mixer,wavfile}{,_test}.c + headers; platform/host/{cine.h,cine_ffmpeg.c,cine_test.c,sdl_audio.h}; tools/mapview.py; their docs | FIRST make `make runtime` green (d2s_test fails). Then finish each area with a real-data smoke test. |
| **naming** | Opus high | tools/recomp/{version_match,test_version_match,mac_twin,port_names}.py; metadata/version_map/**, metadata/names/**; docs/reversing/{VERSION_MAP,NAMES}.md | 1.14d↔1.14b map, 1.14b module attribution through Mac TU anchors, community names → metadata/names/game114b_names.toml. |
| **net-winsock** | Astra xhigh | runtime/src/socket_stub_adapters.c, new winsock_adapters.c + headers; tests/claude_wave4/socket_stub_test.c, tests/glm_wave1/socket_adapter_test.c, tests/astra_wave10/winsock_*; docs/reversing/adapters/{SOCKETS,WINSOCK}.md | Real WS2_32 over BSD sockets, with offline mode kept as an option. The exact ordinals and order used by D2 TCP/IP host and join. Two-process loopback proof. |
| **net-protocol** | Astra high | docs/reversing/MULTIPLAYER.md; metadata/net/**; tools/net/**; tests/net/** | How 1.14b multiplayer works: in-process server, TCP/IP host/join on port 4000, packet tables, version checks. A dissector. Cross-play decision memo covering recomp↔recomp, recomp↔PC 1.14b/1.14d, and Battle.net/Warden/PvPGN. |
| **apple-shell** | Astra xhigh | platform/apple/**; docs/platform/apple.md; docs/THIRD_PARTY.md | iOS/macOS app hosting the translated game: CMake wiring, lifecycle, Files-app MPQ import, touch controls, Local Network keys, controller. Harvest AbyssEngine's MIT Apple and CMake pieces with attribution. |
| **abyss-harvest** | Astra high | docs/research/prior-art/abyssengine.md; metadata/prior-art/abyssengine.toml; tools/xcheck/**; tests/xcheck/** | Deep use of AbyssEngine (all 3 repos): build it, cross-check its decoders against ours on real MPQs, list every portable MIT piece. Coverage verdict for D2MOO/libd2 as a fallback. |
| **crt-native** | Astra xhigh | tools/recomp/{crt_match,test_crt_match}.py; metadata/crt/**; runtime/include/d2r/crt_native.h; runtime/src/crt_native.c, crt_native_test.c; docs/reversing/CRT.md | Identify the MSVC toolchain and every statically linked CRT function. Native replacements under the guest ABI, with equivalence tests. Override-table proposal. Pinpoint _invalid_parameter callers. |
| **indirect-targets** | Astra xhigh | tools/recomp/{indirect_targets,test_indirect_targets}.py; metadata/indirect/**; docs/reversing/INDIRECT.md | Whole-binary indirect control flow: jump tables, vtables, D2 callback and packet-handler tables, import callbacks. Coverage against lifted entries. Seeds for lifter. |
| **build-steward** | Astra high | Makefile; platform/host/host.mk; .github/**; tools/check_all.sh; docs/BUILD.md; docs/fleet/FLEET_STATUS.md | Serve all build requests. Keep `make poc test runtime host` green on gcc and clang. Sanitizer sweeps. Periodic full-suite and probe dashboard with owner attribution. |
| **drlg-harness** | Astra xhigh | platform/host/drlg_harness.c; tools/recomp/run_drlg.py; tests/drlg_harness_test.py; docs/reversing/DRLG_HARNESS.md | Run the game's OWN D2Common map generation natively through custom entries. Compare against libd2 goldens regenerated under priv/. |
| **audio-adapters** | Astra high | runtime/src/audio_stub_adapters.c, new dsound_adapters.c + headers; tests/claude_wave4/audio_stub_test.c, tests/astra_wave10/audio_*; docs/reversing/adapters/{AUDIO_STUBS,AUDIO}.md | Real audio imports (DirectSound COM objects / winmm as used) backed by the host mixer. Silent mode for tests. |
| **ios-portability** | Astra high | docs/platform/IOS_PORTABILITY.md; tools/portability/**; tests/portability/** | Audit everything that must run on iOS arm64: pointer truncation, case sensitivity, VM reservation limits, threads and stacks, sandbox paths, code size, no-JIT compliance. |
| **perf** | Astra high | tools/perf/**; docs/reversing/PERF.md | Lifted-code performance on M1-class cores (the same family as the iPhone). Profile the proof and probe hot paths. Codegen proposals for lifter. fps viability estimate. |
| **boot-forecast** | Astra xhigh | docs/reversing/BOOT_FORECAST.md; metadata/boot_forecast/** | Static look-ahead for boot-lead: the next 10+ blockers between registry_install and the first interactive menu frame. Files, registry, imports, threads, MPQ order. |
| **research-scout** | Astra high | docs/research/SCOUT.md; metadata/prior-art/scout.toml | Continuous primary-source research for time-savers, routed to the owning agent's inbox. |

Orchestrator (Claude Opus, this thread): verifies each agent's status file and
re-runs its VERIFY commands, commits per agent, relays blockers and keeps the
probe history.
