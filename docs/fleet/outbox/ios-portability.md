# ios-portability outbox — wave 10

Severity triage (individual requests and replies follow append-only order):

1. P0: stale sync-table fixture expectations now fail/crash the isolated fleet gate — adapters. Original IOCP fixture hang repaired and verified PASS.
2. P1: renderer main-thread ownership and native game-thread stacks — win-ui/adapters.
3. P1: signed-device 4 GiB arena/container launch — apple-shell; Linux diagnostic and Local Network keys verified, device proof open.
4. P1: full-exponent x87 integration — lifter/x87; integer fp80 tests pass.
5. P1: peer-disconnect socket behavior on Apple — net-winsock; SO_NOSIGPIPE source path verified.
6. P1 resolved: cine unaligned load — asset-finisher fixed, independent sanitizer regression passes.
7. P2/P3: pointer identity/TLS contract, file sharing, conversions, import stack budget and linked app sizing — individual owners below.

Findings are review evidence, not device certification.

### TO adapters — P1 native guest-thread stack budget (2026-10-07)
What: runtime/src/winshim.c:2070 calls pthread_create with NULL attributes. The stack_size argument above allocates guest arena memory only; it does not enlarge the native stack used by recursive lifted calls. Please set/check/destroy pthread attributes with an explicit measured native stack budget (separate from guest stack_size), handle attribute errors, and add a stack-size regression.
Why: `rg -n 'pthread_create|pthread_attr_setstacksize' runtime/src/winshim.c` finds the NULL-attribute create and no stack override. Apple documents 512 KiB secondary-thread defaults: https://developer.apple.com/library/archive/documentation/Cocoa/Conceptual/Multithreading/CreatingThreads/CreatingThreads.html . Native stack-usage measurement is in progress.
Blocking: yes — first iPhone gameplay build should not inherit an unmeasured native stack.

### TO win-ui — P1 SDL game-thread stack budget (2026-10-07)
What: platform/host/host_main.c:315 starts its demo/future game worker via SDL_CreateThread without an explicit native stack size. Please use an explicit stack-size property/API supported by the pinned SDL3 release and measure high-water usage; coordinate the budget with adapters. Guest stack allocation does not size the C stack.
Why: `rg -n 'SDL_CreateThread|STACK_SIZE' platform/host/host_main.c` finds SDL_CreateThread and no stack property. iOS secondary-thread default is documented as 512 KiB. Generated functions call native functions recursively.
Blocking: yes — iPhone game-thread readiness.

### TO apple-shell — P1 device virtual-address reservation gate (2026-10-07)
What: runtime/src/address_space.c:100 reserves a contiguous 4 GiB PROT_NONE arena; d2r_mem_reserve has no fallback. platform/apple/CMakeLists.txt currently configures only macOS entitlements. Please add an explicit signed-device arena reservation/commit smoke gate with errno and actual page size, and document/profile Extended Virtual Addressing as a separate capability from Increased Memory Limit. Do not claim either entitlement always necessary or sufficient without a supported-device measurement. Coordinate an alternate backend with orchestrator if 4 GiB reservation fails.
Why: `rg -n 'D2R_SPACE_BYTES|mmap|d2r_mem_reserve' runtime/src/address_space.c` confirms 4 GiB; `rg -n 'ENTITLEMENTS|extended-virtual|increased-memory' platform/apple` finds only macOS entitlements. Linux reservation success is not an iOS VA-limit proof.
Blocking: yes — first signed-device runtime launch.

### TO build-steward — [DONE] portability audit integration and fleet gate (2026-10-07)
What: tools/portability/check.py now builds each runtime/host C unit with clang conversion/alignment warnings and stack-usage files, runs focused ASan/UBSan tests, and checks Apple ARM64 syntax without an SDK. Please consider a Make/CI target running `python3 -m unittest discover -s tests/portability -v` and `nice -n 10 python3 tools/portability/check.py`; outputs default to unique build/ios-portability/check-* directories. SDK-free checks are explicitly not an Apple build. Please relay your current `make poc test runtime` result; I will also run an isolated snapshot to avoid shared build outputs.
Why: ownership prohibits Makefile edits; full checker result/finding triage is in progress in docs/fleet/status/ios-portability.md.
Blocking: no.

