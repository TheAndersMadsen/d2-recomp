# BOOT.md — Game.exe 1.14b: process entry → first main-menu frame

Status: **draft v1, binding for the boot bring-up wave** (agent
`boot-architect`, 2026-10-07). Facts only: addresses, names, offsets, API
lists. No Blizzard code. Machine-readable twin: `metadata/boot/boot_path.toml`
(ordered stages) + `metadata/boot/required_imports.txt` (generated). Tool:
`tools/recomp/boot_trace.py`. All VAs are 1.14b `PC/Game.exe`
(ImageBase 0x400000, entry 0x6854F2; LOADER.md §2).

Confidence tags: **[V]** verified this session in Ghidra (decompile or
disassembly read by me), **[T]** derived by `boot_trace.py` over the P-code
export (declared static slice, including explicit callback roots), **[I]** inferred from strings /
call shape / outside knowledge.

---

## 0. How this was produced (and how to reproduce it)

The original unseeded export (10,445 functions) missed
functions that are only ever reached through pointers: **63 of the 65 C++
static constructors, the D2Win window procedure, the launcher frame
callbacks, the service main…** The relocation-driven seeding pass recovered
those entries. The canonical `build/ghidra/game114b_*` paths now reference
the validated seeded generation: 13,226 non-thunk functions, 3,582,720 ops,
and zero PCODEFAIL records. The promotion manifest and original exports
remain under ignored `build/ghidra/`. To create a fresh generation, use
the tracked `tools/ghidra/seed_functions.py` workflow in
[PIPELINE.md](PIPELINE.md); it requires fresh output paths and validation
before publication. Reproduce the current startup analysis with:

```sh
BOOT_TRACE=tools/recomp/boot_trace.py
python3 "$BOOT_TRACE" index build/ghidra/game114b_meta.json build/ghidra/game114b_pcode.jsonl
python3 "$BOOT_TRACE" codeptrs --code build/ghidra/game114b_meta.json priv/game/1.14b/PC/Game.exe \
    -o build/boot/remaining_after_seed.json   # 72 left: CRT asm labels (SEH
                                              # scope-table filters, memcpy tails)
python3 "$BOOT_TRACE" check build/boot/index.json metadata/boot/boot_path.toml
python3 "$BOOT_TRACE" slice build/boot/index.json metadata/boot/boot_path.toml \
    --imports-out metadata/boot/required_imports.txt --callind \
    --pcode build/ghidra/game114b_pcode.jsonl
```

The lifter and dispatcher use the seeded canonical generation and need
the recovered constructors and callbacks; the stock dispatcher can otherwise
trap on a missing static initializer. Relocation-driven seeding improves
coverage but does not prove that every callable target is recovered. Relative
branches, computed targets, interior assembly entry points and code without
relocation records can still require recovery. The 72 residual labels need
runtime verification before treating the dispatch table as complete.
The checker also reports the unrecovered non-jump thunk at `0x00690BFD`
and its three reached callers. Its metadata name is not treated as proof
that it can be replaced with a jump to another function.

Index fixes in `boot_trace.py` (all regression-relevant for anyone reusing
it): per-op def snapshots (Ghidra reuses `unique` temporaries across
instructions), bounded COPY chains, per-section data scan (a single
[.rdata,.data] span once skipped 0x706000–0x709000), **Ghidra thunk
resolution** (calls to `jmp [iat]` / `jmp rel32` thunk stubs were dropped —
DDRAW/DSOUND/WS2_32/IMM32/VERSION looked unused before this), and
**unresolved BRANCHIND = indirect tail call** (`mov eax,[G]; jmp [eax+N]` —
133 sites, 11 of them D2Gfx wrappers).

## 1. CRT startup map

