# D2-Recomp research: recompilation toolchains and prior art

Status: research note, 2026-10-06. Scope: what static-recompilation prior art exists, which
x86-32 → C lifting toolchain to use for Diablo II 1.13d, the hard problems, and what we should
NOT recompile. Companion docs will cover the Win32 shim surface and the D2 module map.

## 1. Prior-art survey

| Project | Source ISA / input → output | Function boundaries + relocations | OS / HAL / DLL handling | License | Maturity |
| --- | --- | --- | --- | --- | --- |
| [N64Recomp](https://github.com/N64Recomp/N64Recomp) | N64 MIPS (big-endian, static ROM) → portable C | Splits binary into functions from a **symbol/overlay metadata file** (TOML + symbol list); literal per-instruction C emission into a context struct; `jal`/`j` become direct calls; `jalr` becomes a runtime **function lookup**; overlays relocated at load via emitted `RELOC_HI16/LO16` data | None needed (bare metal): N64 OS layer re-implemented in the runtime (see `ultramodern`); RSP ucode recompiled per-ucode, RDP handled by renderer | MIT (tool) | Mature; powers Zelda64Recomp, Starship-adjacent ecosystem, ~dozens of N64 recomps |
| [Zelda64: Recompiled](https://github.com/Zelda64Recomp/Zelda64Recomp) | Majora's Mask (MIPS) → C, via N64Recomp | Same as N64Recomp; symbol repo ([Zelda64RecompSyms](https://github.com/Zelda64Recomp/Zelda64RecompSyms)) + `overlays.us.rev1.txt` section map | No OS: [N64ModernRuntime](https://github.com/N64Recomp/N64ModernRuntime) (`librecomp` + `ultramodern`) emulates the N64 OS API on native threads; RT64 renders RDP lists; binary patches via `patches.toml`; mod loading in runtime | GPL-3.0 (runtime+port), MIT tool | Released, actively developed |
| [XenonRecomp](https://github.com/hedge-dev/XenonRecomp) | Xbox 360 PowerPC (Xenon) → C++ | Boundaries/symbols come from **[XenonAnalyse](https://github.com/hedge-dev/XenonAnalyse)** (IDA-based static analysis); jump tables detected via **assembly-pattern matching** and fed in as a TOML list; PPC context struct per thread | **Kernel replaced, not recompiled**: XEX imports of the Xbox 360 kernel (`Ke*`, `Nt*`, `Rtl*`, …) are emitted as calls to a native **kernel translation layer**; no Xbox 360 code is lifted | MIT (tool) | Mature (single consumer, well documented) |
| [Unleashed Recompiled](https://github.com/hedge-dev/UnleashedRecomp) | Sonic Unleashed 360 exe → C++ (XenonRecomp) + Xenos shaders → HLSL ([XenosRecomp](https://github.com/hedge-dev/XenosRecomp)) | Same toolchain | Native DX12 renderer + audio backend; kernel translation layer supplies threads/IO/FS; game runs on host threads with per-thread PPC context | GPL-3.0 (port) | Released (2025), very high quality; reference for "recomp + HLE kernel" pattern |
| Perfect Dark: [pd-recomp](https://gitlab.com/ryandwyer/perfect-dark) / [perfect-dark-pc-port](https://github.com/perfect-dark-pc-port/perfect_dark) | PD recomp: N64 MIPS → C (N64Recomp-based, by the PD decomp author; low-key). The widely used PD port is **decomp-based** (n64decomp/perfect_dark compiled for PC), not recompiled | Recomp: same N64Recomp model; decomp-port: full matching decomp, boundaries are exact by construction | Runtime shim for N64 OS (ultramodern-style); decomp-port uses libultra-style HLE + glN64-era renderer | [PD decomp MIT](https://github.com/n64decomp/perfect_dark); port repo license in-tree | Both playable; PD shows the "recomp vs decomp-port" fork clearly |
| [Starship (Star Fox 64)](https://github.com/HarbourMasters/Starship) | sf64 **decompilation** (MIPS→C by hand) recompiled natively for PC — not a binary recomp | Decomp: exact | libultraship HLE layer replaces libultra OS; Torch asset extraction (OTR) | CC0-1.0 (port) | Released v1.0 (Dec 2024); shows HarbourMasters port pattern (asset OTRs, SoH-style UI) |
| [jak-project / OpenGOAL](https://github.com/open-goal/jak-project) | PS2 **GOAL (Lisp) source** recovered by decompilation, then recompiled by a new GOAL→x86-64 compiler; not a machine-code lifter | n/a (source-level); GOAL's low optimization made control-flow recovery ~99% reliable | PS2 EE/VIF/GS replaced by a C++ runtime ("decompiler runtime" → "port runtime"); assets repacked | ISC | Jak 1–3 playable; big but bespoke — the ISA is a Lisp machine, only applicable as inspiration |
| [Devilution](https://github.com/diasurgical/devilution) / [DevilutionX](https://github.com/diasurgical/DevilutionX) | Diablo (1996) **reimplementation**: binary → annotated C++ source, hand-ported; zero original code shipped | Manual (years of RE) | OS access via SDL2/libpng/etc.; no Windows or DirectX left | **Sustainable Use License** (non-commercial, not OSI) | DevilutionX: very mature, multiplatform — the contrast case for us |
| [D2DX](https://github.com/bolrog/d2dx) (see also [d2gl](https://github.com/bayaraa/d2gl)) | Not a recomp: a **Glide wrapper** (`glide3x.dll`) + hooks for Diablo II/LoD | n/a | D2's `D2Glide.dll` talks standard Glide; D2DX implements `glide3x.dll` and renders with D3D11, adds motion prediction, widescreen (uses SGD2FreeRes) | GPL-3.0 | Stable (v0.99.x); **proves the video path**: the D2 driver DLL ABI is the right seam |
| [sm64ex](https://github.com/sm64pc/sm64ex) | sm64 decomp (MIPS→C, [CC0 base](https://github.com/n64decomp/sm64)) ported natively; no binary recomp | Decomp: exact | Renderers (GL/DX), audio (SDL), input shims replace libultra; assets extracted from ROM at build | No explicit license on the fork (base decomp CC0) | Mature; the archetypal "decomp + porting layer" repo layout |

Key takeaways for D2: every successful non-decomp recomp (N64, Xbox 360) ships (a) a small
**recompiler** fed by curated metadata (symbols, sections, jump tables), (b) a **runtime** that
re-implements the platform OS/HAL as native code, and (c) a **seam** where hardware-dependent
modules are replaced rather than lifted. DevilutionX shows the pure-reimplementation end (maximum
portability, years of effort, non-commercial license constraints); sm64ex/Starship show the
decomp end (best code quality, needs a matching decomp we do not have for D2). D2DX shows the
seam we should target first (video driver ABI).

## 2. x86 32-bit → C/IR lifting options

| Tool | What it does | Strengths for D2 | Weaknesses for D2 | License / status |
| --- | --- | --- | --- | --- |
| [Ghidra](https://github.com/NationalSecurityAgency/ghidra) headless (+ [pyghidra](https://ghidra-sre.org/)) | NSA open-source SRE framework: PE/ELF loader, disassembler, function recovery, decompiler; instructions lowered to **P-code** IR; scriptable headless (`analyzeHeadless`) | Best OSS PE/x86 analysis; VC6-era code recoverable; switch/jump-table analysis; scripting gives full access to P-code, functions, references | P-code→C emitter must be written by us (no built-in faithful C re-emission; the decompiler output is for reading, not for rebuilding) | Apache-2.0, very active |
| [remill](https://github.com/lifting-bits/remill) | Lifts single x86/x86-64/AArch64 instructions to LLVM bitcode with exact semantics | Precise ISA semantics incl. x87/SSE; Apache-2.0 | Needs external function boundaries + CFG; output is bitcode tied to the remill intrinsics/memory model, **not** portable C; LLVM version churn | Apache-2.0, maintained |
| [McSema](https://github.com/lifting-bits/mcsema) | Whole-program lifter to LLVM bitcode; CFG recovery via **IDA Pro** | Handles PE, x87 | Requires IDA (proprietary); AGPL-3.0; **repo archived** (read-only, 2022); bitcode output has the same portability problem as remill | AGPL-3.0, archived |
| [RetDec](https://github.com/avast/retdec) | Retargetable decompiler to human-readable C (LLVM-based) | MIT; PE input; packer detection; useful as a **reading aid** | Output C is analysis-grade: reconstructed runtime calls, imprecise memory/calling-convention semantics; not suitable to compile and ship as the port | MIT, low-activity maintenance |
| Custom lifter: [Capstone](https://github.com/capstone-engine/capstone) + [Unicorn](https://github.com/unicorn-engine/unicorn) | Capstone decodes x86; Unicorn emulates (QEMU-based) for discovery/validation | Full control over emitted C shape (N64Recomp-style); easy to script; Unicorn excellent for smoke-testing recovered functions and confirming jump tables/CCs | We own all semantics; slowest start | Capstone BSD-3; **Unicorn is GPL-2.0** (older 1.x was BSD-2) — keep it out-of-process so the port itself never links it |

### Recommendation for D2 1.13d

**Pipeline: Ghidra headless as the analysis front-end + a custom P-code→C lifter (N64Recomp-style
emission) + curated metadata TOMLs + offline Unicorn validation.** Concretely:

1. Intake each PE (`Game.exe`, `Storm.dll`, `Fog.dll`, `D2Client.dll`, `D2Game.dll`, `D2Common.dll`,
   `D2CMP.dll`, `D2Win.dll`, `D2Lang.dll`, `D2Net.dll`, `D2Gfx.dll`, `D2Sound.dll`; third-party
   `BinkW32.dll`/`ijl15.dll`/`SmackW32.dll` are **shimmed, not lifted**), verify unpacked (§3),
   load in Ghidra with the x86:LE:32:default language and `windows` compiler spec.
2. Seed metadata per module: export ordinals (all D2 DLLs are ordinal-exported), community-known
   1.13d function offsets/signatures (Phrozen Keep "Code Editing" lists, e.g.
   [1.13d offsets thread](https://d2mods.info/forum/viewtopic.php?t=69575)), a manually reviewed
   function-boundary map, and calling-convention annotations. Store as TOML like
   UnleashedRecomp's recompiler config.
3. Run Ghidra auto-analysis (function recovery for VC6 PEs is generally good: plain prologues,
   ordinal exports, `ret N`-disambiguable stdcall; curate non-returning thunks and missed
   functions), then run switch analysis for jump tables; export results into the metadata files.
4. Custom lifter (Python via pyghidra, or a Java Ghidra script for speed) walks each function's
   P-code/instruction stream and emits literal C: one C function per recovered function, x86
   registers in a context struct (or locals + spill, XenonRecomp-style), calls to known targets
   direct, unknown/indirect targets via a runtime `get_function(addr)` lookup, FS-segment accesses
   rewritten to TEB-struct accesses (§3).
5. Validate offline with Unicorn: execute each recovered function in an isolated emulation of the
   module's image with stubbed callees, compare register/memory effects against the recompiled C;
   this catches boundary errors, wrong CCs, and missed jump-table targets. Unicorn stays a build
   tool (GPL-2.0 fine — never linked into the shipped port).

Why not the others: remill/McSema produce LLVM bitcode that still needs a runtime and cannot be
easily hand-edited or vendored as portable C — the opposite of the recomp projects' core value
(readable, patchable, compiler-portable C); McSema additionally needs IDA and is archived; RetDec
is for reading, not for shipping. A Capstone-only lifter rebuilds PE/CFG/function inference that
Ghidra already gives us. This mirrors the field: N64Recomp emits literal C with metadata input;
XenonRecomp does the same for PPC; neither uses an IR-based bitcode lifter.

## 3. Hard problems and mitigations

| Problem | Reality in D2 1.13d | Mitigation |
| --- | --- | --- |
| VC6 calling conventions (cdecl/stdcall/Microsoft `__fastcall`) | Exports are stdcall by ordinal; internal code mostly cdecl; VC6 rarely auto-fastcalls | Infer `ret N` cleanup statically for stdcall; seed signatures from community lists; encode CC in the metadata TOML; Unicorn smoke tests catch mismatches (stack imbalance) |
| Jump tables | VC6 emits `jmp [reg*4+table]` into `.rdata` with table + entry count nearby | Ghidra switch analysis + XenonAnalyse-style pattern matcher; fall back to Unicorn-traced targets; emit a bounds-checked index into a per-table function/label array (N64Recomp/XenonRecomp both do table-lookup emission) |
| Indirect calls through function-pointer tables (video/sound **driver structs**) | The engine dispatches into driver DLLs via small vtable-like structs; also C++-free but pointer-heavy code | Register every recompiled function in an address→function map (exactly N64Recomp's `jalr` model); pointer comparisons must compare canonical addresses, so keep a `func_ptr(addr)` table for taken addresses of code |
| Callbacks passed OUT to the OS (window procs, timers, `EnumWindows`, DirectSound notify) | D2 registers its own WndProc and timer callbacks with user32/kernel32 | Our Win32 shims accept the recompiled code's real C function pointers (static recomp produces addressable functions — a key advantage over dynarec); shim layer translates `HWND`/`MSG` and calls back in; keep a trampoline registry keyed by address |
| FS-segment TEB/TLS emulation | CRT and SEH use `FS:[0x00]` (SEH chain), `FS:[0x18]` (TEB self), TLS slots; D2/Storm use `TlsAlloc`/`TlsGetValue` | Rewrite FS accesses in the lifter to reads of a per-thread `teb_t` (host TLS-keyed); implement TEB fields we need (SEH head, TLS array,LastError); implement `Tls*` shims on the same struct |
| Structured Exception Handling | VC6 frame-based SEH (`FS:[0]` chain, scope tables); used by CRT + defensive code (Fog asserts) | Emit SEH registration/unregistration as calls into a small runtime implementing the x86 SEH scope-table walk; top-level handler maps to Fog-style crash reporting; `setjmp/longjmp` implemented natively |
| x87 FPU state | D2 is x87-only (VC6, no SSE); float compare/rounding semantics, `fild/fistp`, 80-bit intermediates | Model `st(0..7)` explicitly in the lifter and emit scalar C float/double ops with exact rounding; build with `-ffp-contract=off -fno-fast-math` (and `-frounding-math` where needed); keep per-function FPU flags if code depends on them (rare) |
| Packed/compressed binaries | Retail 1.13d modules are **plain, unpacked MSVC PEs** — two decades of byte-patch modding and published 1.13d offset lists depend on it; `Game.exe` is a small stub (~64 KB) with most code in the DLLs; third-party BinkW32/ijl15/SmackW32 are unpacked too | Still verify at intake: packer detection + section-entropy check (RetDec/Ghidra or `die`/`PEiD` equivalents); if any module ever turns out packed, dump the in-memory image after unpacking and rebuild imports (standard technique), but expectation: not needed |
| Writable code / self-modifying code | No known SMC or runtime code patching in D2 1.13d modules (patching in the wild is done offline to files) | Enforce W^X on the recompiled side to detect any violation loudly; data-section self-writes are fine (plain memory) |
| UB/aliasing when recompiled C is optimized | Original code assumes x86 semantics: unaligned loads, signed overflow wrap, type-punning through unions/casts | Compile recompiled code at `-O0` during bring-up, `-O1` (or `-O2`) afterwards with `-fno-strict-aliasing -fno-strict-overflow -fwrapv`; emit N64Recomp-style memory macros (memcpy-based unaligned access); no LTO across the recompiled/shim boundary; keep the output C, not C++ (no exceptions/RTTI surprises) |

## 4. Scope reduction: don't recompile the HAL

Standard recomp practice (UnleashedRecomp's kernel, Zelda64Recomp's ultramodern/RT64, PD/Starship
libultra layers) is: recompile only **game code**; re-implement everything that exists to talk to
hardware. D2's own architecture supports this: the engine (`D2Gfx.dll`) dispatches into pluggable
video driver DLLs selected at video-test time (`D2Gdi.dll`, `D2DDraw.dll`, `D2Direct3D.dll`,
`D2Glide.dll`), and `D2Sound.dll` wraps DirectSound. So for the macOS/iOS port:

| Module (not recompiled) | Native replacement |
| --- | --- |
| `D2Gdi.dll`, `D2DDraw.dll`, `D2Direct3D.dll`, `D2Glide.dll`, `D2VidTst.exe` | One native backend implementing the driver ABI `D2Gfx` expects (Metal via a thin SDL/windowing layer). D2DX proves the Glide-flavored driver path is fully sufficient — we can support only the Glide-style driver and implement its ABI directly, skipping GDI/DDraw/D3D entirely |
| `D2Sound.dll` | CoreAudio (or SDL_Audio) implementing the sound-driver ABI D2 uses; music/mixing behavior cloned from observed API usage |
| `BinkW32.dll` (RAD Bink, proprietary) | FFmpeg has a native Bink decoder; implement the handful of `Bink*` exports D2 calls |
| `SmackW32.dll` (RAD Smacker) | FFmpeg / libsmacker behind the same export shape |
| `ijl15.dll` (Intel JPEG Library) | libjpeg-turbo behind `ijlInit/ijlRead/ijlWrite/ijlFree`-style exports (used for loading-screen JPEGs) |
| `Storm.dll` MPQ file/memory core | Option A: recompile it (it is game code, and `SMem*`/`SFile*` are pervasive). Option B: shim `SFile*` over a native MPQ reader (e.g. StormLib) and keep `SMem*` native. Decide in the module-map doc; B shrinks the first recomp milestone |

This is the same trade sm64ex/Starship made (libultra replaced) and UnleashedRecomp made (Xbox
kernel replaced), and it removes all DirectX/WinMM/RAD/Intel dependencies from the lifted code.

## 5. Zelda64Recomp as a repo/runtime template

Layout of [Zelda64Recomp](https://github.com/Zelda64Recomp/Zelda64Recomp) (verified on GitHub):

- **Recompiler inputs at repo root**: `overlays.us.rev1.txt` (section/overlay map),
  `patches.toml` + `patches/` (binary patches applied to recompiled code — gameplay fixes that
  would otherwise need assembly patches), per-RSP-ucode TOMLs (`aspMain.us.rev1.toml`, …),
  `Zelda64RecompSyms` submodule (symbol table: names, addresses, function flags).
- **`lib/`**: `N64ModernRuntime` (the recompiler + support runtime: `librecomp` — event queue,
  input, UI bridge, patch/mod loading; `ultramodern` — N64 OS API implemented on native threads:
  scheduling, message queues, PI/DMA, timers), `rt64` (RDP-emulating renderer), `RmlUi` (menus),
  `mm-decomp` (headers/structs reused from the decomp project).
- **`src/`**: `main` (window/app lifecycle, taskflow), `game` (bridge between app and recompiled
  code: context setup, recomp entry, per-frame interactions), `ui` (RmlUi screens, config).
- **Runtime model**: each recompiled function is a C function taking a `recomp_context*` with the
  game's registers; the game runs on ordinary host threads scheduled by ultramodern; the app
  communicates with the game via the librecomp **event queue** (no polling of game memory);
  rendering happens because the game's RSP/RDP work is intercepted and replayed in RT64; mods are
  runtime-loadable code patches with their own TOML + symbols.

Imitate for D2: `recomp/` (lifter + module TOMLs + symbol repo), `runtime/` (x86 context struct,
address→function map, TEB/TLS/SEH runtime, Win32 shims), `platform/` (Metal video driver, audio,
FFmpeg/Bink+Smacker, libjpeg shims), `app/` (window/input/config/UI), `patches/` (binary patches
for things easier fixed post-lift), assets extracted from the user's install at build/first run.

## Sources

N64Recomp README (how it works, overlays, runtime pointer); Zelda64Recomp repo + FAQ;
XenonRecomp README (jump-table TOML, patch mechanisms, local-variable optimization);
UnleashedRecomp README (kernel translation layer credits); XenosRecomp; OpenGOAL README/FAQ;
HarbourMasters Starship; n64decomp/perfect_dark + perfect-dark-pc-port; sm64 + sm64ex;
diasurgical devilution/DevilutionX (Sustainable Use License); bolrog/d2dx + bayaraa/d2gl READMEs
(Glide-wrapper seam, D3D11, third-party licenses); Trail of Bits McSema/remill docs; avast/retdec
README/blog; Ghidra/pyghidra docs; Phrozen Keep 1.13d offset/function lists and Storm.dll ordinal
research threads; GitHub API license queries for all repos above (checked 2026-10-06).