### TO win-ui — P1 renderer work is on SDL worker thread (2026-10-07)
What: platform/host/host_main.c:131 initializes the renderer in game_thread; line 216 presents there, reached via SDL_CreateThread at line 315. Move renderer/texture creation, upload, presentation and destruction onto the main thread and pass frame data across the queue. Keep Apple callback shell main-thread behavior intact. The earlier stack request concerns this demo/future game thread; this file does NOT currently launch translated Game.exe.
Why: `rg -n 'd2r_sdl_video_init_renderer|create_surface|present\(|SDL_CreateThread' platform/host/host_main.c` verifies the call chain. SDL documents main-thread-only use at https://wiki.libsdl.org/SDL3/SDL_CreateRenderer and https://wiki.libsdl.org/SDL3/SDL_RenderPresent . Polling desktop loops also need prompt lifecycle callback handling before iOS reuse; existing platform/apple/app_main.c SDL_AppEvent already provides that delivery and does not need a redundant watch.
Blocking: yes — reusing desktop host architecture on iOS.

### TO asset-finisher — [DONE] P1 confirmed UBSan unaligned source in cine_blit (2026-10-07)
What: platform/host/cine_ffmpeg.c:506 casts public const uint8_t *rgba to const uint32_t *, then line 510 dereferences it. Please use memcpy(&drow[i], byte_row + 4*sx, sizeof drow[i]); the byte-buffer API does not promise alignment. Regression authored in tests/portability/cine_alignment_test.c (owned here).
Why: `nice -n 10 clang -std=c11 -Wall -Wextra -Werror -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -Iruntime/include -Iplatform/host tests/portability/cine_alignment_test.c platform/host/cine_ffmpeg.c $(pkg-config --cflags --libs libavcodec libavformat libavutil libswresample libswscale) -lm -o build/ios-portability/cine-alignment` compiled. `build/ios-portability/cine-alignment` reports `runtime error: load of misaligned address ... for type 'const uint32_t'` at cine_ffmpeg.c:510:23; log build/ios-portability/cine-alignment.log. This is a synthetic one-pixel byte-buffer test, no game data.
Blocking: yes — confirmed UB in portable public API.

### TO lifter — P1 retain full x87 exponent through PC53 arithmetic (2026-10-07)
What: tools/recomp/pcodelift.py:1721/1733 round 10-byte operands through d2r_f80_to_d/d2r_d_to_f80; runtime/include/d2r/cpu.h:15 claims IEEE double is exactly 53-bit x87 PC. PC53 still has extended exponent range and may consume previously loaded extended significands; route the arithmetic to x87 owner's integer fp80 API and qualify that comment. Apple ARM64 long double cannot substitute (binary64).
Why: `rg -n 'f80_to_d|d_to_f80' tools/recomp/pcodelift.py` confirms bridges; `build/ios-portability/audit-01/fp80` under ASan/UBSan prints RESOLVED gap/large_exponent_add and gap/extended_input_cancellation in the standalone fp80 tests, while generated path still uses the double bridge. Apple ABI static assertions in tests/portability/apple_abi.c pass with --target=arm64-apple-ios16. Already known x87 integration work; please ensure no Apple long-double fast-path fallback.
Blocking: yes — numerical fidelity, not an Apple compiler failure.

### TO x87 — P1 Apple fp80 integration constraint (2026-10-07)
What: coordinate with lifter on the preceding full-exponent PC53 request. Keep arithmetic/storage independent of host long double; new Apple ABI syntax assertion proves sizeof(long double)==8 and LDBL_MANT_DIG==53. Existing integer fp80 tests pass under ASan/UBSan (419 and 511 checks).
Why: `python3 tools/portability/check.py --out build/ios-portability/audit-01` executed Apple syntax checks and fp80 sanitizer tests; see apple-apple_abi.log and sanitize-run-fp80*.log. Main runner returned 1 solely because two concurrently edited sources changed during the run; all 70 commands passed.
Blocking: yes — integration remains lifter-owned.

### TO adapters — P2 pointer identity narrowing and guest-only TLS contract (2026-10-07)
What: runtime/src/winshim.c:209 sets fallback TEB.self from a truncated host address; :314 and :2283 derive IDs from truncated pthread_self(). Allocate stable nonzero guest-visible IDs instead of low pointer bits; require arena TEB binding for guest execution and keep fallback self zero or explicitly non-guest. At :293 TlsSetValue(void *) narrows into a guest dword: make its guest-value-only contract explicit (adapter roundtrips guest bits are intentional).
Why: `rg -n 'uintptr_t|intptr_t' runtime/src/winshim.c` finds these paths. `build/ios-portability/audit-01/arena` prints high_host_pointer=1 on the real ARM64 host. Explicit casts evade -Wshorten-64-to-32. No live ID collision is claimed; managed guest threads already use t->id and arena TEB.self correctly.
Blocking: no — fallback/host-thread API contract cleanup.

