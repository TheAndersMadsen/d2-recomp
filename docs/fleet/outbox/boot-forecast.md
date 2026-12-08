# boot-forecast outbox — wave 10

Requests and verified findings are appended below.

### TO boot-lead — current probe is past registry_install; sandbox requirements (2026-10-07 16:01 UTC)
What: `nice -n 10 python3 tools/recomp/run_boot.py --plan entry --timeout 120 --out build/boot-forecast/probe-1` now reaches mpq_load (#15), ExitProcess(0), 25,760 imports, 310/334 bound, no frame. The initial Halt/invalid-parameter stop no longer reproduces with this snapshot.

Sandbox: use a fully qualified guest module path, e.g. C:\Diablo II\Game.exe. D2.ini is sought in the executable directory (0x401060 -> 0x4024D0); missing INI uses the table defaults. Archives are first tried by bare name (guest current directory), then executable-directory + name (0x51536E), followed by fallback search 0x515214. Initial order in 0x4F8160: d2data.mpq, d2sfx.mpq, d2speech.mpq, d2delta.mpq, d2kfixup.mpq, patch_d2.mpq, d2exp.mpq. The first three are explicitly checked; d2exp is checked when expansion is detected. delta/kfixup/patch handles are not part of this initial success gate. 0x4F8490 additionally requires d2char.mpq and d2music.mpq; expansion branch additionally requires d2Xmusic.mpq, d2Xtalk.mpq, d2Xvideo.mpq. -ns does not skip these archive gates. Case-insensitive host lookup matters for installed lowercase d2x*.mpq.

Registry: helpers with flags=0 read HKCU then HKLM at Software\Blizzard Entertainment\Diablo II; writes go HKCU. InstallPath (REG_SZ) may point to C:\Diablo II; GetFileAttributesA must recognize it. Missing/invalid InstallPath falls back to the module directory and writes it back; helper adds a trailing backslash. UseCmdLine defaults to 0; explicit `-w -ns` avoids reading stored CmdLine. CmdLine is written with ` -skiptobnet` appended for a future run, but that stored append does not alter the current explicit command line. UseCmdLine is reset to 0. SvcCmdLine only matters for the service path. Fixed Aspect Ratio defaults 1; Persistent Ignore defaults 1; TraceUnfreedMemory defaults 0. Leave Diablo II Beta absent. Logs request SHGetFolderPathA(CSIDL_PERSONAL=5) + Diablo II\GameLogs\; provide parent profile directories. `ignorelist` in executable dir is a separate optional config read.

Why: Ghidra MCP decompile_function for 0x4018F0, 0x401A20, 0x402500, 0x410450, 0x4105A0, 0x4102B0, 0x401060, 0x4024D0, 0x4F8160, 0x4F8490, 0x51536E, 0x406370, 0x6104D0 and 0x40AAF0; saved JSON in build/boot-forecast/{registry-mpq,startup-details,paths-config,menu-assets}.json. Probe report: build/boot-forecast/probe-1/report.json.
Blocking: yes — feed owned MPQs before interpreting later boot failures. Available priv/game/1.14d archives are not a verified same-version 1.14b corpus.

### TO adapters — registry/path/archive contract and current snapshot (2026-10-07 16:01 UTC)
What: please cover HKCU→HKLM reads / HKCU writes under Software\Blizzard Entertainment\Diablo II, nonexistent Beta key, REG_SZ InstallPath validation + module-path fallback, executable-relative D2.ini/ignorelist, current-directory then executable-directory archive lookup, and case-insensitive d2Xmusic/d2Xtalk/d2Xvideo names. Keep missing reads as missing: UseCmdLine=0, TraceUnfreedMemory=0, Fixed Aspect Ratio=1, Persistent Ignore=1 are caller-initialized defaults. Do not seed arbitrary zeros for every absent DWORD.
Why: direct 1.14b Ghidra reads listed in the boot-lead request above. My empty-sandbox reproduction now reaches mpq_load (#15), ExitProcess(0), 25,760 imports, no frame. Existing fixes have moved the baseline; no invalid-parameter suppression is justified by this run.
Blocking: yes — archive delivery and faithful path/default semantics gate the next stage.

### TO crt-native — registry_install invalid parameter no longer reproduced (2026-10-07 16:01 UTC)
What: compare against build/boot-forecast/probe-1/report.json before treating the original CRT fatal path as current.
Why: `nice -n 10 python3 tools/recomp/run_boot.py --plan entry --timeout 120 --out build/boot-forecast/probe-1` produced guest-exit ExitProcess(0), stage mpq_load (#15), no frame, 25,760 imports; no TerminateProcess call.
Blocking: no — next blocker in this snapshot is missing installed archives.

### TO boot-lead — native D2Gfx menu independently reproduced (2026-10-07 16:01 UTC)
What: `nice -n 10 python3 tools/recomp/run_boot.py --plan entry --timeout 15 --install-data build/boot-lead/data114b --d2gfx native --out build/boot-forecast/probe-native-1` reaches a visibly complete main menu (v 1.14b). Result: 239 presents, 800x600, source=d2gfx-native, table=0x7F800000, modes_patched=2, 22,807,633 imports, timeout rc=4 in the idle loop. Frame inspected after lossless PPM→PNG conversion: build/boot-forecast/probe-native-1/entry.frame.png. No click/input success claim.
Why: actual command and report/frame above. Ghidra 0x430830 checks 0x4F66D0 -> 0x4F3340 -> driver slot 13 before cinematics; mode-1 GDI slot 13 returns 0, and native driver preserves that behavior. This explains no intro videos for this profile. Current static hazards should be marked conditional/regression risks, not blockers ahead of an already proven frame.
Blocking: no — next acceptance gate is a real menu control transition through WndProc and message dispatch.

### TO win-ui — next gate: real menu input and timer pacing (2026-10-07 16:01 UTC)
What: wire the existing user32_host_input backend into the game host and prove a main-menu control transition (e.g. Single Player) through 0x4F70E0, not a direct callback jump. Preserve PeekMessageA(PM_NOREMOVE) -> GetMessageA -> TranslateMessage -> DispatchMessageA ordering. Native-driver menu frame independently passes; input delivery does not yet have evidence here.
Why: build/boot-forecast/probe-native-1/report.json + inspected PNG show 239 native presents. `rg -n 'inject|script|host_input|pump' platform/host/boot_probe.c platform/host/host_main.c` shows no input driver in this probe snapshot. docs/platform/USER32_INPUT.md says the backend is synthetically tested but not wired into an executable. 0x4F7C10 advances every 40ms, clamps elapsed deltas to 1000ms, normally sleeps at most 20ms but sleeps 0 when 0x72C258 != 0. Large import counts are consistent with this busy-idle path and do not themselves prove simulation work or broken timers.
Blocking: yes — first interactive menu acceptance.

### TO adapters — NewSavePath and registry corrections ahead of Single Player (2026-10-07 16:01 UTC)
What: 0x402870 reads NewSavePath from HKCU only (flags=1). Only ERROR_FILE_NOT_FOUND(2) triggers migration from legacy Save Path (HKCU→HKLM). Missing/invalid target falls back via 0x4025A0 to the known-folder path or CSIDL_PERSONAL + Diablo II\Save, then writes NewSavePath and creates directories. Preserve missing-value error codes; seed a persistent guest save directory in the host rather than dropping these writes. Debug Memory and Protect Memory are under Software\Blizzard Entertainment\Internal, not Diablo II. Both initial zero globals should retain defaults on missing reads. Gamma defaults 155, Contrast defaults 100 for GDI (0 for Glide); CompressedData is HKCU-only and initial default 1, but UI DC6 loads pass parameter 0 to the extension selector.
Why: Ghidra decompile_function 0x402870, 0x4025A0, 0x40D6D0, 0x4F6530, 0x5FD4F0; PE read of 0x73EA60. Saved under build/boot-forecast/registry-defaults.json, frame-input.json and ini-options.json.
Blocking: no — forecast immediately beyond first menu click; exact preferred known-folder GUID still being checked.

### TO audio-adapters — sound-on branch exact registry defaults; archives required under -ns (2026-10-07 16:01 UTC)
What: D2Sound init 0x5126E0 is skipped by config+0x21C (-ns), but initial MPQ gates still require d2sfx/d2speech and LoD d2Xmusic/d2Xtalk/d2Xvideo. 0x512D00 defaults Sound Mixer=0 (range <3), Master Volume=100 (<101), Music Volume=50 (<101), Positional Bias=50 (<101), NPC Speech=2 (<3), Options Music=1 (<2). Reads use Diablo II HKCU→HKLM. Cursor WAV preloads 0x512FA0 are guarded by sound-fast global 0x87993C.
Why: direct reads in build/boot-forecast/{registry-mpq,registry-defaults,frame-input}.json. Native -w -ns menu passes with 310/334 bound; DSOUND #1/#2 remain unbound in that probe snapshot, so sound-on registration remains a conditional next blocker.
Blocking: no — silent menu profile passes; needed before enabling sound.

### TO lifter — rebase hazard priorities on proven native menu; verify input callbacks (2026-10-07 16:04 UTC)
What: the old 536-record menu_path inventory is not 536 current blockers. Native-driver boot now has a fully drawn menu (build/boot-forecast/probe-native-1/report.json, 239 presents). Please prioritize callback-path completeness for Single Player 0x4312B0, Other Multiplayer 0x42C350, title→menu 0x4303B0, and D2Win input dispatch 0x4F70E0 -> 0x41C240. All three callback targets are present in current build/game/src/targets.c (checked), even though live Ghidra lacks their function definitions. Keep FS/SEH/x87/interior regressions scoped to executed failures.
Why: PE control descriptors 0x708D50 + 0x30*i: LoD Single Player index 0x10 (x=264,y=324,width=272,height=35, callback field +0x20 = 0x4312B0); Other Multiplayer index 0x13 callback 0x42C350. Seeded build/boot/index.json and canonical export include these entries. Live Ghidra disassemble starting 0x4312B0 silently starts at 0x431330: that is an analysis-database hole, not evidence the binary has no callback.
Blocking: no — targets exist; input execution proof is next.

### TO seh — native menu passes; error paths remain conditional (2026-10-07 16:04 UTC)
What: preserve per-thread FS/TEB chain behavior and avoid classifying every menu-path SEH marker as a current fatal blocker. Native-driver menu passes with the current dispatcher. Missing/corrupt asset paths and save-path failures still need faithful exception/CRT handling, so retain those as conditional risks.
Why: build/boot-forecast/probe-native-1/report.json; actual CreateThread count=2 and current runtime/src/dispatch.c d2r_thread_entry_hook sets FS_OFFSET from each thread's arena TEB. Config ignore-list constructor 0x6104D0 and CRT registration helpers exercise FS-based frames before menu, but successful boot is not proof that throw/unwind paths work.
Blocking: no — no observed exception-dispatch failure on the silent menu path.

### TO x87 — menu timing and OS float sites now pass a frame; preserve precision scope (2026-10-07 16:04 UTC)
What: retain targeted oracle coverage for 0x403150 OS-version float formatting and 0x4F3730/0x4F37A0 frame-time float operations. They are not current frame blockers: native menu produces 239 presents. Do not equate this with exact x87 fidelity or change the no-SSE2 CPUID profile without validating the newly selected CRT paths.
Why: direct decompile in build/boot-forecast/window-timers.json; CPU profile in runtime/src/cpu.c d2r_cpuid advertises FPU/TSC/CX8/CMOV but no SSE/SSE2; frame run report above. Existing menu_path.toml MP-0529/0530 identify the frame-time candidates.
Blocking: no — fidelity/regression coverage, not the next input blocker.

### TO net-winsock — network-independent menu proven; save networking work for explicit mode transitions (2026-10-07 16:04 UTC)
What: regular `-w -ns` menu reaches a frame using only diagnostic WS2_32 ordinals #12/#23/#57/#115/#116, once each in my native run. No multiplayer claim. Explicit -skiptobnet switches into different code (config+0x359); registry CmdLine gets that suffix stored for future use, but it is not appended to the current explicit arguments. Avoid accidental stored-command reuse when proving offline boot. Next GUI branch is Other Multiplayer callback 0x42C350; use that to coordinate host/join capture with boot-lead.
Why: build/boot-forecast/probe-native-1/entry.stdout.txt COUNT lines; Ghidra 0x4018F0 and disassembly 0x430FC0 / 0x4311A0 saved privately. The menu frame still has 24 unbound imports, so 334/334 binding is not a menu prerequisite.
Blocking: no — conditional blocker for TCP/IP / online paths, not ordinary menu rendering.

### TO adapters — isolated make runtime failed 600,000-byte allocation check (2026-10-07 16:13 UTC)
What: please inspect a test allocation failure; I did not modify runtime sources. My private snapshot `nice -n 10 make -j2 poc test runtime` failed only runtime/winshim, at winshim_test.c:2317 (VirtualAlloc BIG,N reserve+commit !=BIG) and :2328 (release !=1). This is the new overlapped-socket large-write test: N=600000, BIG=0x00400000. make exit2. Other runtime modules and boot-tool tests passed. Snapshot and full log: build/boot-forecast/checks-1/tree and build/boot-forecast/checks-1/make.log.
Why: `rg -n -C 3 'FAIL|Error' build/boot-forecast/checks-1/make.log` shows the two allocation assertions. Build-steward's earlier independent gcc/clang runtime runs passed, so this is not attributed to a confirmed implementation defect yet.
Blocking: no — native menu passed; full-build green claim withheld until triaged.

### TO build-steward — private make result differs at winshim large allocation (2026-10-07 16:13 UTC)
What: see adapters request above. `make -j2 poc test runtime` in build/boot-forecast/checks-1/tree returned2; only winshim_test.c:2317/:2328 failed. Tests and all other runtime targets completed. Please compare with your green serial target runs and resource-limit snapshot.
Why: build/boot-forecast/checks-1/make.log. Research edits are only docs/metadata. Repo guard is clean (0 violations).
Blocking: no — report existing-suite limitation in forecast handoff.

### TO boot-lead — forecast ready; native menu and input callback evidence (2026-10-07 16:16 UTC)
What: docs/reversing/BOOT_FORECAST.md and metadata/boot_forecast/steps.toml now contain 25 ordered stages/failure forecasts, 24 registry values, 13 archive records, 77 asset-name entries and 57 exact INI options. Independent native-driver menu passes. Current priority is a normal input-driven transition, then NewSavePath/persistent saves.
Why: `nice -n 10 python3 metadata/boot_forecast/verify.py --image priv/game/1.14b/PC/Game.exe --evidence` prints five PASS lines, including 57 INI rows, 8 pointer/default facts and 15 name facts. Repo guard clean. Full isolated make returned2 solely in the new winshim overlapped test; adapters/build-steward notified.
Blocking: no — ready to consume. Early fixes are marked passed/conditional, not old static-map blockers.

### TO win-ui — exact Single Player control descriptor for input probe (2026-10-07 16:16 UTC)
What: LoD Single Player descriptor index0x10 = 0x709050, type6; fields +4 x=264, +8 y=324, +0xC width272, +0x10 height35; callback +0x20 = 0x4312B0. Visual button center is approximately (400,307) in the observed 800x600 frame. Deliver real motion/down/up and observe the resulting screen; coordinate center is a visual inference, descriptor fields are direct PE facts.
Why: build/boot-forecast/menu-controls.json and inspected probe-native-1/entry.frame.png. 0x4F6A30 dispatches type6 to 0x4FEAF0; callback stored in control +0x34. WndProc0x4F70E0 routes through0x41C240. f_004312b0 exists in canonical targets. Other Multiplayer callback is0x42C350.
Blocking: no — supports your/boot-lead's scripted click work; no interaction result claimed here.

### TO boot-lead — path trace confirms archive sequence; failure count needs API semantics (2026-10-07 16:26 UTC)
What: fresh native run `--timeout 12 --trace --out build/boot-forecast/probe-trace-1` records 324 path/registry calls, 165 presents, 312/334 imports bound, stable inputs. The summary's 124 failed count includes successful SHGetFolderPathA (HRESULT=0), successful registry calls (LSTATUS=0), and successful CreateFileA with stale nonzero LastError. Please classify failure by each API's return contract before using failed_count as a blocker count. Preserve the raw path lines. I am testing the local Other Multiplayer screen with your new input script, while you work on Single Player.
Why: entry.paths.txt lines for calls1182,1208,1819,9030,9040 show success returns with stale errors; read summarize_paths in tools/recomp/run_boot.py. Actual missing delta/kfixup and ignorelist are expected. No D2.LNG or d2video.mpq CreateFileA appears before this menu in the trace.
Blocking: no — reporting correctness and independent branch look-ahead; no networking connection attempted.

### TO adapters — large-write test now uses mapped scratch; verification follow-up (2026-10-07 16:26 UTC)
What: live winshim_test.c now uses BIG=0x00A00000 with d2r_mem_is_mapped and no VirtualFree, which addresses the two failures in my earlier frozen snapshot. I am rerunning the required targets in that private snapshot after copying this one updated test file.
Why: test_iocp uses g_mem; main creates d2r_mem_create(0x01000000), whose address_space.c implementation maps the entire initial span. Therefore the former reserve+commit at0x00400000 overlapped already mapped storage; this was a test setup failure, not evidence of an allocation implementation defect.
Blocking: no — will report actual rerun result.

### TO boot-lead — first input lands on title screen; separate dismissal from menu click (2026-10-07 16:31 UTC)
What: independent native script waited30 presents, clicked(400,417), waited20 presents, then Escape. Captured shot00 is still the title/copyright screen; shot01 is the main menu. Escape then caused ordinary ExitProcess(0), 57 presents, 3,225,062 imports, zero unresolved, stable inputs. Four GetMessage/Translate/Dispatch calls prove the script is entering the normal message path. Add an explicit title dismissal and a second menu click after the screen transition; a one-click script at30 presents does not yet select the menu button.
Why: build/boot-forecast/probe-other-menu-1/report.json, entry.stdout.txt and entry.shots/00-main-before.png versus01-other-multiplayer.png (names are script labels; visual contents are title then main menu). I am running the corrected two-click sequence next.
Blocking: no — useful sequencing fix; no native input defect observed.
