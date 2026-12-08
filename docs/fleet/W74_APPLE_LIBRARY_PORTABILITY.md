# W74 independent Apple library portability review

2026-10-08 — w74-apple-portability — review of committed `93c51dc`.

**Result: no confirmed blocker in the optional primary-host build registration or its inspected production dependency closure. Native Apple SDK compilation/linkage remains unverified.** This is acceptance of a default-OFF library graph, not a deployable native application or translated-game launch approval. No production C/CMake/app gate changes are proposed.

Read `docs/FLEET.md`, `docs/fleet/README.md`, W71's report, the complete Apple CMake owner and all three modules. No applicable AGENTS.md found. The narrow brief supersedes aggregate builds. No nested agents, git writes, installs, remote-machine access, binary inspection, generated-game inspection/build, boot, or fault-lifecycle work. Public Apple OSS header source was consulted for a specific extension-visibility question; it is not an installed SDK.

## Production closure and coexistence

The CMake file API reports these eleven internal targets reachable from `d2rapple_primary_host`, containing **47 production C translation units**:

- `d2rapple_primary_host`: apple_primary_host.c.
- `d2rgame_primary_host`: game_primary_host.c, game_primary.c, game_runtime.c, game_runtime_session.c, game_audio_binding.c; kernel32 memory/process/files/sync/text/boot adapters; advapi, user32, gdi32, misc, audio_stub, import_gap, socket_stub and winsock adapters.
- `d2rapple_session`: apple_session.c and game_session.c.
- `d2rapple_controls`: apple_controls.c, apple_input_sdl.c, apple_user32_input.c.
- `d2rapple_audio`: apple_audio.c, sdl_audio.c, dsound_adapters.c, mixer.c.
- `d2rapple_lifecycle`: apple_lifecycle.c.
- `d2rshell`: sdl_video.c, sdl_input.c, user32_host_input.c.
- `d2rcore`: address_space.c, cpu.c, d2pal.c, dc6.c, dcc.c, dispatch.c, palette.c, pe_image.c, raster.c, user32shim.c, winshim.c.
- `d2rapple_resources`: apple_resources.c.
- `d2rapple_assets`: apple_assets.c.
- `d2rmpq`: mpq.c.

Every C source has one registered owner. `d2rapple_arena` is separately registered but outside this closure. SDL3, Threads, ZLIB and BZip2 imported dependencies are additional external requirements, not counted among the eleven internal targets. `graphs.json` retains the exact source-owner map and dependency closure; generated compile commands retain effective include paths/options.

`CMakeLists.txt:304–329` reuses the session/core/audio graph, including the single existing dsound and mixer owners. `TranslatedGame.cmake:41–60` either imports one caller-supplied archive or compiles only game shards plus game_thunks.c, targets.c and contracts.c. It does not register the host/runtime source list again. Source inspection of `tools/recomp/build_game.py:1392–1408` likewise shows the generated-source object list being archived, with runtime sources belonging to the separate proof consumer, not that archive recipe.

A second configure enabled `D2R_APPLE_GAME` with empty authored C placeholders and a text identity input under the private snapshot's build directory. It verified that game114b and its identity utility coexist with the primary-host libraries, with the same eleven-target host closure and no duplicate C owners. Nothing built or executed those placeholders. This proves configuration coexistence, not symbol contents or SDK suitability of an arbitrary imported archive. No duplicate symbol defect was identified in the registered authored graph; W71's existing Linux transitive-consumer link remains the executable-link evidence and was not repeated. No `--whole-archive`, `-all_load`, manual archive flattening, or additional runtime compilation is introduced here.

## Compiler, headers and extensions

All registered C targets use required C11 with extensions disabled, `-Wall -Wextra -Werror -fno-strict-aliasing` for GNU/Clang, and IPO disabled. The compiler-ID expression also matches AppleClang. The runtime assumes 64-bit pointers and supports `unsigned __int128`, C11 TLS/atomics and Clang/GCC builtins. Four tiny local-Clang syntax probes accepted those language features for arm64 macOS 13, arm64 iOS 16, arm64 iOS 16 simulator and x86_64 macOS 13. They have **no SDK includes and no link step**; they do not stand in for AppleClang or SDK builds.