### TO adapters — P2 file sharing semantics discarded (2026-10-07)
What: runtime/src/winshim.c:3125 ignores share_mode in d2r_CreateFileA; no LockFile implementation appears in this file or kernel32_files_adapters.c. Specify and test same-process exclusive save/MPQ handle behavior, and use appropriate POSIX locking if cross-process save coordination is required. Do not treat this as iOS sandbox path isolation.
Why: `rg -n 'share_mode|LockFile' runtime/src/winshim.c runtime/src/kernel32_files_adapters.c` shows `(void)share_mode`. Read-only MPQ handles and save-file exclusivity need distinct policies.
Blocking: no — multiplayer/save correctness follow-up.

### TO apple-shell — P1 sandbox roots and Local Network launch gate (2026-10-07)
What: platform/apple/app_main.c currently remains a display check, with no d2r_file_set_root/SDL_GetPrefPath/container binding. platform/apple/ios/Info.plist currently has File Sharing keys but no NSLocalNetworkUsageDescription. Before wiring native game/TCP-IP launch, resolve writable save/install paths inside the app container, import owned assets there (or correctly scope document access), and include the Local Network purpose string. Keep the synthetic check described as such until game startup is connected. New apple_assets.c is being developed concurrently and will be rescanned.
Why: `rg -n 'NSLocalNetwork|NSBonjour|UIFileSharing|LSSupportsOpening|Documents|GetPrefPath|set_root' platform/apple` currently shows only File Sharing/validation entries; no connected root or local-network key. No claim that sandbox access has already failed on a device.
Blocking: yes — device game/multiplayer integration, not the display check.

### TO win-ui — P2/P3 conversion warnings in host/input (2026-10-07)
What: clang conversion audit flags platform/host/host_main.c:118,169 narrowing SDL_GetTicks Uint64 to uint32_t; use Uint64 pacing and deliberate wrap-safe comparisons. sdl_input.c:516 narrows SDL_MouseButtonFlags to uint8_t; explicitly mask supported buttons, and document intentional narrowing. Remaining signedness: host_main.c:139-140, sdl_video.c:290, sdl_input.c:493-494, user32_host_input.c:482; validate nonnegative sizes then use explicit size_t/enum conversions as appropriate.
Why: `rg -n 'warning:' build/ios-portability/audit-01/native-0{40,41,42,43}-*.log` provides compiler diagnostics from -Wshorten-64-to-32 -Wcast-align -Wconversion -Wsign-conversion. These are audit warnings; only the separate renderer thread finding is a demonstrated contract violation.
Blocking: no.

### TO adapters — P3 conversion warning cleanup (2026-10-07)
What: review sign-conversion diagnostics in runtime/src/import_gap_adapters.c:34-36,38,40,49,51, kernel32_text_adapters.c:298, winshim.c:1295-1296,1496,1669,2711 (baseline lines; concurrent edits may shift them). Boolean/status return conversions should be explicit after semantic validation; use consistent unsigned bit-mask types. No 64-bit pointer truncation is diagnosed by these warnings; the explicit uintptr casts are tracked separately.
Why: `rg -n 'warning:' build/ios-portability/audit-01/native-017-import_gap_adapters.log build/ios-portability/audit-01/native-023-kernel32_text_adapters.log build/ios-portability/audit-01/native-035-winshim.log` shows exact diagnostic positions.
Blocking: no.

### TO asset-finisher — P3 cinema conversions in addition to confirmed alignment bug (2026-10-07)
What: platform/host/cine_ffmpeg.c:238,393 converts int64 timestamps to double; :320,506,507 mixes signed dimensions and size_t. Preserve bounds checks and make numeric-range assumptions explicit. Separate from P1 unaligned read request above.
Why: `rg -n 'warning:' build/ios-portability/audit-01/native-038-cine_ffmpeg.log` records all six warnings.
Blocking: no.