**Flavor [V]:** Visual Studio 2005 (MSVC 8.0) static multithreaded CRT
(libcmt), identified by Ghidra Function-ID ("Library: Visual Studio 2005
Release") on `___tmainCRTStartup`, `__cinit`, `__initterm_e`,
`check_managed_app`; SEH4 (`__SEH_prolog4` 0x68BF2C, `__except_handler4`
0x687E00), /GS (`__security_check_cookie` 0x684A4A, cookie at 0x745738,
516 call sites), C++ EH (`___CxxFrameHandler3` 0x68797E), RTC stub.

**Entry 0x6854F2 [V]:** `__security_init_cookie` (0x68E662) then
`__tmainCRTStartup` (0x685312), which in order:

| # | step | VA | Win32 used |
|---|---|---|---|
| 1 | `GetStartupInfoA` (SEH4 frame) | — | GetStartupInfoA |
| 2 | OSVERSIONINFO via process heap → `_osplatform/_winver/_winmajor/_winminor` (0x9656B4..0x9656C4) | — | GetProcessHeap, HeapAlloc, GetVersionExA, HeapFree |
| 3 | `check_managed_app` (0x6852D1) — returns 0 here | — | — |
| 4 | `__heap_init` (0x68E58E) — CRT heap = HeapCreate | 0x68E58E | HeapCreate |
| 5 | `__mtinit` (0x68B59B) — FLS via GetProcAddress(KERNEL32, "FlsAlloc"/…); NULL ⇒ TLS fallback | 0x68B59B | GetModuleHandleA, GetProcAddress, TlsAlloc/Get/Set |
| 6 | `__RTC_Initialize` (0x68BD7D) | — | — |
| 7 | `__ioinit` (0x68E2A7) | — | GetStartupInfoA, GetStdHandle, GetFileType, SetHandleCount |
| 8 | `GetCommandLineA` → 0x983428; `__crtGetEnvironmentStringsA` → 0x9656F8 | — | GetCommandLineA, GetEnvironmentStrings(W) |
| 9 | `__setargv`, `__setenvp` | — | GetModuleFileNameA |
| 10 | `__cinit(1)` (0x684C97): `_fpmath` if present; **__xi** 0x6CD680..0x6CD69C (7 slots, 6 used: 0x685FF7, 0x68CE80, 0x6921E6 `__initmbctable`, 0x693521, 0x69B723, 0x68DDD1) via `_initterm_e`; `atexit(0x68BDA1)`; **__xc** 0x6CD574..0x6CD67C (66 slots, 65 used: 0x6CBA50…0x6CC3A0, the compiler-emitted dynamic-initializer stubs, one is a thunk → 0x417660); TLS-callback hook at 0x98343C | 0x684C97 | (see stage `crt_static_init`) |
| 11 | `__wincmdln`; nShowCmd = STARTF_USESHOWWINDOW ? wShowWindow : SW_SHOWDEFAULT(10) | — | — |
| 12 | **WinMain = 0x402040** (hInstance=0x400000, 0, lpCmdLine, nShowCmd) | 0x402040 | — |
| 13 | `exit(ret)` (0x684E0B → 0x684D29) or `_cexit` | — | ExitProcess, (CorExitProcess via mscoree probe) |

Static initializers are not trivial **[T]**: the __xc set reaches 255
functions and 17 new imports (registry reads, `FindFirstFileA`,
`GetSystemInfo`, `MessageBoxA`, `LoadStringA`, …) — they construct D2's
global C++ objects. They must run, in order, before WinMain.

**SEH / exceptions:**

* Frame registration: 67 functions touch `FS_OFFSET` directly (12 in the
  boot slice, plus 30 boot-slice callers of `__SEH_prolog4`). Ghidra models
  `fs:[x]` as `LOAD [FS_OFFSET + x]` with **FS_OFFSET = register offset
  0x110 (4 bytes)**. The committed lifter has no FS handling and `teb.h`
  mode 1 ("lifter rewrite") is not implemented, so an FS_OFFSET of 0 makes
  every SEH prolog load from linear 0x0 and trap on the NULL guard. **Fix (no
  lifter change):** `teb.h` mode 2 — arena TEB at 0x7FFDE000 (LOADER §2) and
  `c->reg[0x110] = TEB` for each thread's `d2r_cpu`; chain pushes/pops are
  then ordinary arena stores. *In flight (uncommitted, another agent):*
  `cpu.h` now names `D2R_REG_FS_OFFSET 0x110` and `dispatch.h`
  `d2r_thread_setup_main` sets it — this section is the requirement it must
  meet.
* `__SEH_prolog4`/`__SEH_epilog4`, `__EH_prolog3*`, `__alloca_probe(_16)`
  rewrite the caller's frame and `ret` through a re-pushed return address.
  Under LIFTER §1 (literal ESP ops, native call/return) that is
  semantics-preserving **[I — needs a lifter test, task B3]**.
* Exceptions are effectively unused: `__CxxThrowException@8` has 3 refs;
  `RaiseException` is reached only from Fog's fatal-error paths
  (pool corruption 0x4054B0). Policy: `RaiseException` and every guest
  `__except` dispatch = **log + trap** (fatal). No unwinding support needed
  for the boot path.

**Recommendation — lift the CRT, don't replace it [high confidence].**

1. It is ordinary code in `.text`; its import surface is already ~90 % in
   `winshim` (SHIMS §7 was built for exactly this list).
2. A native CRT would have to re-implement ~150 routines against *guest*
   memory (malloc must hand out arena addresses, `sprintf` reads guest
   varargs off the emulated stack, `_strtok` keeps guest-side state, the
   CRT heap must be the same heap `free()` later sees). That is a second
   reimplementation project with subtle divergences; lifting is free.
3. The global-constructor order, `atexit` table and `_osver` globals that
   game code reads stay bit-identical.
4. Native overrides **by address, later, for speed only**: `memcpy`,
   `memset`, `memmove`, `strlen`, `strcmp`, `_stricmp`/`_strnicmp`, `_ftol`,
   `_allmul/_alldiv/_aulldiv/_aullshr` (pure, arena-safe via
   `d2r_mem_host_ptr`). Profile first.
5. Steer the CRT off SSE2: all 73 SSE-128 ops in the boot slice are CRT SSE2
   fast paths (`fastzero_I` 0x68CD9A, 0x68E6F6, 0x69A83E) gated by
   `__get_sse2_info` (0x69B6C3, CPUID). A CPUID profile without SSE2
   (§6) removes them without touching the lifter.

## 2. WinMain → engine init (bring-up config `-w -ns`)

DLL-era names in brackets are the module each stage was in before 1.14
merged them (source-file strings like `.\Src\AsyncData.cpp`,
`Fog\Src\ErrorManager.cpp` confirm the ownership).

| # | stage | VA | what it does | key APIs |
|---|---|---|---|---|
| 2 | WinMain [Game] **[V]** | 0x402040 | saves hInstance→0x748038, nCmdShow→0x74803C; if not a service: `0x401B80`, then `0x401E40(…,"d2server",…)` | — |
| 3 | service check **[V]** | 0x401FB0 | if NT and service `DIABLO2SRV` exists → `StartServiceCtrlDispatcherA` (service main 0x401F50) | GetVersion, OpenSCManagerA, OpenServiceA, CloseServiceHandle |
| 4 | process DACL **[V]** | 0x401B80 | `LoadLibraryA("advapi32.dll")` + GetProcAddress ×4; deny-ACE on own process | dynamic ADVAPI32 |
| 5 | D2 main [Game, Main.cpp] **[V]** | 0x401E40 | `sprintf("v%d.%02d",1,14)`; `0x40B060`; Fog init `0x404510("v1.14",1)`; `OpenEventA("DIABLO_II_OK")`+SetEvent (tells the launcher it started); `0x4018F0`; `0x401A20`; modstate=4; `0x401CD0`; `0x401560`; `0x401630` | OpenEventA, SetEvent, CloseHandle |
| 6 | version/paths [Fog] **[I]** | 0x40B060 | version string + user folder (`SHGetFolderPathA`, CreateDirectoryA) | SHELL32 |
| 7 | **Fog init** [Fog] **[V]** | 0x404510 | stores "Diablo II"; once: OS check, 2 CS, `TraceUnfreedMemory` reg read, "Global Pool System" (0x4054B0, 0x40000/0x8000), `SetUnhandledExceptionFilter(0x403EC0)`, perf timer 0x40CC20, bit-table self-check, system info 0x403150, **log thread** 0x40BFE0, optional sysinfo log 0x402E40, `atexit(0x4032B0)`, **crash helper** 0x409120 (dbghelp/imagehlp load, stack-walk thread) | CreateThread, QueryPerformanceFrequency, GetSystemInfo, GlobalMemoryStatus |
| 8 | cmdline registry [Game] **[V]** | 0x4018F0 | `Diablo II\UseCmdLine/CmdLine/SvcCmdLine` | RegQuery/SetValueExA via Fog 0x410830/0x410770/0x410980/0x4109F0 |
| 9 | registry/install [Game] **[V]** | 0x401A20 | migrates HKLM `…\Diablo II Beta` → `…\Diablo II`; `InstallPath` (0x402500) ; SetCurrentDirectoryA when service | RegOpenKeyA, RegCreateKeyA, RegEnumValueA, RegDeleteKeyA |
| 10 | modstate parse **[V]** | 0x401CD0 | strtok cmdline on "-": modstate0/client/server/multiplayer/launcher/expand (names at 0x7074B0); default **4 = launcher** | — |
| 11 | config [Game] **[V]** | 0x401560 | memset 0x3C9-byte config; D2.ini via option table 0x706000 (57 × 0x5C: section, key, switch, type, offset, default; §2.1); ignore list 0x6107A0 (`.\Chat\Ignorelist.cpp`); cmdline switches 0x401480 | GetPrivateProfileIntA/StringA |
| 12 | run [Game] **[V]** | 0x401630 | below | — |
| 13 | Storm/Fog setup **[I]** | 0x4021E0 | allocator + file options (0x411D60…0x417730) | CS |
| 14 | async data [Fog] **[V]** | 0x405AE0 | 256 manual-reset events (`.\Src\AsyncData.cpp`); 0x4068D0 | CreateEventA |
| 15 | **MPQ load** [D2Win/Storm] **[V]** | 0x4F8160, 0x4F8490 | archives via 0x515407 (`.\SRC\Archive.cpp`): d2data, d2sfx, d2speech, d2delta, d2kfixup, patch_d2, d2exp (0x4F8160); d2char, d2music, d2Xmusic, d2Xtalk, d2Xvideo (0x4F8490). Which three are mandatory: globals 0x7CD6A4/0x7CD690/0x7CD6AC (+0x7CD6BC with expansion) — name↔global mapping **[I]** | CreateFileA, ReadFile, SetFilePointer, GetFileSize, GetDriveTypeA, GetVolumeInformationA, GetLogicalDriveStringsA |
| 16 | **D2Gfx init** [D2Win→D2Gfx] **[V]** | 0x4F7BA0 → 0x4F2870 | RegisterClassA (WndProc **0x4F70E0**, icon 0x66/0x67), `driver = [0x72C0D0 + 4·mode]` → **0x7C0D48**; slot 12, slot 0, (mode<4: 0x72C09C=0), slot 1 (retry 0/1); errors "Unsupported video mode - %d" | RegisterClassA, LoadImageA, LoadCursorA, GetStockObject |
| 17 | GDI driver [D2Gfx] **[V]** | table 0x747E00 | 54 driver slots declared as roots; top-down indexed DIB, palette upload and window presentation (§3.1) | GDI32 |
| 18 | window [D2Win/D2Gfx] **[V]** | 0x4F65A0 → 0x4F2BB0 | FindWindowA, AdjustWindowRectEx, ChangeDisplaySettingsA (fullscreen), CreateWindowExA, ShowWindow, UpdateWindow, SetFocus, GdiSetBatchLimit, **slot 3** (driver create-window: hwnd in ECX, resolution in EDX) | USER32 |
| 19 | gfx options **[V]** | 0x4F2780/0x4F2A90/0x4F27D0/0x4F2800/0x4F2810 | perspective, -lq, gamma (slot 22), vsync, fixed aspect (`Fixed Aspect Ratio` reg) | — |
| — | keyhook **[V]** | in 0x401630 | `LoadLibraryA("Keyhook.dll")` + `InstallKeyboardHook` if 0x748028 | dynamic (return NULL) |
| 20 | D2Sound init **[V]** | 0x5126E0 | **skipped by `-ns`** (config +0x21C). DirectSoundEnumerateA (DSOUND!2, cb 0x511BA0), 0x512250: DirectSoundCreate (DSOUND!1) → IDirectSound @0x8798A8, primary buffer @0x879888, EAX via IKsPropertySet @0x879818 | DSOUND, VERSION (EMU10K1/CRLDS3D driver checks) |
| 21 | modstate dispatch **[V]** | 0x401590 | table 0x70747C: state·8 → (get_iface, release). 1 client (0x4468C0/0x4468E0 → iface 0x70EB80, run 0x4468F0), 2 server (null → error 0x12D/0x12E), 3 multiplayer (0x438180/0x438190 → 0x70CBF0, run 0x43D6D0), **4 launcher (0x429D80/0x429D90 → iface 0x7089E8, run 0x430FC0)**, 5 expand = client | — |
| 22 | **launcher run** [D2Launch] **[V]** | 0x430FC0 | config ptr→0x77165C; D2Win UI init 0x4F6660; expansion→0x523390 (D2Lang; fatal 0x125A if it fails); 0x429EC0; 0x4F67E0; sfx preload 0x512F40/0x512FA0 (13 cursor wavs, +4 with the expansion); branch on config +0x35A (2/4: Battle.net paths via comint+0x68; 3: 0x42B710) else `0x436D40` comint, then +0x359 skiptobnet / **+0x35B intro-played**; `0x4F6800(0x42C0B0)`, **`0x4F7C10(0x42C2B0)` main loop**; teardown 0x42AB90/0x42A670/0x522710/0x4F7BD0 | Sleep, PeekMessageA… |
| 23 | D2Win UI init **[I]** | 0x4F6660 | act palettes (`%s\palette\act%d\%s`), UI fonts, colour tables (invgrey…), cursors (Pentspin) | — |
| 24 | string tables [D2Lang] **[V]** | 0x523390 | `data\local\lng\%s\string.tbl`, `expansionstring.tbl`, `patchstring.tbl`, `data\local\font\%s\default.map` | — |
| 26 | comint **[I]** | 0x436D40 | 0x516950 → stored at config+0x221 and 0x772C78, calls its slot 0 | — |
| 27 | intro **[V]** | 0x430830 | if D2Gfx **slot 13** ("cutscenes supported") ≠ 0: Bink logos via slot 14 (`Data\Local\Video\New_BLIZ640x480.bik`, `BlizNorth640x480.bik`), d2video.mpq, `d2intro`; then `0x4F66E0(1)`, **0x42B260**. GDI slot 13 = 0x6C9110 = `return 0` ⇒ **mode 1 plays no cinematics** | — |
| 28 | title screen **[V]** | 0x42B260 | references `palette\sky\pal.pl2`/`pal.dat`, copyright `2000 - 2016` | — |
| 29 | main menu **[V]** | 0x42ECE0 | buttons via 0x42AB40, label `v %d.%d%c` (1,14,'b'), 0x4FA6A0 | — |
| 30 | **frame loop** [D2Win] **[V]** | 0x4F7C10 | while 0x72C25C: PeekMessage; idle: every 40 ms (0x28) call the frame callback (0x42C2B0: `return 1`) then **0x4F6F30**; Sleep(min(20,…)); else GetMessage/Translate/Dispatch (WM_QUIT hook at 0x7CD674) | |
| — | frame **[V]** | 0x4F6F30 | unless minimized: control list 0x7CD644 (next at +0x3C): update fn +0x20; slot 20 (get res), **slot 6 begin-scene**, slot 49, optional 256×256 background tiles via slot 33, control draw fn +0x1C (two passes by flag 8), slot 47, **0x4F37A0 end-scene → slots 7, 8** | — |

Paths not taken before the first menu frame (`meta.stop` in the toml):
0x430920 (Battle.net/open entry), 0x436620, 0x42B710, D2Sound 0x5126E0/0x5121E0.

### 2.1 Bring-up switches (option table 0x706000) [V]

`-w`/`-window`/`-windowed` +0x04 · `-nofixaspect` +0x05 · `-3dfx` +0x06 ·
`-opengl` +0x07 · `-rave` +0x08 · `-d3d` +0x09 · `-per` +0x0A · `-lq` +0x0B
· `-gamma N` +0x0C · `-vsync` +0x10 · `-fr N` +0x11 · `-ns`/`-nosound`
+0x21C · `-sndbkg` +0x220 · `-direct` +0x200 (loose files instead of MPQ) ·
`-txt` +0x211 · `-skiptobnet` +0x359 · `-nopk` +0x7F · `-openc` +0x80 …
(57 entries; D2.ini sections VIDEO/NETWORK/CHARACTER/MONSTER/ITEM/
INTERFACE/DEBUG/FILEIO/TXT/BUILD).

**Video mode selection [V]** (0x401630): `-3dfx` → 4 Glide; else `-w` → 1
GDI; else `-d3d` → 6 Direct3D; else **3 DirectDraw (default)**. Windowed
flag = +0x04. Resolution: 0 = 640×480, 2 = 800×600 (used when the expansion
is present), 3 = 1344×700.

### 2.2 Threads, files, registry on the boot path [T/V]

| thread start | created by | stage | role | needed |
|---|---|---|---|---|
| 0x40BC60 | 0x40BFE0 | fog_init | Fog housekeeping/log loop (CS, GetTickCount, Sleep) | yes (real thread) |
| 0x415CD0 | 0x415FF0 | mpq_load | async archive reader (events, WaitForSingleObject, SetThreadPriority) | yes — reads block on it |
| 0x408F80 | 0x409120 | fog_init | `[StackWalkThread]` Suspend/GetThreadContext crash helper | only if imagehlp loads → never |

Registry values touched (all `Diablo II` key, Fog helpers 0x410310/0x410450
open HK*`\SOFTWARE\Blizzard Entertainment\…`): TraceUnfreedMemory,
UseCmdLine, CmdLine, SvcCmdLine, InstallPath, Fixed Aspect Ratio,
Resolution, Gamma, Contrast, CompressedData, Skip To Open, Last BNet,
Aux Battle.net, Persistent Ignore, NoStackDump, Debug Memory, Protect
Memory. Plus `D2.ini` (INI shim). Seed: `InstallPath` = sandbox root.

Files: the MPQs above, `D2.ini`, string tables/fonts/palettes inside the
MPQs (`palette\act1|sky|fechar\pal.pl2/pal.dat`, `DATA\GLOBAL\…` DC6 paths,
`data\global\sfx\cursor\…wav`).

> Cross-reference (asset viewer, `docs/platform/ASSET_VIEW.md`): the
> frontend art (gameselectscreenEXP, logo) composes correctly with
> `act1\pal.dat` (= base `Pal.PL2`, same 256 colours). Which palette the
> runtime actually loads/patches for the title screen is **not** established
> here: 0x42B260 *references* the sky palette strings, nothing more.

The earlier size-capped `priv/game/1.14d` files were replaced by the intake
owner's assembled tree, with full-size archives and a valid LoD executable.
See [mpq-notes.md](../research/mpq-notes.md) for the reconstruction and its
delta limitations. Same-version executable/data correspondence and complete
patch content still need independent verification. This startup analysis
uses 1.14b; pairing it with reconstructed 1.14d data remains untested.

## 3. Seams: video, sound, codecs, IME, sockets

### 3.1 Video — patch the driver table, do not emulate DirectDraw

D2Gfx keeps one pointer **0x7C0D48 = active driver table** (54 slots ×
4 bytes = 0xD8, `__fastcall`: ECX, EDX, then stack, callee pops).
Selection: `0x7C0D48 = [0x72C0D0 + 4·mode]` in 0x4F2870 (the only xref to
0x72C0D0). Per-mode tables **[V]**:

| mode | backend | table | evidence |
|---|---|---|---|
| 0, 2, 5, 7 | — (null → "Unsupported video mode") | — | 5 = OpenGL ("Error 24") compiled out |
| **1** | **GDI** | **0x747E00** | `.\Src\gdiCore.cpp`, `gdiSmack.cpp`; CreateDIBSection/StretchBlt |
| 3 | DirectDraw | 0x72D8E8 | `ddCore.cpp`, "DirectDrawCreate failed!" |
| 4 | Glide | 0x72D390 | `glCore.cpp`…, `glide3x.dll` (LoadLibrary) |
| 6 | Direct3D | 0x747880 | `d3dCore.cpp`, D3DERR_* |

Slot map (wrappers = D2Gfx functions 0x4F2610–0x4F3F90 that call/jump
through 0x7C0D48; `(j)` = tail jump). Roles **[V]** where read, else **[I]**:

| slot | off | wrapper(s) | role | GDI impl |
|---|---|---|---|---|
| 0 | 0x00 | 0x4F2870 | init / probe [V] | 0x6C8EC0 |
| 1 | 0x04 | 0x4F2870 | init stage 2 [V] | 0x6C8ED0 |
| 2 | 0x08 | 0x4F2610 | release [V] | 0x6C8F10 |
| 3 | 0x0C | 0x4F2BB0 | create window (hwnd, res): palette + DIB [V] | 0x6C9060 |
| 4 | 0x10 | 0x4F2EB0 | destroy window [V] | 0x6C9140 |
| 5 | 0x14 | 0x4F3590 | activate / minimize [I] | 0x6C9180 |
| 6 | 0x18 | 0x4F36F0 | begin scene [V] | 0x6C91D0 |
| 7, 8 | 0x1C, 0x20 | 0x4F37A0 | end scene / **present** [V] | 0x6C9240, **0x6C9280** |
| 9 | 0x24 | 0x4F3050 | set resolution [V] | 0x6C94F0 |
| 10 | 0x28 | 0x4F3860 | [I] | 0x6C9340 |
| 12 | 0x30 | 0x4F2840(j), 0x4F2870 | SetOption(nOption, nValue) — GDI returns 0 (corrected 2026-10-07, see prior-art/render-wrappers.md; the 0x7C11D4 helper table arrives via slot 1 Init(&0x72C098 settings, &0x72C0B0 helpers)) | 0x6C9540 |
| 13 | 0x34 | 0x4F3340(j) | cutscenes supported? [V] | 0x6C9110 → 0 |
| 14 | 0x38 | 0x4F3370 | play cutscene (path) [V] | 0x6C9120 (no-op) |
| 15 | 0x3C | 0x4F33B0(j) | [I] | 0x6C9130 → 0 |
| 16–18 | 0x40–0x48 | 0x4F33E0, 0x4F3420, 0x4F3460 | Smacker open / frame / close [V by imports] | 0x6CAC40, 0x6CAE30, 0x6CAB80 |
| 20 | 0x50 | 0x4F2F60 | get resolution [V] | 0x6C93D0 |
| 22 | 0x58 | 0x4F27D0 | gamma [V] | 0x6C9480 |
| 28 | 0x70 | 0x4F39E0 | set palette (256 PALETTEENTRY) [V] | 0x6C93E0 |
| 31–49 | 0x7C–0xC4 | 0x4F3A60…0x4F3F90 | draw primitives (image, shadow, rect, line…) [I] | 0x6C9900…0x6CA710 |
| 50 | 0xC8 | 0x4F3EA0 | draw debug string (DrawTextA) [V by imports] | 0x6C9DB0 |
| 53 | 0xD4 | 0x4F3330(j) | [I] | 0x6C8F50 |

Full table incl. DDraw/Glide/D3D impls: regenerate with
`boot_trace.py table build/boot/index.json priv/game/1.14b/PC/Game.exe 0x747E00 54`
(and 0x72D8E8 / 0x72D390 / 0x747880).

**GDI backend internals [V]:** slot 3 stores hwnd → 0x7C11C8, `CreatePalette`
→ 0x9821A0, resolution → 0x7C11C0/0x7C11C4, and creates a
**BITMAPINFOHEADER{40, w, −h (top-down), 1 plane, 8 bpp, BI_RGB}** DIB via
`CreateDIBSection(GetDC(NULL), …, DIB_RGB_COLORS, &bits)`: bits → **0x7C11DC**,
HBITMAP → **0x9821A4**, then hands `(bits, w, h)` to D2Gfx through callback
`[[0x7C11D4]+0]`. Slot 28 copies the palette into RGBQUADs at **0x981C80** and
`SetPaletteEntries`. Slot 8 (present): `GetDC(hwnd)`, `CreateCompatibleDC`,
`SelectObject(dib)`, `SetDIBColorTable(0x981C80)`, `SelectPalette`,
`RealizePalette`, `GetClientRect`, **`StretchBlt(SRCCOPY)`**, `GdiFlush`,
`DeleteDC`, `ReleaseDC`.

**Recommendation [high confidence]:** bring up in **mode 1 (`-w`)** and
**lift the GDI backend + D2Gfx + the software rasterizer unchanged**; the
seam is a ~20-function GDI32 shim: `CreateDIBSection` allocates the 8-bit
framebuffer in the arena and records `{bits, w, h, colortable}`;
`StretchBlt` from a DC holding that DIB to a window DC is **the present**: LUT
through the DIB colour table and drive `d2r_video_backend`
(`upload_indices` + `present`, VIDEO_ABI §3). Zero D2-specific glue, pixel
output identical to the original GDI path, no COM. Do **not** emulate
DirectDraw (COM vtables, surfaces, Lock/Flip, palettes, clipper — strictly
more work for the same 8-bit buffer).

Native hooks later (cinematics, performance): copy the 54-slot GDI table
into the arena, replace chosen slots with native thunk addresses, and store
the copy at `0x72C0D0 + 4·1` before stage 16 — e.g. slots 13/14/16–18 with an
FFmpeg Bink player (GDI's own 13/14 are stubs, so mode 1 has no cinematics
at all). Same mechanism gives a slot tracer for debugging.

### 3.2 Sound — DirectSound COM directly, no driver table [V]

D2Sound calls DirectSound COM objects directly (no D2-side vtable).
Methods used (IDirectSoundBuffer vtable offsets): 0x8 Release, 0xC GetCaps,
0x10 GetCurrentPosition, 0x14 GetFormat, 0x24 GetStatus, 0x2C Lock,
0x30 Play, 0x34 SetCurrentPosition, 0x38 SetFormat, 0x3C SetVolume,
0x40 SetPan, 0x44 SetFrequency, 0x48 Stop, 0x4C Unlock, 0x50 Restore;
IDirectSound 0xC CreateSoundBuffer, 0x10 GetCaps, 0x18 SetCooperativeLevel;
QueryInterface for 3D buffer / EAX `IKsPropertySet` (0x879818).
**Boot:** `-ns`. **M4:** emulate IDirectSound + IDirectSoundBuffer (~20
methods, vtables of thunk addresses in the arena, SDL3 audio mixer behind);
return `E_NOINTERFACE` for 3D/EAX — D2 already falls back to 2D (0x8798AC).
Alternative stub for silent runs: `DirectSoundCreate` → `DSERR_NODRIVER`
(D2 logs "Couldn't initialize DirectSound" and continues).

### 3.3 Codecs, IME, sockets

| DLL | users | boot | plan |
|---|---|---|---|
| binkw32 (9) | 0x50DE50, 0x50DF40, 0x511860, 0x511950 (DDraw), 0x6BD2D0, 0x6BD3D0 (D3D) | never in mode 1 | FFmpeg player behind native slots 13/14 |
| smackw32 (6) | slots 16–18 of every backend | not before menu | stub (return failure) → later FFmpeg |
| ijl11 (3) | 0x4F7660 (D2Win; JPEG — role [I]) | no | libjpeg-turbo or stub |
| DDRAW (2), DSOUND (2) | thunks 0x6B2690, 0x6CB09C, 0x6B2684/0x6B268A | no (mode 1, -ns) | trap-stub |
| IMM32 (11) | 0x476740–0x477010 (chat edit boxes) | no | stub: ImmGetContext → 0, rest 0 |
| WS2_32 (24, by ordinal) | Fog sysinfo log (ord 9/11/12/23/52/57/115/116…), net code | **diag-only** except ord 3 `closesocket`, 111 `WSAGetLastError` | stub (`SOCKET_ERROR`, WSAENETDOWN); TCP/IP is M6 |
| SHELL32 (2) | SHGetFolderPathA (save path), SHAppBarMessage | yes | sandbox path / 0 |
| ole32 (1) | 0x402140 CoTaskMemFree | no | no-op |
| VERSION (1) | 0x514E40 (sound driver version) | no (-ns) | return 0 |

## 4. Indirect-call census of the boot slice [T]

`slice` over the 31 stages: **1,069 functions, 192 imports, 1,038 indirect
sites** (CALLIND + unresolved BRANCHIND). Per class, with resolution:

| class | sites | example | resolution |
|---|---|---|---|
| `call [IAT]` | 873 | IAT slot 0x6CD234 | loaded IAT slot → synthetic thunk → dispatcher shim binding |
| D2Gfx driver `[[0x7C0D48]+N]` | 21 (+ jumps) | 0x4F3847 | runtime `d2r_dispatch`: the GDI table holds real VAs, all 54 lifted (stage gdi_driver); native override = table copy (§3.1) |
| GDI-driver callbacks `[[0x7C11D4]+N]` | 8 | 0x6C904B | dispatch (D2Gfx functions) |
| D2Win controls `[[0x7CD644]+0x1C/0x20]` | 3 | 0x4F7064 | dispatch (fn ptrs set by control constructors; all relocated → seeded) |
| comint `[[0x772C78]+N]` | 2 | 0x42D209 | dispatch |
| CRT TLS `[[0x7457F0]+…]` | 2 | 0x68B188 | dispatch; target is the TlsGetValue IAT thunk (0xFFF0xxxx) → thunk dispatcher (LOADER §3) |
| global fn ptr `[G]` | 34 | Fog 0x7564AC–0x7564D8 (dbghelp ptrs), 0x839E28, 0x7CD674 | dispatch; GetProcAddress-filled ones stay NULL (guarded by the game) |
| struct / vtable / reg | 76 | C++ virtuals, CRT register targets | dispatch |
| computed XOR/ADD | 9 | CRT/Fog `DecodePointer` fallback (XOR cookie) | dispatch — value decodes to a real entry |
| const target | 9 | constant target 0x403740; CRT 0x68C935, 0x69CCEB | lifter may fold to a direct call (targets are entries, verified) |
| CALLOTHER-fed | 1 | 0x4179E0 `int3` | trap (debug break) |
| modstate `[0x70747C+8·s]` | 3 | 0x4015E0 | dispatch (0x429D80, 0x430FC0 seeded) |

Policy: one process-wide `d2r_dispatch` over `targets.c` built from the
**seeded** function set; IAT thunk range → shim table; anything else traps
with the VA. Unresolved callbacks and missing bodies remain explicit
bring-up work; the static census does not prove that every runtime target
appears in the dispatch table.
Reproduce the full list: `boot_trace.py slice … --callind`.

**Dynamic imports on the boot path [T]** — `GetProcAddress`/`LoadLibraryA`
policy for the shim:

| caller | request | answer |
|---|---|---|
| CRT `__mtinit` 0x68B59B | KERNEL32 FlsAlloc/FlsGetValue/FlsSetValue/FlsFree | **NULL** → TLS fallback |
| CRT 0x68B126/0x68B19D/0x68B2B7 | EncodePointer/DecodePointer | NULL → identity/XOR fallback |
| CRT 0x68C945 | InitializeCriticalSectionAndSpinCount | NULL → 0x68C935 fallback |
| CRT 0x684A7D | mscoree!CorExitProcess (GetModuleHandleA) | NULL |
| CRT 0x69B045 | USER32 MessageBoxA etc. (error box) | log + NULL (diag) |
| `GetModuleHandleA("KERNEL32.DLL")` | CRT | **non-NULL pseudo handle** (CRT aborts on NULL) |
| Fog 0x409120 / 0x4072B0 / 0x4074E0 | dbghelp, imagehlp, tlhelp32, psapi | NULL ("Missing imagehlp.dll", continues) |
| 0x401630 | Keyhook.dll | NULL |
| 0x401B80 | advapi32 SID/ACL APIs | stage replaced (no-op) |

## 5. Required imports (`metadata/boot/required_imports.txt`)

192 imports are statically reachable from the declared bring-up slice
(replace/skip stages excluded): **176 core**, **16 diag-only**. Core means
still reachable after cutting `meta.diag_stop`; it does not prove normal
runtime execution. Diagnostic imports are removed by that graph cut and
can begin as explicit logging stubs where the bring-up contract permits.

The slice includes the Fog log worker at `0x40BC60` and Storm worker at
`0x415CD0` as explicit callback roots. Adding them exposed
`KERNEL32!FindNextFileA` and `KERNEL32!SystemTimeToFileTime`; resolving a
two-step import thunk also changes the core classification. Computed
callbacks outside the declared roots may add further functions or imports.
One reached metadata thunk lacks an exported body or decoded jump target
and remains a checker warning. This list is a reproducible static worklist,
not proof of complete coverage before the menu.

A header declaration establishes neither a verified guest ABI nor a working
dispatcher binding. Audit both independently against the current catalogue
and registrations. **GDI32 SetDIBColorTable** carries the palette into GDI
presentation (slot 8), so its behavior is needed along with StretchBlt.

## 6. Lifter/runtime hazards inside the slice [T]

From `slice --pcode`:

* **x87 80-bit: 1,710 ops in 22 functions — on the hot path.** 0x4F37A0
  (D2Gfx end-scene frame pacing, every frame), 0x4F3730, 0x403150 (Fog
  sysinfo), 0x514780, 0x513950, CRT float/libm (0x69D00A `__handle_exc`,
  0x69057E `__libm_error_support`, 0x68A528). The current lifter emits these
  operations through the floating bridge; its host-double approximation
  and retained fidelity gaps are described in LIFTER §3 and
  [X87_VERIFICATION.md](X87_VERIFICATION.md).
  Windows starts every thread with x87 control word 0x027F (53-bit
  precision, round-to-nearest, exceptions masked) and nothing on the boot
  path changes it (`__setdefaultprecision` 0x6904C7 is not reached), so
  host `double` is a practical bring-up approximation for the observed
  precision setting. It does not preserve the extended exponent range or
  all extended-input, rounding, exceptional-value and transcendental
  behavior. Compare relevant boot-path results with original x87 execution
  before claiming exact equivalence.
* **SSE-128: 73 ops**, all CRT SSE2 fast paths — avoided by the CPUID
  profile below.
* **CALLOTHER userops** (Ghidra ids in this export; the in-flight
  `pcodelift.py` `X86_USEROPS` map agrees): 16 `swi`/int3 (0x4179E0, trap);
  17/18 LOCK/UNLOCK around `cmpxchg8b` (Fog 64-bit CAS 0x40C220/0x40C240 —
  one process-wide lock, which must also serialize against the Interlocked*
  shims); 45–61 CPUID family (0x409DA0, 0x40A4A0, 0x40A4C0,
  `__get_sse2_info` 0x69B6C3): profile must report **no SSE2**; 76 RDTSC
  (0x40A390): monotonic counter; 119 `log2` = FYL2X (CRT log): `y·log2(x)`
  on doubles. The current `cpu.c` `d2r_cpuid` (GenuineIntel,
  family 6, EDX = FPU|TSC|CX8|CMOV — no SSE/SSE2: satisfies this),
  `d2r_rdtsc`, `d2r_lock_*` implement the bring-up paths. Eight independent
  approximation probes retain differences in extended exponent/input
  precision, guest-RC arithmetic, direct narrowing, integer loads,
  integral rounding and scaling. Compiling the P-code stream without hooks
  does not establish exact x87 behavior.
* **FS_OFFSET** (register 0x110) must hold the arena TEB address (§1).
* **Threads**: 2 real worker threads before the menu (§2.2).

## 7. Work breakdown → "main menu on screen"

Each task owns disjoint files, has a command-level check, and is
independently verifiable. "Strong" = needs a strong model.

| # | task | owned files | verify | model |
|---|---|---|---|---|
| B1 | **Canonical seeded export**: promote `seedscript`+`codeptrs` into `tools/ghidra/` (seed post-script) and re-export `build/ghidra/game114b_*` seeded; feed `build_game.py` from it; update PIPELINE.md | `tools/ghidra/seed_functions.py`, `docs/reversing/PIPELINE.md` | `boot_trace.py codeptrs --code build/ghidra/game114b_meta.json …` reports ≤ 72 missing; `index` ≥ 13,226 functions; `build_game.py --lift-only` lifts them | standard |
| B2 | **Boot import coverage**: for each of the 176 core imports in `required_imports.txt` ensure (a) a `verified` contract in `metadata/win32-import-contracts.json` and (b) a shim registered with the dispatcher (`d2r_register_shim`); 16 diagnostic imports need explicit behavior; add a checker that fails on any gap | `tools/recomp/boot_imports_check.py`, `runtime/src/shim_registry.c` | checker prints `176/176 core bound, 16 diagnostics accounted for`; `make runtime` | standard |
| B3 | **x87 on host double** in the lifter: 10-byte FLOAT_* / FLOAT2FLOAT / INT2FLOAT / TRUNC / FLOAT_NAN with CW 0x027F semantics (53-bit, RNE; TRUNC is toward zero; the preceding FIST rounding stage honors RC), FYL2X/f2xm1/fscale/fsin/fcos userops; tests incl. an `__SEH_prolog4`-style frame rewrite (push scopetable, call prolog, ret through re-pushed address → ESP balanced) | `tools/recomp/pcodelift.py` (x87 section), `tools/recomp/test_pcodelift.py` | `python3 tools/recomp/test_pcodelift.py`; `boot_trace.py slice … --pcode` x87 ops no longer emitted as `d2r_x87_todo` in the lifted slice (grep count 0) | **strong** |
| B4 | **Boot shell**: load Game.exe, `d2r_dispatch_init` + `add_image`, `d2r_thread_setup_main` (stack 0x2FF000, TEB 0x7FFDE000, FS_OFFSET), cmdline `Game.exe -w -ns`, sandbox root, seeded registry (`InstallPath`), `d2r_call_guest(0x6854F2)`; **stage tracer** generated from `boot_path.toml` (log first entry of every stage VA, in order) | `platform/shell/boot_main.c`, `tools/recomp/gen_stage_trace.py`, generated `build/boot/stages.c` | runs to first trap and prints the ordered stage log; skips cleanly without `priv/` | **strong** |
| B5 | **Link the whole lifted game into the boot binary**: `build_game.py` archive + runtime + shell → `build/d2r_boot`; `make boot` | `boot.mk` (Makefile include, proposal to Makefile owner) | `make boot` warning-free; `nm build/d2r_boot` contains all 1,069 slice functions; B4 log reaches `crt_static_init` | standard |
| B6 | **CRT + static-init checkpoint** (stages 0–1): heap, `__mtinit` TLS fallback, `__ioinit`, argv/env, 71 initializers; implements the §4 GetProcAddress/LoadLibraryA/GetModuleHandleA policy and the KERNEL32 core gaps (FormatMessageA, Get/FreeEnvironmentStringsW, GetStringTypeW, LCMapStringW, GetLocaleInfoA, ExitProcess/TerminateProcess hook, RaiseException = trap) | `runtime/src/winshim_crt.c`, `runtime/src/winshim_crt_test.c` | B4 log reaches `winmain` (0x402040) with lpCmdLine `-w -ns` | standard |
| B7 | **Guest threads under load**: verify the in-flight CreateThread/`d2r_thread_entry_hook` path with Fog's housekeeping thread (0x40BC60) and Storm's async reader (0x415CD0): own stack + TEB + FS_OFFSET, events, `WaitForSingleObject`, priority no-ops; GetThreadContext/Suspend trap | `runtime/src/threads_test.c` (+ fixes proposed to winshim/dispatch owners) | test runs two guest-style workers that use TLS + SEH frames concurrently; ASan/TSan clean | **strong** |
| B8 | **Registry/FS/system gaps**: RegOpenKeyA/RegCreateKeyA/RegEnumValueA/RegDeleteKeyA/RegFlushKey, Get/SetCurrentDirectoryA, GetFullPathNameA, GetLogicalDriveStringsA, GetVolumeInformationA, GlobalMemoryStatus, OpenEventA(→NULL), SHGetFolderPathA (sandbox), SHAppBarMessage, WS2_32 ord 3/111 stubs | `runtime/src/winshim_ext.c`, `runtime/src/winshim_ext_test.c` | `make runtime`; B2 checker shows these bound | weak |
| B9 | **USER32 boot audit**: walk the 37 USER32 core imports through the in-flight `user32shim.c`; DispatchMessageA → `d2r_call_guest_wndproc` → guest WndProc 0x4F70E0 (stdcall, 4 args); wsprintfA/wvsprintfA with guest varargs; LoadStringA from `.rsrc`; window creation reaches the SDL backend | `runtime/src/user32shim_boot_test.c` (fixes as proposals to the user32shim owner) | test: WM_KEYDOWN posted by the host reaches a fake guest wndproc with Win32-exact args, ESP balanced | **strong** |
| B10 | **GDI DIB present path** (§3.1): in-flight `d2r_CreateDIBSection`/`d2r_StretchBlt` must: allocate the 8-bpp top-down DIB in the arena and write `bits`; keep the RGBQUAD colour table from SetDIBColorTable; on StretchBlt(window DC ← DIB DC) LUT + `upload_indices` + `present` on `d2r_video_backend` | `runtime/src/gdi_present_test.c` (+ proposals) | mock backend receives exactly the DIB pixels through the colour table, at 640×480 and 800×600 | standard |
| B11 | **MPQ/data readiness**: verify archive contents and executable/data correspondence, including reconstructed 1.14d delta limits; Storm path via file shims opens d2data/d2exp; ADR-002 evidence (lifted Storm works ⇒ keep; native `mpq.c` = oracle) | `docs/research/mpq-notes.md` (append), `priv/` only | B4 log reaches `gfx_init`; file-open trace lists the archives | standard |
| B12 | **First-frame harness**: run to GDI slot 8 (0x6C9280) after 0x42ECE0; dump DIB + colour table to PNG; scripted keypress past the title screen | `platform/shell/first_frame.c`, `tools/recomp/check_frame.py` | `build/boot_first_frame.png` non-black, 256-entry palette; title → menu transition in the stage log | standard |
| B13 | **Driver-table override kit** (optional for the menu, needed for M4 cinematics): copy GDI table to arena, replace slots with native `__fastcall` thunks, install at 0x72C0D4 before stage 16; first user = slot tracer (per-frame histogram) | `runtime/src/gfx_override.c`, `runtime/include/d2r/gfx_override.h`, `runtime/src/gfx_override_test.c` | synthetic 54-slot table test; tracer shows 6 → … → 7 → 8 per frame under B12 | standard |

Critical path: B1 → B5 → B4 → B6 → (B7, B8, B9, B10 in parallel) → B11 → B12.
B2 and B3 gate the first useful B4 run; start them immediately. Tasks B2,
B7, B9, B10 deliberately build on the in-flight (uncommitted at the time of
writing) `dispatch.h`, `user32shim.c`, `import_contracts.py` and `cpu.c`
work instead of duplicating it — re-check ownership when launching.

Follow-ons after the menu: DirectSound COM emulation (§3.2, M4), FFmpeg Bink
via B13 slots 13/14, cross-version naming of functions against the
DLL-era build in `priv/game/1.14b/PC-100x/` (D2Gdi.dll / D2gfx.dll exports
give names for the 54 slots).