System API inspection found existing Apple branches at the relevant seams: `winshim.c:415` excludes unavailable `pthread_condattr_setclock` and uses the matching realtime deadline; `winshim.c:4395` selects `st_mtimespec`; `winsock_adapters.c:292` sets Darwin `sin_len`. The closure uses pthreads, POSIX clocks/file I/O, poll/socket/resolver APIs and standard C/math, not Linux-only epoll/eventfd/syscall APIs. MPQ consumes zlib/bzip2 directly. File/resource sources request POSIX.1-2008 for open/lstat/pread/fstat; mmap extensions are confined to the core target's private `_DARWIN_C_SOURCE=1` definition (`CMakeLists.txt:99–103`). `MAP_NORESERVE` and madvise availability are guarded. Inspection found no newly unguarded Linux-only header/function in this closure.

A suspected missing Darwin extension definition was specifically **resolved, not reported as a blocker**. `winsock_adapters.c:2–3` requests `_POSIX_C_SOURCE=200809L` plus glibc's `_DEFAULT_SOURCE`, while `_DARWIN_C_SOURCE` does not propagate from d2rcore's PRIVATE definition. Apple hides `SO_NOSIGPIPE` in this mode. However, its POSIX.1-2008 namespace exposes `MSG_NOSIGNAL`, used by `transfer()` at lines 505–506/524; winshim's separate send path also passes that flag at lines 5255–5257. Thus missing socket-wide SO_NOSIGPIPE does not establish unprotected sends here.

The header-only preprocessor probe confirms a second reason not to add a blanket extension definition: POSIX `SO_LINGER` is the seconds option `0x1080`; Darwin extensions change `SO_LINGER` to `0x0080` (ticks), retaining seconds as `SO_LINGER_SEC`. The adapter transfers the guest seconds value directly at lines 443–444. If a future owner enables Darwin extensions on this target, both linger option cases at lines 410–411 should explicitly select `SO_LINGER_SEC` on Darwin. That is a conditional follow-up, not a required fix for the reviewed defaults.

Primary sources: Apple's [socket.h](https://github.com/apple-oss-distributions/xnu/blob/xnu-8792.61.2/bsd/sys/socket.h) and [cdefs.h](https://github.com/apple-oss-distributions/xnu/blob/xnu-8792.61.2/bsd/sys/cdefs.h). Retained SHA256 values:

```text
socket.h 5c59741a22a5759be74fffff774e4b0812d8e7a8369e3031a882e76de1dfc116
cdefs.h  51b946f19e09227fe945310b14b2d71806a9c01215b45288101ea8e4701c33ee
```

The probe removes includes from the retained socket header and supplies the namespace level derived from cdefs.h. It tests those exact preprocessor conditions, not the complete SDK header graph. An initial concern based only on hidden SO_NOSIGPIPE was withdrawn after inspecting MSG_NOSIGNAL.

## Static dependencies and SDK configurations

Apple SDL providers are constrained to an actual `SDL3::SDL3-static` STATIC_LIBRARY target, preserving SDL's transitive framework dependencies (`CMakeLists.txt:255–270`). Fetch pins SDL 3.2.14 and disables shared/framework/test/example builds; find_package requires version 3.2 and the static component. The provided path applies the same target/type check. Linux may use shared SDL and cannot prove that Apple static link.

ZLIB::ZLIB and BZip2::BZip2 are PUBLIC dependencies of d2rmpq; Threads::Threads is PUBLIC on core/lifecycle/audio. The graph is sufficient to propagate these dependencies to a CMake consumer; shipping just libd2rapple_primary_host.a is insufficient. Zlib/bzip2 need not be static: find_package accepts platform-appropriate libraries. SDK/architecture compatibility remains the package/toolchain owner's responsibility. This review's CMake probes found Linux `/lib/libz.so` and `/lib/libbz2.so`; those are not Apple dependencies. Apple math symbols resolve through the system library; explicit `m` is attached to controls/audio only on non-Apple UNIX.