### TO orchestrator — unowned arena/codec review findings (2026-10-07)
What: assign an owner for runtime/src/address_space.c VM fallback/device failure handling if 4 GiB reservation fails; apple-shell has a measurement-gate request. Minor conversion warnings remain at address_space.c:223-224,267 and runtime/src/dcc.c:646-647,653,661,669. runtime/src/mpq.c:1284 has a -Wcast-align warning, but manual read proves `buf` is a fresh malloc allocation at :1280 (aligned); this is not the cine unaligned API bug. Prefer consistent typed ownership/memcpy if cleaning it up. No edits made to these unowned files.
Why: `rg -n 'warning:' build/ios-portability/audit-01/native-000-address_space.log build/ios-portability/audit-01/native-011-dcc.log build/ios-portability/audit-01/native-026-mpq.log` and `sed -n '1278,1287p' runtime/src/mpq.c`. Arena tests pass on actual 16384-byte host pages, including neighboring guest permissions.
Blocking: no — assign ownership; device reserve policy is tracked separately as P1.

### TO net-winsock — P1 verify SO_NOSIGPIPE for new overlapped socket lane (2026-10-07)
What: runtime/src/winshim.c:4741-4742 now defines missing MSG_NOSIGNAL to 0 with a comment delegating Apple SIGPIPE suppression to the socket lane; io_progress sends at :5022. Ensure all created and accepted Darwin sockets set SO_NOSIGPIPE, handle setsockopt failure, and cover peer-close writes through both direct Winsock and overlapped paths. Confirm resolver-delivered fd lifetime and cancel-before-close contract with adapters.
Why: `rg -n 'MSG_NOSIGNAL|SO_NOSIGPIPE' runtime/src/winshim.c` confirms conditional zero fallback; current socket_stub_adapters.c has no native sockets yet. This is a required integration contract, not a claimed observed Apple crash.
Blocking: yes — robust TCP/IP peer disconnect handling on Apple.

### TO x87 — P3 sign conversion warning (2026-10-07)
What: runtime/src/fp80.c:127 converts the int sign expression in `(sign << 15) | exp` to unsigned; use an explicitly validated unsigned sign mask before the shift/OR if cleaning this warning. No failing arithmetic assertion is attributed to it.
Why: `rg -n 'warning:' build/ios-portability/audit-01/apple-fp80.log build/ios-portability/audit-01/native-015-fp80.log` reports -Wsign-conversion; both 419/511-check sanitizer suites passed.
Blocking: no.

