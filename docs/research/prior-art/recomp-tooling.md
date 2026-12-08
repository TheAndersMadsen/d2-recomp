# Prior art: x86 Win32 recompilation techniques

Research agent: **prior-art/recomp-tooling**. Checked **2026-10-07**.
Target: legally supplied Diablo II **1.14b**, MSVC PE32, portable C11,
macOS/iOS arm64. This extends [the earlier survey](../recomp-toolchains.md);
it does not recommend restarting the existing Ghidra raw-P-code pipeline.
Machine-readable project inventory and priorities:
[recomp-tooling.toml](../../../metadata/prior-art/recomp-tooling.toml).

## Findings that change the earlier survey

There are successful **Windows x86 game** static recompilations, beyond the
console examples: notaz's 2014 **StarCraft** ARM port and M-HT's **SRW**
ports of Septerra Core and Battle Isle 3. A newer MIT **recomp-kit** explicitly
targets Win32 PE32 games on macOS/iPad and provides source-level solutions
for alternate entries and guest-stack continuations. These are much closer
references than N64/PPC alone. Their existence does not establish D2 boot
or fidelity. [StarCraft author's release](https://pyra-handheld.com/boards/threads/starcraft.73844/),
[SR inventory](https://github.com/M-HT/SR/blob/master/README.md),
[recomp-kit inventory](https://github.com/veritr1x/recomp-kit/blob/main/README.md).

Two corrections matter: Remill's own source says its native x87 arithmetic
type becomes **double on non-x86**, so advertised x87 instruction coverage
is not evidence of exact 80-bit arm64 execution. McSema explicitly does not
implement exceptions. Neither removes our x87/SEH work.
[Remill x87 semantics](https://github.com/lifting-bits/remill/blob/56918a8c2554088e93389e97d292f4035286506c/lib/Arch/X86/Semantics/X87.cpp),
[McSema limitations](https://github.com/lifting-bits/mcsema/blob/master/docs/Limitations.md).

**Local baseline:** the brief's 10,445 bodies are the unseeded export.
[LIFTER](../../reversing/LIFTER.md) and [DIFFTEST](../../reversing/DIFFTEST.md)
now document **13,226 functions + 127 thunks** after seeding, 257 fall-out
edges, and remaining x87/overlapping-decode limitations. The native startup
probe is evidence of a measured stop, not a completed boot.
[BOOT_RUNNER](../../reversing/BOOT_RUNNER.md),
[LOADER](../../reversing/LOADER.md), [architecture](../../ARCHITECTURE.md).
Architecture names 1.14d as the eventual target; this research follows the
brief's supplied 1.14b artifact and makes no cross-version address claims.

## Evidence and reuse conventions

**Source inspected** means files were fetched or shallow-cloned and read,
not that a third-party port was built or played. **Author-reported** means a
release/status claim only. **Proposal** means our adaptation, not existing
D2 implementation. Negative findings mean no solution was established in
the inspected sources, not proof of absence everywhere.

Pinned trees: ia32rtools `75b4a70dafd7faf3c27b963fa8e67462538f91d4`;
SR `ac690ddf3010bc3d2c875cb1b5e8da4f53a8d5b3`;
recomp-kit `eb32cc42623e0e9e868b9d27423a57d5a5cba56b`;
xboxrecomp `b3700e1d60bcd9c3dfaad734f45149b6f0bc5cb4`;
XenonRecomp `ddd128bcca99fe8bfbb99bea583c972351fa6ace`;
N64Recomp `ffb39cdad1da5de07eaaa48bd1db4a89a7986771`;
FEX `d58a4e0da26bde9b7bc3f2cb41ec588f4a6d6cb0`;
box64 `2f47bdff3ae9b3b7fb462fea0579cd3e87551e75`.
Other citations use checked branch snapshots; those may subsequently change.
GitHub API rate limiting interrupted some metadata fetches; raw source
fetching continued. There are no invented commit pins for those sources.

Permissive means a candidate for later source reuse with its notices,
dependency audit and adaptation, not code copied by this task. GPL/AGPL
projects are **study/tool references only** here. Wine/Hangover are **LGPL**,
not GPL-only; integrating them would need a separate licensing/build
decision, so this task treats them as study references. QEMU is mixed-license
at file level. No GPL source or Blizzard-derived code is included in either
deliverable. Reference material remains under ignored `reference/`.

## 1. Closest game and x86-to-C projects

| Project / primary source | License / reuse | Maturity and concrete relevance |
| --- | --- | --- |
| [notaz/ia32rtools](https://github.com/notaz/ia32rtools), [license](https://github.com/notaz/ia32rtools/blob/master/COPYING) | BSD-3-Clause; candidate tool/helper reuse | Historical x86-disassembly-to-C tool used by author for StarCraft/Brood War 1.16.1 on ARM Pandora. Curated prototypes, calling conventions, IDA pointer discovery and bridge generation are the useful parts. |
| [SR/SRW](https://github.com/M-HT/SR), [SRW inputs](https://github.com/M-HT/SR/blob/master/SRW/README.md) | MIT for author's code, optional GPL/LGPL alternatives; bundled dependencies separately licensed | Long-lived released ports. Windows input produces x86/x64 assembly or **llasm**, then LLVM IR; not direct portable C. Strong evidence for a curated executable-description layer. |
| [recomp-kit](https://github.com/veritr1x/recomp-kit), [license](https://github.com/veritr1x/recomp-kit/blob/main/LICENSE), [notices](https://github.com/veritr1x/recomp-kit/blob/main/NOTICE) | MIT native runtime/tools; third parties retain licenses | New 2026 Win32 x86-to-C kit, source inspected. Uses Ghidra listings plus Capstone, guest register/memory state, explicit alternate entries, SEH checkpoints and shims. Runtime itself is C++; adapt algorithms to C11. |
| [populous-recomp](https://github.com/veritr1x/populous-recomp), [license](https://github.com/veritr1x/populous-recomp/blob/main/LICENSE) | MIT native implementation; original game remains separately owned | Author supplies macOS/iPad builds and gameplay checks using recomp-kit. Closest platform precedent; no independent gameplay verification in this task. |
| [nfsmw-recomp](https://github.com/veritr1x/nfsmw-recomp), [status](https://github.com/veritr1x/nfsmw-recomp/blob/main/README.md), [license](https://github.com/veritr1x/nfsmw-recomp/blob/main/LICENSE) | MIT native implementation, separate original materials | MSVC PE32 consumer. Author reports menus/race with intermittent loading hangs; some platform results use older kit pins. It also interprets heap code: the kit's headline does not prove every consumer is runtime-interpreter-free. |
| [xboxrecomp](https://github.com/sp00nznet/xboxrecomp), [license](https://github.com/sp00nznet/xboxrecomp/blob/main/LICENSE), [exceptions](https://github.com/sp00nznet/xboxrecomp/blob/main/docs/technical/seh-handling.md) | MIT core; mixed third-party components | New 2026 x86 XBE-to-C toolkit. Useful tested recovery/dispatch concepts, but **XBE is not Win32 PE**, and guest SEH dispatch is explicitly unimplemented. |
| [XenonRecomp](https://github.com/hedge-dev/XenonRecomp), [license](https://github.com/hedge-dev/XenonRecomp/blob/main/LICENSE.md) / [UnleashedRecomp](https://github.com/hedge-dev/UnleashedRecomp), [license](https://github.com/hedge-dev/UnleashedRecomp/blob/main/COPYING) | MIT tool / GPL-3.0 port: tool reuse vs port study | Released PPC consumer; manual bounds, switch metadata, ABI-qualified register localization. Exceptions unsupported by tool; no x86 SEH/x87 solution. |
| [N64Recomp](https://github.com/N64Recomp/N64Recomp), [license](https://github.com/N64Recomp/N64Recomp/blob/main/LICENSE) | MIT tool | Mature MIPS-to-C reference. Local jump-table labels, runtime indirect function lookup and external tail calls; not a general x86 body-interior dispatcher. |

### StarCraft: a real precedent, with important limits

The release author describes IDA disassembly converted into C, compiled
normally and linked with **ARM winelib**. That verifies the historical route,
not availability of a freely redistributable translated game source tree.
[Author account](https://pyra-handheld.com/boards/threads/starcraft.73844/).

The inspected [translator](https://github.com/notaz/ia32rtools/blob/75b4a70dafd7faf3c27b963fa8e67462538f91d4/tools/translate.c)
uses local register/float values, reconstructs prototypes and handles
intra-body labels. It also **eliminates SEH setup** and rewrites a restricted
finally idiom into jumps; floats are selected as float/double. These are
scope-reduction strategies, not faithful arbitrary SEH or extFloat80.
Adopt pointer/prototype curation and diagnostics; preserve our exception
semantics and shared CPU state. Its
[findptr plugin](https://github.com/notaz/ia32rtools/tree/master/ida/findptr)
is an analysis idea for code pointers, not a Ghidra drop-in.

### SRW: curated facts are part of a working compiler

SRW explicitly reads separate annotations for code fixups, displaced labels,
noreturn procedures, ignored ranges, instruction replacements and flag
knowledge. **Proposal:** represent those distinctions in our metadata,
record provenance, and reject conflicting evidence before emission.
[Annotation reader](https://github.com/M-HT/SR/blob/ac690ddf3010bc3d2c875cb1b5e8da4f53a8d5b3/SRW/SR_source_code_information.c).

Its portable Septerra x87 helper uses doubles; non-Windows FS helpers only
model the exception-chain slot with a global. Do not mistake a released
single-title port for a complete per-thread Windows TEB/SEH model.
[Float helper](https://github.com/M-HT/SR/blob/master/games/Septerra%20Core/SR-Septerra/llasm/llasm_float.c),
[FS helper](https://github.com/M-HT/SR/blob/master/games/Septerra%20Core/SR-Septerra/X86_FS_mem.c).
Its Win32 adapters are MIT candidates for API behavior study, but SDL/game
coupling and its memory model prevent wholesale adoption.
[kernel32 adapters](https://github.com/M-HT/SR/blob/master/games/Septerra%20Core/SR-Septerra/WinApi-kernel32.c).

### recomp-kit: entry classification and continuation correctness

Source distinguishes whole functions, alternate entries, internal blocks,
and branch/fallthrough continuations. A table-less indirect jump switches
over instruction addresses in the current body before global dispatch.
**Proposal:** export every proven external block entry as `(VA, owner,
kind, evidence)` and dispatch to an owner's alternate-entry switch without
inventing a guest CALL. [Translator](https://github.com/veritr1x/recomp-kit/blob/eb32cc42623e0e9e868b9d27423a57d5a5cba56b/tools/recomp/translate.py).

An optional resumable-stack mode records CALL continuation addresses and
propagates mismatched guest EIP instead of returning to the wrong native
caller. This is directly relevant to RET/JMP continuations and SEH landings.
Its unknown-target path can interpret code and eventually synthesize a zero
return, so it is **not** a safe replacement for D2's loud misses.
[CPU dispatch](https://github.com/veritr1x/recomp-kit/blob/eb32cc42623e0e9e868b9d27423a57d5a5cba56b/runtime/cpu.cpp).

### xboxrecomp: recovery evidence and cumulative feedback

Coalescence removes false function splits only after checked bounds and
independent-entry evidence. Genuine callbacks/callers protect entries.
**Proposal:** use the same distinction to repair Ghidra false splits without
merging real alternate entries. [Coalescence contract](https://github.com/sp00nznet/xboxrecomp/blob/b3700e1d60bcd9c3dfaad734f45149b6f0bc5cb4/docs/technical/function-coalescence.md).

The indirect-target feedback database accumulates observed resolved and
unresolved targets across runs; a filtered seed export drives the next
analysis. **Proposal:** collect `(site,target,call/jump,thread,return,run-hash)`
and classify target ownership before seeding. Execution observation is
evidence, not exhaustive target coverage.
[Feedback implementation](https://github.com/sp00nznet/xboxrecomp/blob/b3700e1d60bcd9c3dfaad734f45149b6f0bc5cb4/tools/recomp/icall_feedback.py).
Its basic-block-dispatch module is explicitly an **inventory experiment**,
not a production fallback. [Module](https://github.com/sp00nznet/xboxrecomp/blob/main/tools/recomp/block_dispatch.py).
Do not adopt documentation suggestions to skip corrupted vtables or return
zero: they hide the exact boundary/initialization defects we need to find.

### N64/PPC: use the successful pieces, not unsupported assumptions

N64's source emits local labels for recovered switches, external direct
branches as tail calls only when the target is known, and otherwise rejects
unhandled branches. An unclassified indirect `jr` becomes a function lookup
and return. This does not establish support for arbitrary external interior
labels. [Branch implementation](https://github.com/N64Recomp/N64Recomp/blob/ffb39cdad1da5de07eaaa48bd1db4a89a7986771/src/recompilation.cpp).

XenonAnalyse uses `.pdata` and linked-branch evidence plus curated bounds;
its README acknowledges jump-table/function-boundary gaps. x86 PE32 lacks
equivalent blanket function extents. ABI-qualified register localization is
promising, but D2's unusual register conventions and shared tails require
dataflow proof before copying that optimization.
[Xenon analysis](https://github.com/hedge-dev/XenonRecomp/blob/ddd128bcca99fe8bfbb99bea583c972351fa6ace/XenonAnalyse/function.cpp),
[optimization and limitations](https://github.com/hedge-dev/XenonRecomp/blob/main/README.md).

## 2. LLVM/decompiler tools: what they actually supply

| Project | License / maturity | Concrete adoption and limit |
| --- | --- | --- |
| [rev.ng](https://github.com/revng/revng), [license](https://github.com/revng/revng/blob/develop/LICENSE) | GPL-2.0 core; active framework/research | x86/i386 and PE/COFF supported, with platform maturity varying. Use global code-pointer harvesting, affine range recovery, and isolated-function escape to a root dispatcher. Study, not a C11 library swap. |
| [Remill](https://github.com/lifting-bits/remill), [license](https://github.com/lifting-bits/remill/blob/master/LICENSE) | Apache-2.0; maintained semantics library | Reuse carefully scoped integer/SSE semantics or test cases. Needs external CFG/runtime; arm64 x87 is not exact merely because the lifter accepts instructions. |
| [McSema](https://github.com/lifting-bits/mcsema), [license](https://github.com/lifting-bits/mcsema/blob/master/LICENSE) | AGPL-3.0; archived 2022 | PE/ELF CFG lifting with IDA front end and Remill. Study boundary/ABI recovery; explicitly no exception solution. |
| [Anvill](https://github.com/lifting-bits/anvill), [license](https://github.com/lifting-bits/anvill/blob/master/LICENSE) | **AGPL-3.0**, low recent activity; research components | Remill-based function/type lifting, Z3-assisted jump-table index bounds. Study algorithm; do not label it Apache because Remill is Apache. |
| [Rellic](https://github.com/lifting-bits/rellic), [license](https://github.com/lifting-bits/rellic/blob/master/LICENSE) | Apache-2.0; maintained research tool | LLVM-to-Clang-AST/goto-free C. Optional reading/export experiment; it does not recover PE CFG, guest x87 state or Windows exceptions. |
| [RetDec](https://github.com/avast/retdec), [license](https://github.com/avast/retdec/blob/master/LICENSE) | MIT; established decompiler, repo not archived at check | PE/COFF parsing, type/ABI and switch reading aid. No verified executable C11 port pipeline or guest SEH runtime established. |
| [Ghidra](https://github.com/NationalSecurityAgency/ghidra), [license](https://github.com/NationalSecurityAgency/ghidra/blob/master/LICENSE) | Apache-2.0; mature, already our semantic source | Retain raw P-code. Add instruction-entry/evidence export and focused counterexample fixes; decompiled text is not a faithful runtime substitute. |
| [pcode2c](https://github.com/philzook58/pcode2c) | WIP verification prototype; no explicit code license established in inspected root/pyproject | Raw/low P-code to specialized C for CBMC. Adopt the **translation-validation idea**; no source reuse permission assumed. |
| [ghidrecomp](https://github.com/clearbluejar/ghidrecomp), [license](https://github.com/clearbluejar/ghidrecomp/blob/main/LICENSE) | GPL-3.0; functioning bulk decompiler | Bulk C/header export and call graphs; analysis output, not a solved static execution runtime. Study/tool use only. |
| [reccmp](https://github.com/isledecomp/reccmp), [license](https://github.com/isledecomp/reccmp/blob/master/COPYING) | AGPL-3.0; active MSVC x86 matching-decomp tooling | Compare independently reconstructed functions and vtables; not automatic PE-to-port translation. Useful secondary ABI/layout evidence. |

rev.ng's QEMU→LLVM lifting has **block-level discovery before function
isolation**. Its published strategy keeps a broad root dispatcher and lets
optimized isolated functions escape when an unforeseen transfer occurs.
**Proposal:** preserve our fast native CALL graph, but return a transfer
result to a slow dispatcher when guest EIP/return ownership disagrees. Do
not use native recursion for every shared-tail cycle.
[Root/isolated behavior](https://rev.ng/blog/fuzzing-binaries),
[source overview](https://github.com/revng/revng/blob/develop/docs/Overview.rst).

Anvill's jump-table pass recognizes address computation and dominating
checks, extracts bitvector constraints, and proves conservative signed and
unsigned index bounds before choosing the narrower range. **Proposal:**
start with a lightweight P-code affine tracker for `base + stride*index`,
including sign-extension, subtraction and two-level tables. An SMT pass is
a later escalation, not a required new dependency.
[JumpTableAnalysis](https://github.com/lifting-bits/anvill/blob/9948d26cd993952d6010a59f27a198cbe3c79c1d/lib/Passes/JumpTableAnalysis.cpp).

### Searches that did not establish a new faithful lifter

The **Cpp2C** result is an Unlicense C API wrapper generator for C++ interfaces, not
an x86 lifter. The **IDA2C**-named result is an MIT batch wrapper around
Hex-Rays `decompile_many`; it requires licensed IDA/Hex-Rays and does not
claim guest-state fidelity. [cpp2c](https://github.com/realead/cpp2c),
[cpp2c license](https://github.com/realead/cpp2c/blob/master/LICENSE),
[ida-batch-decompile](https://pypi.org/project/ida-batch-decompile/0.1.0/).
No verified generic tool under either name solved our six pain points.

OpenRCT2 is a released **reverse-engineered reimplementation**, GPL-3.0;
its history of replacing original x86 routines is useful for staged
behavioral comparison, not automated x86-to-C prior art. OpenBW is a
StarCraft engine reimplementation, distinct from notaz's recomp; an explicit
source license was not established in the inspected root/headers.
Devilution/DevilutionX and OpenD2 remain the earlier survey's manual
decomp/reimplementation references; no newly verified automated D2 Win32
static recompilation was established by these searches.
[OpenRCT2 project](https://github.com/OpenRCT2/OpenRCT2),
[OpenRCT2 assembly discussion](https://forums.openrct2.org/topic/2524-rct2-and-assembly/),
[OpenBW](https://github.com/OpenBW/openbw).

## 3. x87: the reusable library is SoftFloat, not a host type

| Source | License / maturity | Concrete technique |
| --- | --- | --- |
| [Berkeley SoftFloat 3e](https://www.jhauser.us/arithmetic/SoftFloat.html), [source/license](https://github.com/ucb-bar/berkeley-softfloat-3/blob/master/COPYING.txt) | BSD-3-Clause; stable C library | `extFloat80_t` arithmetic, comparisons, int/float conversions, precision/rounding controls and sticky exception flags. Best C11 runtime candidate. |
| [FEX](https://github.com/FEX-Emu/FEX), [license](https://github.com/FEX-Emu/FEX/blob/main/LICENSE) | MIT core, BSD SoftFloat subtree; active ARM64 Linux/Windows translation | Explicit `softfloat_state*` plus extFloat80 helpers; separate accurate and reduced-precision paths; x87 stack optimization and instruction fixtures. |
| [box86](https://github.com/ptitSeb/box86), [license](https://github.com/ptitSeb/box86/blob/master/LICENSE) / [box64](https://github.com/ptitSeb/box64), [license](https://github.com/ptitSeb/box64/blob/main/LICENSE) | MIT; mature DBT projects; box86 principally ARM32, box64 ARM64 with newer 32-bit/WoW64 paths | Register/FPU caches, rounding guards, secondary block entries, COSIM. Their fast floating paths are not proof of full extFloat80. |
| [QEMU](https://github.com/qemu/qemu), [license map](https://github.com/qemu/qemu/blob/master/LICENSE) | Mature; mixed GPL/LGPL/SoftFloat/BSD by file | Per-CPU `float_status`, `floatx80`, x87 CW/SW/tags and instruction-specific precision behavior. Study reference; not a blanket BSD library. |
| [Rosetta 2](https://support.apple.com/guide/security/rosetta-2-on-a-mac-with-apple-silicon-secebb113be1/web) | Proprietary, mature x86_64 translator | Closed implementation; useful host comparison environment, no reusable x87 implementation or public complete precision contract established. |
| [rosettax87_jit](https://github.com/Lifeisawful/rosettax87_jit), [license](https://github.com/Lifeisawful/rosettax87_jit/blob/main/LICENSE) | MIT experimental Rosetta extension | x87 tests/benchmarks and alternate ARM64 lowering ideas. Depends on private Rosetta integration/JIT; not our iOS static runtime. README marks its historical Wine environment integration deprecated. |

### Exact adapter contract proposed for D2

Use [SoftFloat's API](https://www.jhauser.us/arithmetic/SoftFloat-3/doc/SoftFloat.html)
for add/sub/mul/div/sqrt and conversions. x87 CW.PC maps **00→32,
10→64, 11→80** in `extF80_roundingPrecision`; those names denote format
precision, whose significands are **24/53/64 bits**. PC=01 is reserved and
needs an explicit policy. CW.RC maps nearest-even/down/up/toward-zero.
Reduced precision still retains the **extended exponent range**: CW=0x027F
does not make x87 identical to binary64. Store/conversion rounding and
integer loads must be handled by their instruction rules, not by rounding
every value after every write.

Upstream state globals can be compiled with `THREAD_LOCAL`; FEX instead
passes an explicit state struct into operations. **Proposal:** favor an
explicit per-`d2r_cpu` state interface, or a TLS adapter that saves/restores
state when callbacks switch CPUs on one host thread.
[Upstream state](https://github.com/ucb-bar/berkeley-softfloat-3/blob/master/source/softfloat_state.c),
[FEX state interface](https://github.com/FEX-Emu/FEX/blob/d58a4e0da26bde9b7bc3f2cb41ec588f4a6d6cb0/External/SoftFloat-3e/include/SoftFloat-3e/softfloat.h).
Never serialize all floating-point operations behind a process lock.

Pack/unpack the guest's **10 bytes** explicitly; a host struct may have
padding and Apple `long double` is not a portable guarantee of x87 format.
Use x86 NaN specialization and test payload selection rather than assuming
generic host NaNs match. SoftFloat flags supply arithmetic exceptions, but
the adapter must separately model x87 denormal-operand status, tag word,
TOP, stack faults/C1, masks/ES, instruction/data pointers, and delayed
delivery at `FWAIT`. SoftFloat does **not** implement x87 transcendental
instructions or the Windows SEH dispatch for an unmasked exception.

FEX wraps SoftFloat 3e basic operations and routes transcendental work
through higher-precision/Cephes paths; its reduced-precision mode is
explicitly an accuracy tradeoff, default disabled in the inspected config.
These are separable candidates: C arithmetic first, separately audited
transcendental implementation and tests later.
[FEX wrappers](https://github.com/FEX-Emu/FEX/blob/d58a4e0da26bde9b7bc3f2cb41ec588f4a6d6cb0/FEXCore/Source/Common/SoftFloat.h),
[configuration](https://github.com/FEX-Emu/FEX/blob/main/FEXCore/Source/Interface/Config/Config.json.in).

QEMU demonstrates that loads such as FILD temporarily use full precision
and then restore arithmetic precision. Its x87 helper file is **LGPL-2.1+**;
`fpu/softfloat.c` declares a mixture including GPL contributions and older
SoftFloat terms. Use Berkeley 3e directly for the shipped candidate and
QEMU for behavioral study/oracle comparison.
[FPU helpers](https://github.com/qemu/qemu/blob/master/target/i386/tcg/fpu_helper.c),
[SoftFloat file notice](https://github.com/qemu/qemu/blob/master/fpu/softfloat.c).

## 4. SEH, TEB and threading: Windows semantics and host lifetime

| Source | License / maturity | Adoptable technique; remaining gap |
| --- | --- | --- |
| [Wine](https://github.com/wine-mirror/wine), [license](https://github.com/wine-mirror/wine/blob/master/LICENSE) | LGPL-2.1-or-later; mature Windows compatibility | x86 registration-chain dispatch, exception dispositions, global/local unwinding, `_except_handler3/4`, C++ EH state tables, per-thread TEB. Study algorithms; host assembly/helpers cannot execute guest handlers in our arena unchanged. |
| [Hangover](https://github.com/AndreRH/hangover) | LGPL-2.1 project, emulator dependencies separately licensed; active | Executes application ISA under emulator DLLs while Wine syscalls run natively. WoW64 guest/native context boundaries and per-thread state are relevant; not a static C11 library. |
| [recomp-kit SEH](https://github.com/veritr1x/recomp-kit/blob/main/runtime/seh.cpp) | MIT; implemented checkpoint/runtime tests, limited scope | Arena exception/context records, bounded/cycle-checked FS chain, thread-local checkpoint ownership, callback levels and orphan/adopt handling. Primarily Delphi landing support; full MSVC 3/4/C++ EH not established. |
| [FEX PE/Wine integration](https://github.com/FEX-Emu/FEX) / [box64 exception bridge](https://github.com/ptitSeb/box64/blob/main/wine/box64ec/box64ec_exception.c) | MIT emulator cores; Wine interfaces separate | Translate host faults/context to guest state and dispatch through Wine. ARM64EC path is not proof of x86-32 SEH support; inspect WoW64 counterpart before adaptation. |

Wine's i386 implementation searches each registration, invokes the handler
with a Windows exception record and CONTEXT, and interprets the disposition;
unwind is a distinct phase. FS/TIB's stack bounds validate frames. **Proposal:**
our memory/CPU traps should create guest exception records and enter this
protocol synchronously. Do not rely on host SIGSEGV to stand in for an x86
fault: LOADER deliberately checks arena accesses before host faults.
[Wine i386 dispatcher](https://github.com/wine-mirror/wine/blob/master/dlls/ntdll/signal_i386.c),
[host signal boundary](https://github.com/wine-mirror/wine/blob/master/dlls/ntdll/unix/signal_i386.c).

For MSVC, scope tables associate enclosing try levels, filters and handlers;
unwind executes intervening finally blocks. Handler4 decodes its scope-table
pointer using the security cookie, with -2 termination distinct from the
older -1 convention. The inspected Wine handler4 has a **cookie-validation
FIXME**, so it is not evidence that all /GS validation is solved. C++ EH
adds state/unwind maps, type matching and catch-object cleanup.
[Wine CRT handler source](https://github.com/wine-mirror/wine/blob/master/dlls/msvcrt/except_i386.c).
Inventory the **actual static VS2005 CRT helpers** in our image rather than
assuming the older survey's VC6-only model applies.

The other half is host control flow. A resumed guest CONTEXT cannot return
through arbitrary abandoned native C callers. recomp-kit records checkpoints
in the live establishing function and transfers ownership when a helper
returns. This avoids a `setjmp` environment pointing into a dead host frame.
**Proposal:** combine live-frame checkpoints or an explicit transfer-result
loop with block-entry dispatch, then run guest cleanup funclets before
resuming the landing. [Checkpoint API](https://github.com/veritr1x/recomp-kit/blob/main/runtime/seh.h),
[landing tests](https://github.com/veritr1x/recomp-kit/blob/main/runtime/tests/seh_tests.cpp).
Keep longjmp paths free of C++ objects requiring destruction; in C11, keep
state that survives longjmp in the CPU/runtime, not modified non-volatile
automatic locals whose values become indeterminate.

TEB fields remain **32-bit guest values in the arena**. Thread start must
install a distinct guest stack, FS base, SEH head, TEB self/PEB/TLS pointers,
LastError, and floating-point state before executing callbacks. Host TLS
selects the context; FS:[0] must not become one process-global chain.
[TEB layout reference](https://github.com/wine-mirror/wine/blob/master/include/winternl.h).
Keep the existing LOADER address map and winshim pthread contract. Wine's
TEB is an ABI reference, not permission to remap the project.

recomp-kit schedules guest threads **cooperatively**, with separate CPU,
stack and TEB; Hangover/FEX/box paths translate threaded apps using native
host facilities. These are alternative semantics, not interchangeable
implementations. [Cooperative scheduler](https://github.com/veritr1x/recomp-kit/blob/main/runtime/kernel32.cpp),
[Hangover architecture](https://github.com/AndreRH/hangover/blob/master/README.md).
For our pthread design, ARM memory ordering and **C11 data races** require
separate treatment: hardware fences alone do not define concurrent ordinary
C loads/stores. Preserve locked-operation ordering and determine a coherent
guest-memory access policy before enabling aggressive compiler caching.

## 5. Differential testing and performance

[Unicorn](https://github.com/unicorn-engine/unicorn) is a mature **GPL-2.0**
CPU library ([license](https://github.com/unicorn-engine/unicorn/blob/master/COPYING));
keep it in offline validation as already designed. Its public API offers
context save/restore, code/block/memory hooks and invalid-memory callbacks.
**Proposal:** snapshot a fully seeded CPU+mapped-memory baseline, replay
deterministic imports, collect dirty pages/writes, and compare transitions
at guest instruction boundaries. CPU-context restore alone does not restore
guest memory. Stop budgets and exception outcomes must match.
[API](https://github.com/unicorn-engine/unicorn/blob/master/include/unicorn/unicorn.h),
[samples](https://github.com/unicorn-engine/unicorn/blob/master/samples/sample_x86.c).

Unicorn and QEMU share ancestry; agreement with Unicorn cannot independently
validate every QEMU floating-point corner. Add hardware i386 snippets under
an x86 process/Wine/remote runner for x87 flags, CW modes, special encodings,
and nonlocal returns. xboxrecomp's conformance suite compares original
instructions with compiled output and includes negative controls.
[Conformance protocol](https://github.com/sp00nznet/xboxrecomp/blob/main/docs/technical/conformance-testing.md).
FEX's large assembly fixture tree and box64's COSIM modes offer additional
**MIT** cases/ideas; do not treat a compiler-only unit test as ISA evidence.
[FEX fixtures](https://github.com/FEX-Emu/FEX/tree/main/unittests/ASM/X87),
[box64 COSIM/configuration](https://github.com/ptitSeb/box64/blob/main/docs/USAGE.md).

For -O1 performance, profile **guest memory checks, CPU-file traffic,
indirect lookup, compilation size and libm/softfloat** separately.
Proposals, ordered to avoid invalid ABI assumptions:

1. Inline guarded load/store common paths with one full-span validation and
   a cold precise trap path; preserve 4 KiB semantics on 16 KiB hosts.
2. Scalarize byte-array register aliases into typed SSA/local values only
   where liveness/aliasing proves it safe; spill at calls, unknown transfers,
   faults, hooks and callbacks. Do not localize EBP/ESP by ABI folklore.
3. At hot indirect sites, compare one/few frequent VAs and take direct calls;
   retain the full dispatcher for every other target. Use small per-site
   caches or a two-level sparse map before a huge byte-address dense table.
4. Optimize x87 stack movements within a block while preserving TOP/tags
   and materializing architectural state at exits. FEX already has a
   dedicated stack pass. [FEX x87 pass](https://github.com/FEX-Emu/FEX/blob/main/FEXCore/Source/Interface/IR/Passes/x87StackOptimizationPass.cpp).
5. Compare -O1/-O2 and selective inlining using the same differential corpus
   and a real chain benchmark. No payoff estimate below is a D2 measurement.

Box64 documents secondary entries and a sparse multilevel jump table for
memory savings. Adopt the **address-to-entry data structure**, not its JIT
or Linux loader. Its floating-point/rounding modes are explicit accuracy
choices and must not silently define D2 fidelity.
[Compile options](https://github.com/ptitSeb/box64/blob/main/docs/COMPILE.md),
[FPU conversion helpers](https://github.com/ptitSeb/box64/blob/main/src/emu/x87emu_private.c).

## 6. Academic techniques, with source direction made explicit

| Work / primary source | Artifact/license/maturity | Technique and D2 use |
| --- | --- | --- |
| [Jump-target identification, CASES 2016](https://rev.ng/downloads/cases-2016-paper.pdf) | Published research; implementation in GPL rev.ng lineage | Global data harvesting + Simple Expression Tracker + Offset Shifted Range Analysis, iterated to a fixed point. Track `offset + scale*bounded_index` to enumerate tables. Evaluated ARM/MIPS/x86-64; not a Windows SEH solution. |
| [rev.ng CFG/function boundaries, CC 2017](https://rev.ng/downloads/cc-2017-paper.pdf) | Published framework paper; GPL core artifact | Infer function boundaries from lifted control flow and state use, not prologue patterns alone. Use to guide block ownership/evidence, especially shared tails. |
| [Performance, Correctness, Exceptions: Pick Three, BAR 2019](https://rev.ng/downloads/bar-2019-paper.pdf) | Published prototype/rev.ng artifacts; GPL lineage | Fast isolated functions plus broad root dispatch, with portable host unwinding for unexpected transfers. This is **translator escape**, not implementation of Windows guest SEH. |
| [LLBT, 2012](https://scholar.nycu.edu.tw/en/publications/llbt-an-llvm-based-static-binary-translator/) / [ARM retargetable translator, 2014](https://ir.lib.nycu.edu.tw/bitstream/11536/25095/1/000341066600004.pdf) | Published prototypes; reusable source/license not established | **ARM source → other ISAs**, not x86→ARM. Compact address maps and code-discovery techniques are relevant; reported benchmark gains cannot predict D2 performance. |
| [EFACT, 2024](https://arxiv.org/abs/2405.09132) | Research prototype; source license not established in this task | External signature/type completion for cross-ISA lifting. Apply principle to ABI-contract completeness, not as a replacement for our measured Win32 catalogue. |
| [Elevator, May 2026](https://arxiv.org/abs/2605.08419) | New preprint, x86-64→AArch64; code license not established | Translate all feasible byte interpretations using ISA-derived tiles, prune abnormal paths. Completeness costs large code expansion. Possible last-resort strategy for stubborn overlapping-decode islands. |
| [No Bit Left Behind, September 2026](https://arxiv.org/abs/2609.16423) | New preprint/prototype x86-64→LLVM→AArch64; code license not established | Superset CFG with every byte offset a potential entry; unresolved branches become dispatch lookups. Research direction, not a verified PE32 Win32 game tool. |

Paper publication dates above are the papers' dates, not search-engine crawl
dates. No academic source examined establishes all of **PE32 ABI + x87 +
MSVC SEH + native arm64 game boot**. Our immediate adaptation should be
bounded range recovery and proven alternate entries, not full-image
brute-force lifting.

## 7. Proposed control-transfer contract

This is the highest-value synthesis of the inspected projects, not a request
to replace the native call graph everywhere:

- Keep guest addresses canonical in memory/vtables; lookup returns native
  entry metadata rather than rewriting guest pointers to host pointers.
- Record instruction/block addresses separately from callable function
  starts, with ownership and provenance. A function may have several legal
  entries and shared blocks may need region-level ownership.
- A CALL pushes a guest return and may use a native call. JMP/fallthrough
  transfers **do not** push another guest return or marshal a new ABI frame.
- In-body transfers use labels. Proven external interior transfers enter
  a resumable owner/region at that address, without running its prologue.
- Each native frame records the expected guest return. A mismatched RET,
  nonlocal continuation or SEH landing propagates a transfer request to
  the frame that can resume it, or to a central iterative dispatcher.
  Unbounded tail cycles cannot consume unbounded host stack.
- Preserve explicit fallthrough even after a presumed noreturn call unless
  impossibility is established. Keep NOP-gap proof distinct from missing
  decoded code and overlapping instruction streams.
- Unknown targets record evidence then trap; offline trace→curate→re-export
  is the fallback. There is no requirement for a runtime JIT/interpreter.
- Before local-register optimization, prove state initialization at every
  alternate entry, instruction-temporary definitions, caller-visible
  flags, and exception/callback spill points.

Acceptance should include synthetic **cross-owner shared tail, interior
CALL, jump-table interior target, returning presumed-noreturn callee,
RET-to-other-continuation, tail-cycle, and SEH filter/landing** cases. Run
them as multi-function chains, not only under DIFFTEST's external-callee
doubles, which intentionally stop or stub many of these transfers.

## 8. Verification and scope

This deliverable is research and metadata; no lifter/runtime behavior was
changed, no third-party game was built, and no speedup was measured. Both
owned files contain original summaries/facts/URLs only. Research verification
parses TOML, checks IDs/required fields/ranks, and checks Markdown links to
local files. Repository checks and their actual results are reported in the
agent's FLEET-format final message. Reference snapshots and verification
logs are ignored under `reference/recomp-tooling/`.

Reproduce the metadata checks from the repo root:

```sh
python3 - <<'PY'
import pathlib, re, tomllib
p = pathlib.Path('metadata/prior-art/recomp-tooling.toml')
d = tomllib.loads(p.read_text())
projects, recs = d['project'], d['recommendation']
ids = [x['id'] for x in projects]
assert len(ids) == len(set(ids)) == 40
required = ('name', 'url', 'license', 'license_url', 'maturity', 'reuse',
            'evidence', 'mid_function', 'indirect', 'x87', 'seh',
            'teb_fs', 'threading', 'performance', 'limitations', 'sources')
assert all(all(x.get(k) for k in required) for x in projects)
assert [x['rank'] for x in recs] == list(range(1, 12))
assert all(set(x['projects']) <= set(ids) for x in recs)
md = pathlib.Path(d['report'])
links = re.findall(r'\]\(([^)]+)\)', md.read_text())
local = [x for x in links if not x.startswith(('https://', 'http://', '#'))]
assert all((md.parent / x).exists() for x in local)
print(f'recomp-tooling: PASS ({len(projects)} projects, '
      f'{len(recs)} ranked recommendations, {len(local)} local links)')
PY
python3 tools/repo_guard.py tree
make poc test runtime
```

Actual check outputs on 2026-10-07:

```text
recomp-tooling: PASS (40 projects, 11 ranked recommendations, 7 local links)
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

The first full make invocation exited 2: boot-runner's
`test_timeout_reports_progress` saw zero retained calls instead of 63/64.
An isolated rerun passed (`Ran 1 test in 3.236s`, `OK`); separate
`make runtime` exited 0. The second complete `make poc test runtime` exited
0, including that same boot test (`Ran 12 tests in 17.450s`, `OK`) and
`runtime winshim: PASS`. This is an observed timing-sensitive failure,
not an asserted diagnosis or a repaired test. Logs:
`reference/recomp-tooling/project-verify.log`, `boot-timeout-recheck.log`,
`runtime-verify.log`, and `project-verify-recheck.log`.

## 9. Ranked adoption list

Effort is an engineering estimate for a focused implementation plus
synthetic acceptance, excluding whole-game debugging. Payoff is expected,
not measured. Dependencies: transfer correctness precedes general SEH;
register localization follows entry-state proof.

| Rank | Technique → reference | Pain point | Effort | Expected payoff |
| --- | --- | --- | --- | --- |
| 1 | Alternate-entry/continuation registry + resumable transfer results → recomp-kit, rev.ng | Shared tails, body-interior jumps, noreturn fallthrough, nonlocal RET | 4–10 engineer-days | Very high: removes the entry-only-dispatch correctness ceiling; enables SEH landings. |
| 2 | Cumulative indirect-site telemetry + evidence-filtered static seeds → xboxrecomp | Vtables, callbacks, missing code and tables | 2–4 days | Very high: turns startup misses into reproducible recovery work; no runtime translation needed. |
| 3 | Per-context Berkeley SoftFloat 3e extFloat80 adapter → Berkeley/FEX | x87 precision, exponent range, rounding and sticky exceptions | 4–8 days basic arithmetic/conversions; 2–4 weeks broader x87 state/transcendentals | High: removes demonstrated fidelity gaps; exact slow baseline enables later measured fast paths. |
| 4 | Affine/range table recovery + checked switch with generic fallback → rev.ng SET/OSRA, Anvill | Unresolved indirect JMPs, compact/two-level tables | 3–7 days first patterns; more for SMT | High: recovers many tables without brittle opcode-only recognition. |
| 5 | Proof-qualified coalescence and explicit ownership/evidence → xboxrecomp/SRW | False function splits, shared tails, overlapping decode | 2–5 days | High: avoids recursive fragments and preserves true callbacks; complements rank 1. |
| 6 | Inline arena-check fast path + profile-driven register scalarization → Xenon/FEX | -O1 helper/CPU-file overhead | 3–8 days prototype; only after baseline profiles | Medium/high: potentially major hot-loop gains, constrained by aliasing/trap semantics. |
| 7 | Guest SEH protocol + live host checkpoints + funclet dispatch → Wine/recomp-kit | FS chain, handler3/4, C++ EH/nonlocal unwind | 2–4 weeks for observed SEH subset; additional weeks for full C++ EH | High correctness; staged after actual helper inventory and rank 1. |
| 8 | Per-thread ABI lifecycle and memory-order/data-race audit → Wine/FEX/Hangover | TEB/FS/TLS, threads, callbacks, LOCK | 3–6 days audit/fixtures; implementation depends on findings | High reliability; existing runtime already provides much of lifecycle. |
| 9 | Hardware-backed x87/control-transfer corpus + negative controls → xboxrecomp/FEX | Oracle blind spots and chain coverage | 2–5 days infrastructure | High confidence; independent of QEMU-family agreement. |
| 10 | Site-specialized indirect calls + sparse entry map → box64, trace-guided translation | Dispatch cost at -O1 | 1–3 days once measured hot sites exist | Medium; fallback remains complete, improvement depends on hit rates. |
| 11 | Superset byte-entry lifting for isolated problematic regions → Elevator/No Bit Left Behind | Irreducible overlapping decode/missing targets | 1–2 weeks experiment | Uncertain; substantial code-size/build-time cost. Reserve for cases ordinary recovery cannot settle. |