Standalone Darwin-host defaults select arm64 and macOS 13 or iOS 16; a parent project/toolchain supplies its own values. CORE_ONLY returns before bundle deployment-floor checks, Objective-C platform sources, framework discovery for the app, signing/entitlements and Metal compilation. Library-only iOS therefore still requires a correctly selected device/simulator sysroot, architecture, deployment target and matching external packages. No signing or entitlement behavior is proved by these libraries. Optional FFmpeg is OFF and outside the primary-host closure; enabling it creates a separate target and SDK-specific dynamic dependency obligations described in AppleMedia.cmake. AbyssBuild.cmake's packaging path also remains outside this library-only run.

Local discovery: Linux; xcrun/xcodebuild absent from PATH; SDKROOT, DEVELOPER_DIR and OSXCROSS_ROOT unset; conventional Xcode, CommandLineTools SDK and osxcross paths absent. Bounded searches under /opt and /usr/local found no Apple SDK metadata/tools. No usable Apple SDK toolchain was found. No macOS/iOS link, device/simulator execution or deployability claim is made.

## Verification

Run from repository root; final commands exited zero:

```sh
nice -n 10 timeout 150 python3 tests/astra_wave74/apple_portability_test.py --socket-header build/w74-apple-portability/xnu-8792.61.2-socket.h > build/w74-apple-portability/verify.log 2>&1
nice -n 10 timeout 30 python3 tools/repo_guard.py tree > build/w74-apple-portability/repo-guard.log 2>&1
```

The optional header argument uses the retained public header above. Without it the test still performs all source/graph/compiler checks and explicitly omits the socket conditional probe. Per-command timeout is 45 seconds. Inputs are frozen privately; full commands/results, source hashes, file-API replies, source-owner maps and SDK discovery JSON are retained. Final run/output is recorded below.

One initial configure-only test failed because the test placed its coexistence build outside the frozen project's allowed build/priv roots. The production path guard correctly rejected it. Moving the test build under the snapshot's build directory and creating the empty priv directory fixed the fixture; no production change was needed. No authored Linux GCC/Clang execution matrix or aggregate build was rerun.

```text
RUN=build/w74-apple-portability/review-5tycov93
PASS libraries: 11 primary closure targets; unique C source ownership
PASS coexist: 11 primary closure targets; unique C source ownership
PASS 51 closure sources/build descriptions match 93c51dc
PASS game114b remains separate; no executable or app target registered
PASS Apple socket conditionals: POSIX exposes MSG_NOSIGNAL; Darwin extensions change SO_LINGER units
PASS local Clang Apple target language probes: 64-bit pointers, int128, TLS, atomics, builtin
SDK_DISCOVERY={"environment": {"SDKROOT": null, "DEVELOPER_DIR": null, "OSXCROSS_ROOT": null}, "conventional_paths": {"/Applications/Xcode.app": false, "/Library/Developer/CommandLineTools/SDKs": false, "/Library/Developer/SDKs": false, "/opt/osxcross": false, "/usr/local/osxcross": false}}
TOOLS={"clang": "/usr/bin/clang", "cmake": "/home/anders/.local/bin/cmake", "xcrun": null, "xcodebuild": null}
LIVE_DRIFT=[]
PASS source/configure review only; no Apple SDK build, game build, or execution
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Frozen input manifest SHA256: `0778537e2585f87c2be79ebca7268c3a21c982d59875e69d4ced4afbbde12f68`.

STATUS: done for source/configuration portability review; native SDK verification unavailable locally.
PROPOSALS: none required for the reviewed defaults; preserve seconds-based linger if extension policy changes.
NEXT: on an authorized Apple build host, use W71’s library-only recipe with SDK-compatible dependencies, followed by a native consumer link. Keep app launch admission separate.
