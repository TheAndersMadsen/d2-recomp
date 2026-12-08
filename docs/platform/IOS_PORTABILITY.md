# iOS ARM64 portability audit — wave 10, refreshed wave 12

Audit date: 2026-10-07 (wave 10/11 by ios-portability; wave 12 refresh by
w12-portability, same ownership). This is a source/build audit, **not an
iPhone pass**. Production fixes belong to the fleet owners. Historical wave
10/11 requests and evidence are in [the ios-portability outbox](../fleet/outbox/ios-portability.md);
wave 12 coordination is in [the w12-portability outbox](../fleet/outbox/w12-portability.md).

Wave 12 owner map for requests below (historical bullets keep their original
names): adapters → **w12-adapters**; win-ui → **w12-session**; apple-shell →
**w12-apple**; x87 → **w12-fp80**; asset-finisher → **w12-cine** (owns
`cine_ffmpeg.c` in wave 12); net-winsock and lifter are terminal in wave 12 —
their open items route to **root** (w12-fp80 owns only the fp80 API, not the
lifter; w12-build-evidence collects the reserved build-steward gate evidence).

## Reproduce

Run from the repository root:

```sh
python3 -m unittest discover -s tests/portability -v
nice -n 10 python3 tools/portability/scan.py --out build/w12-portability/scan.json
nice -n 10 python3 tools/portability/check.py
python3 tools/repo_guard.py tree
```

`check.py` uses a new `build/w12-portability/check-*` directory by default
(wave 12 owner output); `--out` accepts a new directory beneath
`build/ios-portability/` (historical artifacts) or `build/w12-portability/`.
`--stage native|apple|sanitize` narrows a rerun. Compiles are sequential and
lowered in priority. No canonical `build/game` files are written. Each run
prints and records a `FIXTURES:` line classifying optional inputs — generated
sample count, SDL3, FFmpeg and the ABI handoff JSON — so a missing input is
reported as incomplete scope instead of passing silently.
`check_fleet.py` copies current sources (including uncommitted owner changes)
into a unique private snapshot under `build/w12-portability/fleet-*`, records
SHA-256 hashes, and runs `make -j3 poc test runtime` there. It excludes
private game assets, generated game code, git metadata and other agents'
build outputs. The existing generated ABI-contract facts are copied if
present, avoiding otherwise skipped handoff checks; their presence is now
recorded in the snapshot's `result.json` under `fixtures`. It limits the
private Make session to 600 seconds and terminates only that session on
timeout. In wave 12 the fleet Make gate itself is build-steward's reserved
background verification collected by w12-build-evidence; rerunning it here
would duplicate that work.

The scanner covers runtime, host, Apple C/headers/Objective-C, lifter templates
and three evenly spaced generated C units. It strips comments and reports
locations/rules, never copies source excerpts into its JSON. It is heuristic:
preprocessor branches, string literals, declarations and test code can produce
review hits. No hits does not prove absence of a bug. `--fail-high` deliberately
fails even for high-risk hits in development-only code.

The native build uses C11, clang `-Wshorten-64-to-32 -Wcast-align -Wconversion
-Wsign-conversion -Wpointer-to-int-cast -Wint-to-pointer-cast`, and `-fstack-usage`.
Warnings remain visible and do not fail the whole audit; compile/test failures
do. Nonzero status also reports source edits/additions during a run, so a
concurrent fleet edit cannot silently become a clean snapshot claim.

Apple syntax checks use `--target=arm64-apple-ios16 -ffreestanding -nostdinc`
and clang's builtin type headers plus the deliberately small declarations in
`tools/portability/freestanding/`. **Those declarations are not an SDK.** They
check the CPU/fp80 sources, all public runtime headers and the generated sample,
not Darwin API availability, libc/pthread layouts, linking, signing or UIKit.
Never add this include directory to a production build. `apple_abi.c` asserts
64-bit host pointers, 32-bit guest addresses, little endian, `__int128`, and
Apple's binary64 `long double`.

## Checklist and requests

Statuses below distinguish confirmed defects, reviewed source behavior and
unverified device gates. File lines refer to the audit baseline; owner edits
may shift them. All open items have owner requests in the outbox.

- **IOS-01 — PASS in tested arena path; OPEN P2 fallback identity.**
  `address_space.c` stores a host base pointer and adds guest offsets; high host
  addresses are supported. ASan/UBSan observed a host pointer above 4 GiB.
  `winshim.c:209` truncates the fallback host TEB pointer into `self`, and
  `:314/:2283` truncate `pthread_self()` for IDs. Managed guest threads already
  use arena TEB addresses and allocated IDs. Request to **adapters**: stable
  nonzero IDs for host threads and an explicit non-guest fallback TEB contract.
  TLS `void *` conversions at `:284/:293` carry guest dwords; document that
  contract rather than treating them as arbitrary native pointers. Explicit
  casts escape the compiler's implicit-narrowing warning.

