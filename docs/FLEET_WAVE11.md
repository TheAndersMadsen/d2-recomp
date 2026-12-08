# Fleet wave 11: Astra + GLM 5.3

User requested model allocation: Astra for difficult work; GLM 5.3 for routine work.
All wave10 tasks were read as terminal with no pending child runs before reassignment.
Existing uncommitted work is preserved. Root owns git commits and final acceptance.

Goal: native Diablo II on iPhone/macOS with multiplayer. Immediate milestone: scripted Single Player interaction from the reported main menu.

## Ownership

These assignments supersede corresponding wave10 ownership. Other files stay read-only.

- **boot-lead** (astra): tools/recomp/{run_boot,build_game,recover_boot_targets,recover_shared_tails,boot_trace,menu_path}.py + their tests; platform/host/boot_probe.c; runtime/src/dispatch.c, dispatch_test.c, runtime/include/d2r/dispatch.h; tests/claude_wave4/{boot_runner_test.py,test_recover_boot_targets.py}; tests/glm_wave1/{boot_probe_test.py,boot_tail_test.py,boot_import_test.c}; docs/reversing/{BOOT,BOOT_RUNNER,BOOT_TARGETS,BOOT_PROGRESS,MENU_PATH}.md, docs/reversing/glm/BOOT_*.md; metadata/boot/**; canonical build/game/. Own status/outbox under the same name.
- **lifter** (astra): tools/recomp/pcodelift.py, test_pcodelift*.py, test_{shift,integer}_flags.py, test_x87_regressions.py; runtime/include/d2r/cpu.h; runtime/src/cpu.c, cpu_test.c; docs/reversing/LIFTER.md. Own status/outbox under the same name.
- **adapters** (astra): runtime/src/{advapi,import_gap,kernel32_*,misc}_adapters.c, winshim.c, winshim_test.c + headers, runtime/include/d2r/teb.h; their tests in tests/{claude_wave4,glm_wave1,astra_wave2,astra_wave5}; docs/reversing/adapters/* except SOCKETS/AUDIO*/WINSOCK; docs/reversing/{SHIMS,IMPORT_CONTRACTS,ADAPTER_ACCEPTANCE}.md; metadata/win32-import-contracts.json; tools/recomp/{import_contracts,shim_coverage}.py + tests EXCEPT tests/claude_wave4/kernel32_sync_test.c and tests/glm_wave1/files_adapter_test.c (GLM adapter-tests owns those). Own status/outbox under the same name.
- **win-ui** (astra): runtime/src/{user32shim,user32shim_test,user32_adapters,gdi32_adapters}.c + headers; platform/host/{host_main,sdl_video,sdl_input,user32_host_input,gdi_host_bridge}.* , host_video.h, host_input.h, host_input_test.c; their tests; docs/reversing/USER32.md, docs/platform/{HOST,USER32_INPUT,GDI_BRIDGE}.md. Own status/outbox under the same name.
- **net-winsock** (astra): runtime/src/socket_stub_adapters.c, new winsock_adapters.c + headers; tests/claude_wave4/socket_stub_test.c, tests/glm_wave1/socket_adapter_test.c, tests/astra_wave10/winsock_*; docs/reversing/adapters/{SOCKETS,WINSOCK}.md. Own status/outbox under the same name.
- **apple-shell** (astra): platform/apple/**; docs/platform/apple.md; docs/THIRD_PARTY.md. Own status/outbox under the same name.
- **build-steward** (glm): Makefile; platform/host/host.mk; .github/**; tools/check_all.sh; docs/BUILD.md; docs/fleet/FLEET_STATUS.md. Own status/outbox under the same name.
- **adapter-tests** (glm): tests/claude_wave4/kernel32_sync_test.c; tests/glm_wave1/files_adapter_test.c. Own status/outbox under the same name.
- **media-maintenance** (glm): runtime/src/mixer.c; runtime/src/mixer_test.c; platform/host/sdl_audio.c; platform/host/sdl_audio.h. Own status/outbox under the same name.
- **naming** (glm): tools/recomp/{version_match,test_version_match,mac_twin,port_names}.py; metadata/version_map/**, metadata/names/**; docs/reversing/{VERSION_MAP,NAMES}.md. Own status/outbox under the same name.
- **integration-queue** (glm): docs/fleet/INTEGRATION_QUEUE.md. Own status/outbox under the same name.
- **smoke-verifier** (glm): ignored build/smoke-verifier-wave11/** only. Own status/outbox under the same name.

Coordination: docs/fleet/README.md. One compiler per agent; unique ignored snapshots. Only boot-lead writes canonical build/game or runs boot. No new schedules/watchers. Root verifies and commits concrete packages.