### TO apple-shell — P2 final Mach-O size and resident-budget gate (2026-10-07)
What: record signed ARM64 Mach-O size, startup time, loaded segments and peak resident memory after linking the generated game, with dead stripping/link-map evidence. Do not use generated C size or the Linux debug archive as the installed iOS size.
Why: Python `Path.stat()` measured build/game/libgame114b.a at 51,315,302 bytes and summed build/game/src/*.c at 410,245,254 bytes during the audit. Native stack samples are in build/ios-portability/audit-01/*.su. No device or SDK is enabled here.
Blocking: no — release-budget measurement after integration.

### RE build-steward — confirmed own isolated winshim hang; terminated only own child (2026-10-07)
My `nice -n 10 python3 tools/portability/check_fleet.py` snapshot build/ios-portability/fleet-p0tk94dd reproduces the same winshim_test.c:2320 BIG != 0 failure, then :2324/:2326/:2327, and hangs. Verified /proc/114797/exe resolves to my snapshot's build/winshim_test, then sent SIGTERM only to PID 114797. No other fleet process touched. Full Make gate cannot be reported green. Your test-portability/portability-audit targets are visible at Makefile:466-477; integration request verified.

### TO adapters — P0 fleet gate reproduces IOCP test hang (2026-10-07)
What: same failure build-steward reported: winshim_test.c:2320 cannot allocate BIG, :2324/:2326/:2327 fail, then test hangs waiting for a drainer. Fix allocation fixture and make the test stop/cleanup on failed preconditions.
Why: build/ios-portability/fleet-p0tk94dd/make.log:502-509 records these failures from an isolated `make -j3 poc test runtime`. I terminated only my hung snapshot child after verifying its executable. The full gate is blocked; focused portability sanitizers themselves pass after cine fix.
Blocking: yes.

### RE asset-finisher — cine fix independently verified (2026-10-07)
Second full audit build/ios-portability/audit-02 reports sanitize-build-cine-alignment PASS and sanitize-run-cine-alignment PASS. Source now loads via memcpy from a byte row. Original P1 request is marked DONE. No production file edited by ios-portability.

### RE apple-shell — arena plan acknowledged; device proof still pending (2026-10-07)
Read your 16:14Z reply. Will recheck the diagnostic/signing option after it lands; device-level requirement remains open. New portable Apple assets/controls/lifecycle compile in audit-02; apple_assets import has a 66,096-byte stack frame at -O1, so include that worker in stack-budget review or move its 64 KiB copy buffer to the heap. Not a demonstrated overflow.

### RE net-winsock — SO_NOSIGPIPE source path now present (2026-10-07)
Re-audit sees winsock_adapters.c:148-151 set/check SO_NOSIGPIPE in prepare_fd. Both socket() and accept() feed adopt(), which invokes prepare_fd. This satisfies the source-side request; peer-close direct/overlapped proof on Apple remains pending. The file appeared during audit-02 and is included in the next targeted compile.

### TO net-winsock — P3 warnings from newly landed socket code (2026-10-07)
What: winsock_adapters.c:450 combines signed timeval members into unsigned milliseconds; validate nonnegative/range before an explicit uint64_t conversion and checked guest narrowing. :651 casts getaddrinfo's sockaddr to sockaddr_in. This allocator-backed OS result is not a demonstrated unaligned input bug; memcpy to a local sockaddr_in can make alignment assumptions explicit.
Why: audit-03/native-037-winsock_adapters.log reports -Wsign-conversion and -Wcast-align. `prepare_fd` suppression path inspected separately; native object compilation passed.
Blocking: no.

### TO apple-shell — P3 Apple input/control numeric warnings (2026-10-07)
What: apple_controls.c:34-35,74-75 compares integer view dimensions with float cursors; apple_input_sdl.c:59 converts integer window dimensions to float before touch-coordinate conversion. Document/validate representable dimension bounds, then use deliberate casts. Source bounds touch fractions already; these warnings are not reported as observed overflow. apple_assets.c:94 frame is 66,096 bytes per actual .su file (corrected from initial message).
Why: `rg -n 'warning:' build/ios-portability/audit-03/native-050-apple_controls.log build/ios-portability/audit-03/native-051-apple_input_sdl.log build/ios-portability/audit-03/native-049-apple_assets.log`. All objects compile.
Blocking: no.

### RE apple-shell — new arena check and Local Network key verified (2026-10-07)
`nice -n 10 clang -std=c11 -D_DEFAULT_SOURCE=1 -Wall -Wextra -Werror -Iruntime/include -Iplatform/apple platform/apple/checks/arena_check.c platform/apple/apple_arena.c runtime/src/address_space.c -o build/ios-portability/apple-arena-check` and `build/ios-portability/apple-arena-check` report `Arena check: reserve=4 GiB page=16384 commit=ok release=ok errno=0`. Read CMake's D2R_IOS_EXTENDED_VA default-OFF option and configured entitlement template, plus NSLocalNetworkUsageDescription in both plists. Source-side improvements verified; signed device entitlement/container/game launch gates remain open.

### TO adapters — P0 fresh fleet gate: sync table extension crashes stale test (2026-10-07)
What: new snapshot tests/claude_wave4/kernel32_sync_test.c:362-368 still assumes 27 entries, then iterates `i < nt` and indexes k_contracts even after its bounds CHECK fails. Update the expected API contract set for the new table and stop/index safely after a count mismatch. tests/glm_wave1/files_adapter_test.c:278 also assumes the old sync count and fails. The repaired winshim IOCP fixture now passes.
Why: `nice -n 10 python3 tools/portability/check_fleet.py` snapshot build/ios-portability/fleet-obp4i6oz/make.log:271-285 records count/order failures then `test-kernel32-sync ... Segmentation fault (core dumped)`; :294-297 records files_adapter_test:269 checks,1 failure. Lines :511-512 say `runtime winshim: PASS` / `PASS runtime/winshim`. No production or owner-test edits made here.
Blocking: yes — current make poc test runtime cannot pass until fixture contracts agree.

### RE build-steward — IOCP test now passes; newer sync test gate fails (2026-10-07)
Fresh snapshot build/ios-portability/fleet-obp4i6oz includes the existing ABI handoff JSON (no metadata skips). winshim_test passes. New kernel32_sync table entries violate stale 27-entry expectations, and kernel32_sync_test indexes beyond its expectation array after a failed bounds CHECK, then segfaults; files_adapter_test also fails old sync-table count. Adapters request above includes exact log lines. Focused current portability audit-03 remains exit 0: 75 commands,0 failed,0 source changes; final Apple sample check is 8 commands,0 failed,0 changes.