- **IOS-02 — OPEN P1 device VA gate.**
  `address_space.c:100` requests a contiguous 4 GiB anonymous PROT_NONE mapping
  at any host address. No MAP_FIXED, low-address request, or MAP_32BIT was found.
  `d2r_mem_reserve()` returns NULL on reservation failure; only the legacy
  `d2r_mem_create(size)` has a calloc fallback. A 4 GiB reservation is virtual
  space, not 4 GiB resident allocation. **apple-shell** must test reservation,
  sparse commits, errno, page size and peak resident use on a signed device.
  Evaluate [Extended Virtual Addressing](https://developer.apple.com/documentation/bundleresources/entitlements/com.apple.developer.kernel.extended-virtual-addressing)
  for virtual space separately from [Increased Memory Limit](https://developer.apple.com/documentation/bundleresources/entitlements/com.apple.developer.kernel.increased-memory-limit).
  Neither is declared universally necessary or sufficient by this audit.
  The **orchestrator** must assign the unowned arena file if a different backend
  is needed. Do not substitute a huge resident calloc as an iOS solution.
  Re-audit verified apple_arena.c/checks/arena_check.c and the default-OFF
  D2R_IOS_EXTENDED_VA signing option; the diagnostic passed on Linux with
  `reserve=4 GiB page=16384 commit=ok release=ok errno=0`. Device proof is open.

- **IOS-03 — PASS on actual 16 KiB host pages.**
  The arena queries `_SC_PAGESIZE`, tracks 4 KiB guest permissions inside each
  host page, unions host protections, and retains live neighbors on unmap.
  `tests/portability/arena_test.c` checks cross-host-page unaligned access,
  read-only guest neighbors, unmap/remap zeroing, the byte at UINT32_MAX, and
  rejected wraparound. Native host page size was 16384. Guest 4096 constants
  are intentional Windows granularity, not evidence of a host-page bug.

- **IOS-04 — OPEN P1 native stack policy.**
  `winshim.c:2070` creates guest threads with NULL pthread attributes; the guest
  stack_size parameter sizes arena memory only. `host_main.c:315` creates the
  demo/future game worker with SDL_CreateThread and no explicit native budget.
  Apple documents a [512 KiB secondary-thread default](https://developer.apple.com/library/archive/documentation/Cocoa/Conceptual/Multithreading/CreatingThreads/CreatingThreads.html).
  **adapters/win-ui** must set a measured native budget and handle setup errors.
  Initial clang -O1 sampled generated functions peaked at 288 bytes per static
  frame; this is **not** a recursion-depth or total-stack bound. Initial host
  maximum was 16,592 bytes in cine_next. Measure high-water usage across game
  callbacks, SEH, native shims and recursive generated calls before release.

- **IOS-05 — PASS for inspected production no-JIT paths.**
  `address_space.c:218-230` translates only guest read/write to host mprotect;
  D2R_PROT_EXEC remains metadata. Generated samples are C functions using
  accessors/native calls. Scanner found no host PROT_EXEC, MAP_JIT, dlopen or
  process launcher in the inspected production runtime/shell. `system()` in
  `pe_image_test.c:534` is a development fixture generator, not a shipping path.
  This source review does not certify transitive SDL/FFmpeg dependencies or
  the final linked app; inspect the signed Mach-O dependency list too.

- **IOS-06 — REVIEWED signals; keep development probe separate.**
  `boot_probe.c:907-920` installs sigaltstack/sigaction and ignores SIGPIPE for
  crash reporting. It is a development executable, absent from Apple shell
  CMake sources. Do not import its fatal-signal/exit behavior into the app as a
  substitute for guest SEH. No production signal handler was required by the
  arena tests. Re-audit the seh owner's integration when it lands.

- **IOS-07 — OPEN P1 renderer thread ownership.**
  The desktop `host_main.c` worker initializes its renderer at :131 and presents
  at :216. SDL requires [CreateRenderer](https://wiki.libsdl.org/SDL3/SDL_CreateRenderer)
  and [RenderPresent](https://wiki.libsdl.org/SDL3/SDL_RenderPresent) on the main
  thread. **win-ui** must marshal renderer/texture work, not just event pumping,
  to that thread. The current Apple display shell already renders from its
  main callbacks; it does not currently run translated Game.exe.

- **IOS-08 — PASS source delivery pattern; OPEN game integration.**
  `app_main.c` uses SDL_MAIN_USE_CALLBACKS and pauses presentation through
  SDL_AppEvent lifecycle notifications. [SDL's iOS documentation](https://wiki.libsdl.org/SDL3/README-ios)
  says main callbacks receive these promptly without a separate event filter.
  A polling host must instead use the documented prompt callback path; adding
  an event watch to the existing callback shell is not itself a fix. Actual
  background/foreground, save completion, audio interruption, termination and
  controller disconnect still need signed-device game tests.

- **IOS-09 — Local Network keys added; OPEN P1 container/game integration.**
  `winshim.c` has component-wise case-insensitive lookup under an explicitly
  configured root. Its unset-root path is development passthrough. Bind install,
  save and temporary directories inside the app container; never infer them
  from process CWD or a development checkout. **apple-shell** owns Files import,
  document access scope and Local Network purpose keys. Re-audit confirmed
  NSLocalNetworkUsageDescription added to both Apple plists. File Sharing keys alone
  do not connect imports to the game or authorize local networking. New
  apple_assets/controls/lifecycle sources appeared during this audit and are
  included in the second native compile inventory.

- **IOS-10 — OPEN P2 file-sharing semantics.**
  `winshim.c:3125` discards CreateFile share_mode. Case folding is implemented;
  Windows handle-sharing/save-file exclusion is a separate contract.
  **adapters** should test same-process exclusion and specify any cross-process
  POSIX-lock policy. No iOS cross-process save-lock success is claimed.

- **IOS-11 — FIXED and independently verified.**
  `cine_ffmpeg.c:506/510` converts a public byte source to uint32_t* and reads it.
  `cine_alignment_test.c` passes a valid unaligned one-pixel byte buffer; UBSan
  reported a misaligned uint32_t load. **asset-finisher** changed the load to
  memcpy from a byte row; audit-02 independently compiled and passed that
  ASan/UBSan regression. The test stays in the checker to catch recurrence. Arena/CPU scalar accessors already use memcpy.
  The separate mpq.c:1284 alignment warning is a malloc-backed buffer with
  sufficient alignment, not the same defect. Strict-aliasing violations are
  not comprehensively detected by UBSan; warnings/source review remain needed.

- **IOS-12 — PASS integer fp80 portability; OPEN P1 generated arithmetic.**
  No production host-long-double implementation was found. fp80.c uses integer
  bits and preserves extended storage on Apple; sanitizer suites passed 419
  and 511 checks. Apple [defines long double as binary64](https://developer.apple.com/documentation/xcode/writing-arm64-code-for-apple-platforms).
  The lifter still converts 10-byte operands through double at :1721/:1733.
  PC53 rounds a significand but retains x87's extended exponent range; host
  double is not an exact replacement for all PC53 operations. **lifter/x87**
  must integrate integer fp80 arithmetic and justify each proposed fast path.
  The current SDK-free syntax pass establishes compilation, not x87 fidelity.

- **IOS-13 — REVIEWED Linux APIs; OPEN P1 socket integration contract.**
  pthread_condattr_setclock in winshim is excluded under __APPLE__; corresponding
  realtime deadlines are used there. No production epoll/eventfd, /proc access
  or pthread_setname_np use was found in the initial inventory. New overlapped
  I/O code uses portable poll and MSG_DONTWAIT; its missing-MSG_NOSIGNAL fallback
  is zero and delegates suppression to the socket lane. **net-winsock** now
  sets/checks SO_NOSIGPIPE in prepare_fd; both socket and accept reach it via
  adopt (verified by source read after audit-02). Peer-close tests through
  direct and overlapped APIs still require an Apple environment. A Linux MSG_NOSIGNAL
  test cannot establish that Apple behavior.

- **IOS-14 — OPEN P2/P3 conversion cleanup.**
  Initial native+Apple compilation reported 40 warnings: 33 sign conversions,
  two alignment casts, two integer-to-double, two 64-to-32 and one other integer
  narrowing. Host SDL_GetTicks narrowing and mouse-button narrowing are routed
  to **win-ui**; cinema dimension/timestamp warnings to **asset-finisher**;
  adapter warnings to **adapters**; unowned arena/dcc/mpq diagnostics to the
  **orchestrator**. fp80.c:127 sign conversion is for **x87**. Logs preserve every
  file/line. These counts are diagnostics, not 40 confirmed defects.

- **IOS-15 — OPEN signed-app size/link gate.**
  At measurement time the canonical Linux static archive was 51,315,302 bytes;
  generated C totaled 410,245,254 bytes. Those are not iOS installed size or RSS.
  Measure the Apple linked Mach-O, dead stripping, relocations, executable
  segments, startup time and resident memory on hardware. Compiler .su files
  cover only sampled generated units and do not establish whole-game limits.

## Verified baseline and limits

Initial run: `build/ios-portability/audit-01/results.json` recorded 70 commands,
0 failures, but two concurrent source changes (apple_assets.c and winshim.c),
so the overall exit was 1. The later cine alignment test was not yet part of
that initial run and failed separately; no all-green sanitizer claim includes
that failure. All source digests and generated diagnostics remain in build/.

Initial sanitizer output:

```text
arena: host_page=16384 high_host_pointer=1
arena: PASS unaligned, 16K-neighbor-compatible protections, top guest byte, fp80 storage
runtime cpu: PASS
fp80: PASS (419 checks, 0 failed)
fp80_glm: PASS (511 checks, 0 failed)
winshim_layout_test: 196 checks (7 pinned known deviations), 0 failures, 0 traps
host_input_test: 5304 checks, 0 failures
```

`python3 -m unittest discover -s tests/portability -v`: 7 scanner tests, OK.
`python3 tools/repo_guard.py tree`: clean, 0 violations. New files are authored
code/tests/docs; no Blizzard source or bytes were placed in tracked paths.

Tool environment: clang 22.1.8, aarch64 Linux, SDL 3.4.16, 16384-byte pages.
The Apple CMake fetch pins SDL 3.2.14, so Linux installed-SDL results do not prove
that dependency's Apple build. `command -v xcrun` found no SDK tool. T3
`device_list` returned “Device support is off.” Device/signing/entitlement and
multiplayer-on-iPhone checks remain blocked on an enabled Apple environment.

## Re-audit results and fleet blocker

`audit-02` completed 76 commands with 0 failures, including the newly added
cinema alignment regression and new Apple assets/controls/lifecycle units.
It returned 1 for concurrent changes to kernel32_files_adapters.c,
kernel32_sync_adapters.c, pcodelift.py, and newly appearing winsock source/header.
Its warning inventory totals 44: 33 sign conversions, one reviewed malloc-backed
alignment cast, six integer-to-float, two 64-to-32, one other narrowing, and one
large stack frame. `apple_assets.c:94` uses 66,096 bytes for asset import at -O1
(including a 64 KiB copy buffer); apple-shell has a stack-budget review request.
This is not a demonstrated stack overflow.

The isolated `make -j3 poc test runtime` in
`build/ios-portability/fleet-p0tk94dd` failed: winshim_test.c:2320 BIG != 0,
then :2324 overlapped_start and :2326/:2327 completion assertions. The test
subsequently hung waiting for its drainer. After verifying its /proc executable
resolved into that snapshot, only that child was sent SIGTERM; Make exited 2.
Build-steward independently reported the same regression and adapters owns the
fix. The fleet gate is **not green**; focused portability tests do not override
it. The isolated snapshot also reports three missing generated-contract fixture
skips, so even without the hang it is not full generated-handoff coverage.

Build-steward wired `test-portability` and `portability-audit` into Make; their
presence was verified by source read. Apple-shell acknowledged the device arena
diagnostic and optional Extended VA signing plan; implementation/device results
remain separate from that acknowledgment.

`audit-03` reran current native C/headers with `--samples 0`: **75 commands,
0 failed, 0 source files changed**, exit 0. This includes 54 native objects,
four Apple ABI/header/CPU/fp80 syntax checks, seven sanitizer test executables
(including repaired cine alignment), and the gcc arena test. The three generated
units were compiled/syntax-checked in audit-01/02 and receive a separate final
Apple rerun; they were deliberately excluded from audit-03's native rebuild.
Audit-03 records 48 warnings, including new Winsock/timeval/resolver alignment
and Apple input dimension conversions. Owner requests include all new locations.
No host-pointer truncation is inferred solely from these numeric warnings.

The new arena diagnostic was independently linked with clang C11 -Wall -Wextra
-Werror and run: `Arena check: reserve=4 GiB page=16384 commit=ok release=ok errno=0`.
`scan-final.json` records 140 source files and 207 heuristic review hits.

Final generated-sample Apple syntax check (`--stage apple`, normal three-sample
selection) completed **8 commands, 0 failed, 0 source files changed**, exit 0,
in `build/ios-portability/apple-final`. game_000.c, game_033.c and game_067.c
passed along with CPU, fp80 and all runtime headers. One fp80 sign-conversion
warning remains reported; this is not a warning-free claim.

The second isolated fleet snapshot `build/ios-portability/fleet-obp4i6oz` includes
the existing ABI handoff metadata, avoiding the three missing-fixture skips.
The repaired IOCP test now prints `runtime winshim: PASS`. The full gate still
fails on newer sync-table contract fixtures: kernel32_sync_test.c:362-368 expects
27 entries, continues indexing its expected array after its bounds assertion,
and then segfaults; files_adapter_test.c:278 fails its old count. Exact failures
are in make.log:271-297. Adapters/build-steward have the new request. These are
fleet-owned test failures, not failures of the portability checker, but they
prevent claiming the required full Make gate is green.

Final fleet rerun completed with exit 2 (not a timeout). The scanner/tooling
work is ready for review; the owner requests and unavailable Apple environment
are the remaining gates. The exact READY TO COMMIT list and reviewer commands
are in [ios-portability status](../fleet/status/ios-portability.md).

## Wave 12 refresh (w12-portability)

The same ownership (tools/portability/**, tests/portability/**, this document)
was resumed in wave 12 as w12-portability. This refresh reruns the existing
bounded checks on the current frozen tree, corrects stale output paths
(`build/w12-portability/` is now the default owner directory; historical
`build/ios-portability/` remains accepted), and classifies optional fixtures
explicitly. No production file outside this ownership was edited, and the
reserved build-steward fleet gate was not duplicated.

Refresh commands and results (all outputs under `build/w12-portability/`):

- `python3 -m unittest discover -s tests/portability -v` → **Ran 12 tests, OK**
  (7 scanner regressions plus 5 new fixture-classification/output-path tests).
- `nice -n 10 python3 tools/portability/check.py --out build/w12-portability/refresh-01`
  → `FIXTURES: generated-samples:68 sdl3:ok ffmpeg:ok abi_handoff:ok`,
  **`RESULT: 86 commands, 0 failed, 0 source files changed`**, exit 0.
  Command growth from 76 reflects the newly landed owned-by-others units
  (crt_native, seh, game_session, sdl_audio, apple_user32_input): all compile
  warning-free. 62 native objects, 7 Apple syntax checks (CPU, fp80, all
  runtime headers, generated game_000/033/067), 7 sanitizer build+run pairs,
  and the gcc arena build+run all passed.
- `nice -n 10 python3 tools/portability/scan.py --out build/w12-portability/scan-w12.json`
  → `scan: 156 files, 217 review hits` (140 files, 207 hits at wave 11).
- `python3 tools/repo_guard.py tree` → clean, 0 violations.

Refreshed sanitizer baselines (unchanged): arena on real 16384-byte pages with
`high_host_pointer=1`; cpu PASS; fp80 419 checks/0 failed; fp80 policy 511/0;
winshim layout 196 checks/0 failures (7 pinned deviations); host input 5304/0;
cine unaligned byte-source regression PASS under ASan/UBSan; gcc arena PASS.

Tree drift versus the wave 11 frozen scan (`build/ios-portability/scan-final.json`):
16 added files (the new units above plus Apple checks), 0 removed, 24 files
with changed bytes (user32/winshim/winsock/mixer/fp80/cpu owner edits and the
wave 11 fixture/warning fixes). No new `fixed-address`, `executable-memory`,
`process-launch` or `linux-api` hits; rule deltas are +5 sdl-lifecycle,
+3 filesystem, +2 native-thread-stack, all in the new owner files. The 68
sampled units are the numbered `game_[0-9]*.c` translations; `game_thunks.c`
is not a numbered unit and was never sampled.

Warning inventory fell from 48 to **39** (33 sign-conversion, 2
implicit-int-float, 2 shorten-64-to-32, 1 implicit-int-conversion, 1 reviewed
malloc-backed cast-align in mpq.c). winsock, user32shim, kernel32_files and
all new Apple input/asset units are now warning-free; the remaining warnings
sit exactly where the wave 10/11 requests routed them: winshim(6),
import_gap_adapters(7), kernel32_text_adapters(1) → w12-adapters;
host_main(4), sdl_input(3), sdl_video(1), user32_host_input(1) → w12-session;
cine_ffmpeg(5) → w12-cine; fp80.c(1, also apple-fp80) → w12-fp80;
address_space(3), dcc(5), mpq(1) → root (unowned). Logs preserve every
file/line under `build/w12-portability/refresh-01/`.

Limits unchanged: this is Linux clang 22.1.8/gcc 16.1.1 on aarch64 with
installed SDL 3/FFmpeg and generated samples, plus SDK-free Apple syntax
checks (`xcrun` still absent, device support off). The fleet Make gate was not
rerun here; its wave 12 evidence belongs to build-steward/w12-build-evidence.
No SDK, signing, device, gameplay, network or determinism claim is made or
implied by this refresh.
