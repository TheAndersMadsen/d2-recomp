# LIFTER — Ghidra P-code → C11, whole-game build, dispatcher

Status: **whole-game build and selected M1 chains demonstrated** (agent
`lifter-owner`, 2026-10-07): the whole
1.14b `Game.exe` (seeded export, 13,226 functions + 127 thunks) lifts,
compiles with zero errors/warnings and links into `libgame114b.a`; chains of
real lifted functions run natively, call through the IAT into deterministic
import test doubles, and match a Unicorn run of the original x86 byte-for-byte
within the compared output (§10). Production Winshim APIs are tested
separately; this proof does not establish Winshim fidelity or CRT-to-menu boot.

Files: `tools/recomp/pcodelift.py` (lifter), `tools/recomp/build_game.py`
(whole-game build + M1 proof), `runtime/{include/d2r,src}/cpu.*` (CPU
context + helpers), `runtime/{include/d2r,src}/dispatch.*` (dispatcher,
shim marshaling, thread entry). Tests: `tools/recomp/test_pcodelift.py`,
`runtime/src/cpu_test.c`, `runtime/src/dispatch_test.c`.

---

## 1. Execution model

One C function per recovered Ghidra function: `void f_00401010(d2r_cpu *c);`

* **Register file** = `c->reg[0x2000]`, indexed by Ghidra x86:LE:32
  register-space offsets (as used by Game.exe): GPRs 0x00–0x1F (AL/AH/AX/EAX
  aliasing is byte ranges), segment selectors 0x100–0x10B, **`FS_OFFSET`
  0x110** (fs:[x] = `LOAD [FS_OFFSET + x]` — the thread's TEB linear
  address goes here), flags as 1-byte registers CF 0x200 PF 0x202 AF 0x204
  ZF 0x206 SF 0x207 DF 0x20A OF 0x20B, packed `eflags` 0x280, EIP 0x284;
  x87 C0–C3 0x1090–0x1093, MXCSR 0x1094, FPUControlWord 0x10A0,
  FPUStatusWord 0x10A2, ST0–ST7 10-byte at 0x1100 + 16·i; XMM0–7 16-byte at
  0x1200 + 0x40·i. Lifter-private: x87 TOP at 0x1F00 (§3). Helpers in
  `cpu.h` are `static inline` with constant sizes so `-O1` folds them into
  plain loads/stores (memcpy on a little-endian host, enforced).
* **ram space** → the guarded arena via `d2r_load/d2r_store` (1/2/4/8) and
  `d2r_load128/d2r_store128` (9–16 bytes); every access carries the original
  pc. Multi-part accesses validate the whole span first: an access that
  would wrap past 0xFFFFFFFF traps instead of touching low memory.
* **unique space** → a per-function `uint8_t u[N]`. Ghidra's sparse unique
  offsets are packed densely by *overlap cluster*: Sleigh can emit a
  narrower varnode at offset+k aliasing a wider one, and cluster packing
  keeps every intra-cluster offset, so aliasing is exact.
* **Emulated stack, native call graph**: raw p-code already contains the
  push/pop of return addresses; `CALL` is a native C call, `RETURN` is
  `return;` (EIP holds the popped return address — `d2r_call_guest` checks
  it against its sentinel to catch stack imbalance).
* **Value types**: varnodes ≤ 8 bytes are `uint64_t` expressions, 9–16 bytes
  `d2r_u128` (`unsigned __int128`, available on every gcc/clang 64-bit
  target we ship). Floats are those bit patterns: 4 = IEEE single, 8 =
  double, 10 = x87 extended.

## 2. Control flow

* Labels are emitted only for referenced op indices (`L<pc>_<seq>`).
* **P-code-relative BRANCH/CBRANCH** (const destination): op index =
  *current op + sign-extended constant*, within the current instruction
  (Ghidra `emulate.cc executeBranch`); exactly one past the instruction's
  last op means "fall through to the next instruction". (DT-001; the M1
  draft used `current + 1 + const` — wrong.)
* **Fall-through out of the body** (DT-003): after the last op of every
  instruction that does not end in BRANCH/BRANCHIND/RETURN, if the next
  listed op is not the instruction's `next`, the lifter emits an explicit
  transfer: `goto` if `next` is in the body, a tail call if it is a lifted
  entry, else `d2r_dispatch(next)` (loud trap if nothing is there). Gaps
  that the image bytes prove to be NOP padding (0x90, 66 90, 0F 1F /0,
  `mov r,r`, `lea r,[r+0]`) fall through silently; this needs
  `Module.code_reader` (build_game sets it from the PE; without it the
  lifter conservatively transfers). Covers Ghidra's wrong "noreturn" guesses:
  if such a call returns, control continues at the real successor.
  Seeded Game.exe: 257 such edges.
* **Entry not lowest address** (DT-002): the function starts with
  `goto <entry label>`; an entry outside the body traps.
* `CALL ram:X` → `f_X(c);` if lifted, else `d2r_call_extern` (table, then
  the dispatcher's resolver). `CALLIND` / unresolved `BRANCHIND` →
  `d2r_dispatch`. BRANCHIND with recovered jump tables → `switch`; targets
  outside the table still go through `d2r_dispatch` (tables can be
  incomplete), never a silent miss.

## 3. Op coverage and synthesized state

Every op of the x86:LE:32 raw stream lifts. Through wave 93 the software
interrupts were the exception (seeded 1.14b Game.exe: 3,582,701 of 3,582,720
ops; the other 19 were `INT3` / `INT 6` = `swi` CALLOTHERs, trapped by the
lifter). Since wave 94 they are lowered too — the exception is raised by the
runtime when the instruction executes — and the 1.14d corpus lifts
3,800,882 of 3,800,882 ops with 0 hooked and 0 trapped; see
[Software interrupts and privileged ops](#software-interrupts-and-privileged-ops-wave-94).

| family | notes |
|---|---|
| integer | widths 1–16; shift **count may have any width** (DT-005: `shl r32, cl`, `shld`); count ≥ width → 0 / sign fill; div by zero traps; `INT_MIN/-1` wraps; 16-byte SDIV/SREM/SLESS/SRIGHT trap (absent in Game.exe) |
| PIECE/SUBPIECE/ZEXT/SEXT | to/from 128-bit (`d2r_sext128`), const positions folded |
| float 4/8 | C float/double; **x86 NaN rules** via `d2r_farith32/64`: NaN result takes the first NaN operand quieted, else the negative "indefinite" NaN (DT-011; arm64 would give +NaN) |
| x87 (10-byte) | computed in **double** = the 53-bit precision control Windows runs with (`d2r_f80_to_d`/`d2r_d_to_f80`, pure integer, round-to-nearest-even). `ROUND` on x87 honours FPUControlWord.RC (FRNDINT, FIST — `_ftol`'s chop mode works); SSE `ROUND`/`cvt*2si` honour MXCSR.RC. Exponent range beyond double and 64-bit precision control are not modelled |
| CALLOTHER | ids named from Ghidra 12.1.4's x86 userop table (`X87_USEROPS`, `X86_USEROPS`): `LOCK`/`UNLOCK` → process spinlock (`d2r_lock_begin/end`); `cpuid_*` → `d2r_cpuid` (pointer to a {EAX,EBX,EDX,ECX} block at `D2R_CPUID_PAGE` 0x7FFE1000; reports GenuineIntel family 6 with FPU/TSC/CX8/CMOV only — no MMX/SSE, so the CRT takes scalar paths, BOOT.md §1); `rdtsc` → monotonic ns; `f2xm1 fsin fcos fptan fpatan fscale log2` → libm/`d2r_fscale`; `swi` → `d2r_interrupt` (guest exception raised at run time), `in`/`out` → `d2r_privileged`, `segment` → flat/TEB-relative address (all three: wave 94, section below); unknown → `d2r_callother` hook |
| eflags | writes of packed `eflags` OR in reserved bit 1 (DT-007, pushfd) |
| AF | Sleigh never writes AF. The lifter derives it where architectural: from the operands of INT_CARRY→CF / INT_SCARRY,INT_SBORROW→OF (add/sub/cmp/inc/dec/neg), and AF=0 where OF is cleared by a constant (and/or/xor/test). Makes pushfd/lahf exact |
| x87 TOP | Ghidra rotates ST0..ST7 instead of moving TOP and never writes TOP into FPUStatusWord (`fcom` even overwrites the word with C-bits only). The lifter keeps TOP at reg 0x1F00: a complete push rotation (ST7←ST6…ST1←ST0) decrements, a complete pop rotation (ST0←ST1…ST6←ST7) increments, a constant or LOAD write of FPUStatusWord (FINIT, FLDENV/FRSTOR) sets it; every FPUStatusWord read splices it in (`d2r_x87_sw`) (DT-010) |
| INDIRECT | copy of input 0 |
| PCODEFAIL | trap + return |

Constant folding of pure integer ops over const inputs avoids
always-false unsigned compares (`-Wtype-limits`).

## 4. Lifter outputs (stand-alone use)

```
pcodelift.py INPUT -o OUT.c                  # single library TU
pcodelift.py INPUT -o DIR/ [--chunk N]       # lifted*.c + targets.c
pcodelift.py INPUT -o DIR/ --image PE --entry VA [--result VA --expect N]
                                             # + image.c + main.c harness
```

`--report FILE` writes per-function lifted/hooked/trapped counts. The
whole-game build does not use this CLI; see §8.

## 5. Verification

* `python3 tools/recomp/test_pcodelift.py` — 172 synthetic cases, each a tiny
  p-code function lifted, compiled `-Werror -Wall -Wextra -O1`, run, and
  checked against Python reference semantics; plus 6 trap binaries (each
  asserting its exact trap message), JSONL loading, and fib end-to-end.
  Includes a regression case per diff-oracle bug (table below) and
  negative-controlled NOP-gap / fall-through / x87 userop cases.
* `make test-recomp` — the above + Codex's `test_pcodelift_regressions.py`
  (1,496 native samples, -O0 and -O1/UBSan).
* `python3 tools/recomp/difftest/repros.py` — diff-oracle's synthetic repro
  per root cause (16/16 pass).
* `cpu_test` / `dispatch_test` in `make runtime` (ASan/UBSan clean).

### Diff-oracle bugs fixed (tools/recomp/difftest/known.py ids)

| id | bug | fix | regression case |
|---|---|---|---|
| DT-001 | relative branch one op too far | `current + sext(const)` | `BRANCH rel +2…`, `CBRANCH rel…` |
| DT-002 | execution starts at lowest body address | entry goto | `DT-R5 …` |
| DT-003 | fall-through past body returns | explicit transfer / NOP proof | `DT-R4 …`, `DT-R4b …`, `NOP gap …` |
| DT-004 | register file ends at 0x1000 | 0x2000 file | `DT-R6 …` |
| DT-005 | mixed-width shift traps | any count width | `DT-R3 …` |
| DT-006 | LOCK/UNLOCK trap | spinlock bracket | `DT-R7 …` |
| DT-007 | pushfd: bit 1 / stale AF | eflags \| 2, AF synthesis | `DT-007 …` (2 cases) |
| DT-008 | x87 80-bit arithmetic | f80 via double | `x87 …` (4 cases) |
| DT-009 | rdtsc / cpuid trap | runtime userops | cpu_test |
| DT-010 | x87 TOP not in FPUStatusWord | hidden TOP + splice | `DT-010 …` (2 cases) |
| DT-011 | host default NaN | x86 NaN rules | `DT-011 …` |

Difftest status (`run.py --only-failed build/difftest/full/report.json`,
the 13 non-passing functions of diff-oracle's post-fix whole-game sweep):
10 now pass; 2 fail — one is the x87 **exception sticky bits** (ZE after a
divide by zero shows in `fnstsw`; not modelled, open) and one is HL-004 (a
harness limitation); 1 inconclusive (HL-003).

Regression sample with the final tree (`run.py --funcs leaf:1500,nonleaf:1000
--seeds 4`): 2,498 pass + 1 pass-prefix, 0 lift-trap; the one failure
(0x40C240, `lock cmpxchg8b`) was a harness deadlock — a memory trap unwound
out of a LOCK bracket and left the spinlock held for the next seed. Fixed in
the runtime (owner-aware lock, released by `d2r_trap`; wrap-around accesses
fault through the arena's memory-trap hook like any other bad access); it
now passes 8/8 seeds.

## 6. Whole-game results

`python3 tools/recomp/build_game.py` on the canonical export
(`build/ghidra/game114b_*`, promoted to the relocation-seeded set by
`tools/ghidra/seed_functions.py`, BOOT.md §0):

```
lift: 13226 functions + 127 thunks -> 67 shards (200/TU)
coverage: 3582701/3582720 ops lifted (99.999%), 0 hooked, 19 trapped in 19 functions
trap reasons: INT6-swi=16, INT3-swi=3
fall-through edges leaving a body: 257
compile: 70 TUs, 0 errors, 0 warnings, wall 57.7 s (clang -O1, 8 jobs)
archive: build/game/libgame114b.a (51.0 MB)
```

The pre-promotion stock 10,445-function export also built clean (53 TUs,
0 errors/warnings) but misses 63/65 static initializers, WndProc and
launcher callbacks (BOOT.md); it is only reachable via `--pcode/--meta`.

## 7. Known limits / next steps

* x87 uses a double-backed approximation: no complete exception flags/tag
  word, extended exponent range or extended-significand arithmetic. The
  independent acceptance driver passes 411 supported samples per build
  and retains eight demonstrated fidelity gaps. Gameplay equivalence has
  not been established; see [X87_VERIFICATION.md](X87_VERIFICATION.md).
* AF is exact for add/sub/cmp/inc/dec/neg/logic; adc/sbb (carry-in) and
  shifts/mul leave AF unchanged (undefined on hardware for the latter).
* 16-byte signed ops trap (none in the recovered Game.exe export). The
  CPUID profile advertises reduced SIMD support; actual startup still needs
  execution tests to establish which paths run.
* 257 fall-out edges dispatch to addresses that are usually not function
  entries (Ghidra noreturn guesses); they trap loudly with the nearest
  function if a "noreturn" call ever returns.
* Emitted C is helper-heavy but `-O1` folds the inline helpers; guest
  memory accesses stay out-of-line (shadow-page checks).

## 8. Whole-game build (`tools/recomp/build_game.py`)

```
python3 tools/recomp/build_game.py              # lift + compile + archive
python3 tools/recomp/build_game.py --proof      # + M1 proof (§10)
python3 tools/recomp/build_game.py --proof-only # proof against existing lib
python3 tools/recomp/build_game.py --lift-only | --per-tu N | -j N | --pcode F --meta F
```

Steps: load the JSONL (canonical `build/ghidra/game114b_pcode.jsonl`, else
`build/boot/seeded_pcode.jsonl`), give the lifter the PE as code
view; synthesize Ghidra **thunk functions** that the exporter skips (`jmp
[IAT]` → dispatch through the slot, `jmp rel32` → tail call; 127 in the
seeded meta); lift in forked workers into `build/game/src/game_NNN.c`
(200 functions/TU, shared `game_protos.h`), `game_thunks.c`, `targets.c`
(`g_d2r_targets[]`, sorted, for `d2r_find_target`) and `contracts.c`
(`g_d2r_import_contracts[]` from `metadata/win32-import-contracts.json`);
compile in parallel with `-std=c11 -O1 -fno-strict-aliasing -Wall -Wextra`
(clang preferred, `$CC` honoured as an executable path); `ar` into
`build/game/libgame114b.a`; report in `build/game/build_report.json`.

Generated files must resolve under this worktree's ignored `build/`.
`--out` accepts absolute paths or paths relative to the invoking directory;
inputs are also normalized before subprocesses run from the repository root.
Traversal and existing directory/file symlinks that escape `build/` fail
before the affected write. Required P-code, metadata, PE image and import
contracts must be regular files; missing inputs return a nonzero exit code.
A custom `--pcode` requires an explicit matching `--meta`.
`--proof-only` also fails when the existing archive or image is missing.

Object-cache manifests bind source content, compiler invocation and resolved
executable content, version/target/search-directory probes, flags, include
paths and compilation-related environment variables. Compiler dependency
files include system and project headers; cache reuse re-scans includes and
hashes their contents and resolved paths, catching transitive changes,
retargeted symlinks and newly added headers that change include resolution.
The cached object itself must match its recorded hash. Build provenance
records input/tool hashes, compiler identity, flags and the resulting archive
hash. This is local build provenance, without an authenticity signature.

`python3 tools/recomp/test_build_game.py` exercises a one-function synthetic
PE/P-code build, relative paths, confinement and existing symlinks, mandatory
inputs, compiler/header/object cache invalidation, and proof failure handling.
It uses real host compilation for build/cache checks and subprocess doubles
for proof orchestration; no private game inputs or Unicorn are needed.

## 9. Dispatcher and runtime contract (`d2r/dispatch.h`)

Process wiring (shell / proof harness):

```c
d2r_dispatch_init(mem, g_d2r_targets, g_d2r_target_count); /* table + resolver */
d2r_pe_load(mem, bytes, len, 0, &img);  d2r_dispatch_add_image(img);
d2r_dispatch_set_contracts(g_d2r_import_contracts, g_d2r_import_contract_count);
d2r_register_shim("KERNEL32.dll", "GetTickCount", fn, 0, D2R_CONV_STDCALL);
d2r_thread_setup_main(&cpu, mem);       /* stack 0x200000-0x300000, TEB/PEB */
eax = d2r_call_guest(&cpu, entry, args, nargs);
```

* `d2r_dispatch`/`d2r_call_extern` (cpu.c) binary-search the table; misses
  go to the resolver installed by `d2r_dispatch_init`.
* **IAT thunks** (0xFFF00000 + 16·n): resolved per image with
  `d2r_pe_thunk_lookup`, bound lazily (atomic cache for concurrent reads) to the
  registered shim by DLL (case-insensitive) + name or ordinal. Marshaling =
  the x86 callee it replaces: `args[i]` = guest `[ESP+4+4i]`, result → EAX,
  return address → EIP, ESP += 4 + callee-pop bytes.
  Initialization, image/contract changes, registration/replacement and reset
  require external serialization with guest execution. Concurrent calls use
  frozen tables; all referenced storage must survive until workers finish.
* **Shim signature**: `uint32_t fn(d2r_cpu *c, const uint32_t *args)`;
  `nargs` = number of stack **dwords** (contract `stack_bytes`/4 —
  PtInRect is 2 parameters but 3 dwords); cdecl varargs read extras with
  `d2r_shim_arg(c, i)`; `d2r_current_cpu()` gives the thread's context.
* **Contracts** (`d2r_dispatch_set_contracts`): with the catalogue
  installed, callee-pop bytes come from the contract (`stack_bytes` for
  stdcall, 0 for cdecl incl. `wsprintfA`); an import with no contract or an
  unknown convention traps; a registration whose convention or dword count
  disagrees with the contract traps at first use.
* **Unknown targets** trap with full context, e.g.
  `import KERNEL32.dll!Sleep (thunk 0xfff00020) has no registered shim;
  called from f_00401400` or `unresolved control transfer to 0x00401234
  (f_00401200+0x34, not an entry) from 0x00401004 (f_00401000+0x4, …)`.
* **Threads — contract with winshim** (`d2r/winshim.h`
  `d2r_thread_entry_hook`): winshim's CreateThread trampoline creates the
  pthread, commits the guest stack, maps + installs the arena TEB
  (`d2r_teb_install`: `self` = TEB linear address, `stack_base`/
  `stack_limit` = the committed stack), then calls
  `d2r_thread_entry_hook(start, param)` on that thread. The dispatcher takes
  the arena from `d2r_dispatch_init`, builds a fresh `d2r_cpu`
  (`d2r_cpu_init`: FPU CW 0x027F, MXCSR 0x1F80), ESP = `(stack_base-0x10)&~0xF`,
  `FS_OFFSET` = `teb->self`, pushes `param` + a sentinel and runs the
  ThreadProc as `__stdcall`; returns EAX (exit code). No dispatcher init or
  no arena TEB → loud trap, returns 0. `winshim_test` fakes the hook;
  `dispatch_test` fakes `d2r_teb_current/install` — neither pulls the other
  in.
* `d2r_thread_setup_main` implements LOADER.md §2 for the main thread
  (stack 0x00200000–0x00300000, ESP 0x002FF000, TEB 0x7FFDE000, PEB
  0x7FFDF000, FS_OFFSET = TEB).

## 10. M1 proof (`build_game.py --proof`)

Why these chains: they are selected real Game.exe code paths — the CRT
entry's very first call, a CRT time routine through
a lifted 64-bit runtime helper, and Storm's MPQ crypto that every later
asset load depends on — and together they exercise IAT dispatch into
deterministic import doubles, native call chains between lifted functions, register-argument
(non-stdcall) Storm conventions, globals in `.data`, and pointer-passed
buffers.

| scenario | calls | checks |
|---|---|---|
| `crt_security_init_cookie` | 0x68E662 → 5 KERNEL32 imports via IAT | printed GPRs + changed writable-image/scratch bytes == Unicorn |
| `crt_time` | 0x687F96 → GetSystemTimeAsFileTime via IAT → lifted 0x688FF0 | == Unicorn; EDX:EAX == (FILETIME − 1601→1970)/10⁷ = 1701302400 |
| `storm_crypt_table_then_decrypt` | 0x516D70 (table at [0x8799C8]), then 0x516BC0 (EAX=len, EDX=buf, ECX=key) | == Unicorn; table == `tools/mpq.py crypt_table()`; buffer == `mpq.decrypt_words()` |

Mechanics: the scenario list drives (a) a generated harness
(`build/game/m1_proof.c`) linking `libgame114b.a` + dispatcher + cpu +
address_space + pe_image, with explicit local TEB accessors and deterministic
import **test doubles**; it loads the real Game.exe with `d2r_pe_load`, binds
the IAT under the contract catalogue, and prints EAX/ECX/EDX/EBX/EBP/ESI/EDI
after each call plus changed writable-image and scratch bytes; and (b) a
Unicorn run of the original x86 bytes (`build/venv`) with the same image
layout, IAT numbering and deterministic import behaviour.

A requested proof requires a successful native run, a successful Unicorn
run, complete scenario output, exact line equality, and all three independent
semantic checks. Missing Unicorn, nonzero oracle exits, incomplete output or
traps fail the proof. `proof_report.json` starts as failed on each attempt so
an old pass cannot describe a new failed run. It records return codes,
comparison/check results, deterministic inputs and hashes of the archive,
image, contracts, harness/runtime sources and output transcripts.

The initial acceptance artifacts recorded **191/191 lines identical**, 3/3
semantic checks passing. A negative control using a `cpu.c` whose `d2r_rem`
is wrong for the Storm modulus produced 348 differing lines. These results
cover the selected function chains with deterministic doubles. They do not
establish production Winshim fidelity or a CRT-to-menu boot; ESP, flags,
x87/SSE state and stack memory are outside the printed comparison.


## 11. Flag liveness and recovered switch targets

The recovered wave10 implementation eliminates overwritten one-byte flag
writes by backward control-flow liveness. Every emitted function exit keeps
all flags live. Unknown calls and indirect transfers are conservative;
expressions containing memory access or trapping helpers are retained even
when their flag result is dead. `Module.elide_dead_flags = False` disables
this optimization for comparisons.

Cross-function entry summaries are optional: `load_module(...,
flag_summaries=True)` or `Module.compute_flag_summaries()`. The default loader
leaves them disabled. Summaries describe flags read before a function writes
them; they do not describe flags preserved across a call. The caller's
continuation remains part of liveness. The wave11 correction makes the
summary worklist follow the solver's tail-transfer edges, including implicit
instruction fallthrough into another body, and revisit an owner when its own
alternate-entry summary changes. Without these dependencies an entry can
incorrectly retain an empty summary and let its caller discard an observed
flag write. This was reproduced in authored native C: expected CF=1 at the
callee, observed CF=0 with the inherited summary implementation.

`test_pcodelift_flags.py` covers both missing dependencies, live exit flags,
dead overwrites, memory effects, unknown calls, and jump-table supplements.
Its native case compares optimization disabled/enabled using explicit byte
expectations, C11 `-Wall -Wextra -Werror`, and UBSan. Run separately with
`CC=gcc` and `CC=clang`; outputs use unique directories under ignored
`build/lifter-wave11/`. This is targeted correctness evidence, not a
whole-game performance or flag-equivalence claim. Whole-module summaries
remain opt-in pending broader executed-path evidence.

Recovered jump-table lists are unioned across function records, module
records and supplements. An empty list denotes unresolved targets; it cannot
hide recovered targets from another source. Cross-body target discovery and
BRANCHIND emission use the same union, including new alternate entries.

The existing x87 bridge is unchanged. Its 411 supported cases and eight
explicit approximation probes remain separate: binary64 arithmetic does not
preserve x87's extended exponent range or full extended input significands.
The integer fp80 core is not integrated into generated arithmetic by this
change. SEH landing pads and CRT override interfaces proposed in the wave10
outbox remain proposals, not implemented features.

## Wave13 opt-in integer fp80 path

Default emission remains `binary64`. Select `--x87 fp80` on the CLI or pass
`x87="fp80"` to every `FuncLifter` (including chunked emission). Generated
translation units include `d2r/fp80.h`; link `runtime/src/fp80.c` in addition
to the existing CPU/address-space objects. The game build driver has not
been switched. The inherited split/host fast wrappers are not used.

The bounded path preserves raw ten-byte values for add/subtract/multiply/
divide/sqrt, guest-RC ROUND/FRNDINT, signed INT2FLOAT, f32/f64 widening and
narrowing, TRUNC to 16/32/64-bit integers, NEG/ABS, CEIL/FLOOR and FSCALE.
CEIL/FLOOR use explicit up/down rounding; arithmetic uses guest PC/RC.
Unsupported ten-byte operations/results trap instead of silently falling
back to binary64. Transcendental/remainder instructions, exact constant-load
semantics, stack tags/stack faults, unmasked exception delivery and complete
state-image save/restore remain unsupported or unverified. Copying an
already approximated binary64 FLDPI constant cannot recover its original
extended significand. This is not complete x87 instruction emulation.

Instruction semantics need a `Module.code_reader(va, size)` image view;
CLI `--image` supplies it in fp80 mode. Recognized FIST/FISTP encodings fold
an adjacent same-instruction ROUND/TRUNC through a private, single-use
unique temporary into direct `d2r_x87_fist_x`. Width must match the opcode.
The ROUND becomes a raw temporary copy: no intermediate PE/C1 is generated
before invalid FIST returns integer indefinite + IE. Existing PE stays
sticky. A recognized FIST whose ROUND dataflow cannot be proven traps.
Other FIST layouts have no complete instruction hook. For the bounded
FISTTP addition see below. Without image bytes, ROUND/TRUNC retain their
separate P-code semantics; that is not
accepted instruction-level FIST flag behavior. Pop/stack movement stays
with existing P-code and TOP tracking.

Comparisons call `d2r_fp80_compare`, OR IE/DE into private EXC and clear C1.
Image-backed FCOM/FICOM/FCOMI use signaling comparison; FUCOM/FUCOMI use
quiet comparison. Bare P-code predicates have quiet semantics and cannot
establish the original instruction's NaN signaling choice. P-code still
composes C0/C2/C3 (or EFLAGS for FCOMI); unordered predicates are preserved.
The synthetic boundary suite exercises unordered C0=C2=C3=1, signaling
versus quiet NaNs, denormals and sticky exceptions across SW rewrites.

Private EXC at 0x1F02 survives computed Ghidra status-word rewrites. Opt-in
word and byte SW reads merge EXC, C0/C1/C2/C3 bytes, TOP and derived ES.
Arithmetic/conversions replace C1 while keeping exception bits sticky;
bare TRUNC preserves C1. FILD, NEG/ABS and compares clear C1. CPU init
already zeroes private storage. Constant or direct LOAD writes to SW restore
EXC/C-bits/TOP. Image-backed FNCLEX/FNINIT entry clears private exceptions
and stored exception/SF/ES/B bits; their remaining state changes stay in
P-code. Arbitrary indirect state-image layouts and pending unmasked traps
are not handled by these bounded hooks.

Verification on frozen authored inputs, GCC and Clang, C11
`-Wall -Wextra -Werror`, O0 and O1/UBSan:

- Before/default: 411 suite samples pass; 8/8 approximation gaps observed.
- Opt-in: 419 samples pass; all eight former gap vectors now pass through
  emitted functions. The suite includes retained direct binary64 helper
  tests as well as emitted tests; 419 is not a count of x87 instructions.
- One of the original 411 expectations intentionally differs in fp80 mode:
  widening SNaN quiets its significand and raises IE. Default keeps its
  original expectation. The first unadjusted exact run failed that case;
  the corrected instruction-policy expectation includes an IE assertion.
- 62 additional emitted boundary cases pass; static guards reject an
  observable FIST temporary and unsupported FSIN. The arithmetic mutation
  is detected. Removing private EXC from status reconstruction is detected.

Commands from a frozen checkout (one compiler at a time; repeat with clang):

```sh
CC=gcc nice -n 10 python3 tools/recomp/test_x87_regressions.py --ubsan on --run-label default-gcc
CC=gcc nice -n 10 python3 tools/recomp/test_x87_regressions.py --x87 fp80 --ubsan on --run-label exact-gcc
CC=gcc nice -n 10 python3 tools/recomp/test_pcodelift_fp80.py
CC=gcc nice -n 10 python3 tools/recomp/test_x87_regressions.py --x87 fp80 --ubsan on --negative-control --run-label mutation-gcc
```

These are synthetic software-policy checks, not original-x87 hardware,
gameplay, Apple-device, numerical-determinism or performance evidence.
Private wave13 runner/logs/manifests: `build/w13-fp80-lifter/run01/`.
A final additive address-space dependency change is retained as run01 drift;
`run02/` freezes the updated dependency and rechecks exact/boundary suites
with both compilers (419/419 and 62/62).

## Opt-in conditional native CRT entries (wave16)

The lifter now supports the predicate seam specified in [CRT.md](CRT.md).
Default emission remains lifted. The reviewed 34-row table proposes 33 pure
`int d2r_crtn_*(d2r_cpu*)` predicates; service-dependent bsearch stays disabled.
Neither this option nor a table's `enabled` field establishes fleet acceptance.

```sh
python3 tools/recomp/pcodelift.py PRIVATE_PCODE.json \
  --crt-overrides metadata/crt/overrides.json --image PRIVATE_GAME.exe \
  -o PRIVATE_OUTPUT_DIR --chunk 256
```

`--crt-overrides` requires `--image`, including library-only `.c` output.
Before writing output it validates the complete proposal against the runtime
source/header and catalogue using `crt_match.validate_overrides`, hashes the
image against the exact SHA256 in CRT.md, checks preferred base `0x00400000`
and requires module language `x86:LE:32:default`. Disabled records remain
validated. Other ABIs, service-requiring predicates and unreviewed entries
are rejected. Only selected normal function entries receive wrappers, and
an installed entry must have a nonempty lifted body. Partial function
selection is supported; unselected entries are not installed.

Build-driver API (call before constructing lifters):

```python
module = pcodelift.load_module(private_pcode, supplements)
selected = set(module.functions)  # or the build's explicit function selection
module.enable_crt_overrides(table_path, image_path, selected)
# Existing FuncLifter(..., x87="fp80") and emit_tu/emit_targets_tu APIs remain.
```

For selected X, `f_X(c)` calls its predicate once. Return 1 means the native
callee has completed; return 0 calls exported `l_X(c)`, the original lifted
entry. There is no extra guest push/pop and no recursive dispatch fallback.
Direct calls, out-of-body tails, recovered indirect cases and target-table
entries already reference `f_X` and consequently reach this wrapper.
Interior/alternate entries still enter the shared original body at their
instruction labels, bypassing the native predicate. In-body branches retain
local labels. `l_X` remains externally callable for differential work; its
nested calls retain normal routing, so it is not a fully overrides-disabled
oracle archive. Whole and chunked output include `crt_native.h` only where
wrappers are emitted. The opt-in fp80 header and path are preserved.

The host/build owner must link `runtime/src/crt_native.c`, retain its normal
address-space dependency, and load the same verified image at its preferred
base. The lifter checks its supplied image, not a later host-loaded image or
P-code provenance; the build must bind those inputs in its manifest and the
host must reject rebasing/version mismatch. Guest cdecl arguments, DF clear,
return setup and predicate guards remain exactly as described in CRT.md.
No build_game.py/run_boot.py integration or default enablement is included.

Verification (stdlib, self-freezing, unique ignored outputs, serial GCC then
Clang C11 `-Wall -Wextra -Werror`, UBSan):

```sh
nice -n 10 python3 tools/recomp/test_pcodelift_crt.py
```

The test validates metadata/selection rejection and public CLI plumbing,
then compiles all reviewed entries with authored lifted bodies and the real
CRT predicates. Sixteen executed routes cover direct and indirect calls,
direct and indirect tails, target lookup, unsupported `%f` fallback,
alternate entry bypass, exported original entries, native memset and disabled
bsearch, checking guest return frames and nonvolatile GPRs. Whole and chunked
emission both run under both compilers. Gate-positive unit tests explicitly
mock image identity/PE parsing; wrong-image rejection uses the actual hash
check. They require no private image and do not claim original CRT equivalence.
Manifests record frozen dependency hashes and final live drift. Wave13's
existing default/exact/boundary suites are separately rerun on frozen inputs.
No actual boot, gameplay, Apple/device, performance or determinism evidence is
implied; w16-world alone owns canonical integration and actual boot.

Historical wave16 finding: standalone `--entry` harness generation referenced
undefined `liftd` in `emit_main_tu`. Root removed that reference before wave18;
the wave18 boundary suite smoke-tests harness generation to preserve the fix.
This smoke test does not establish full standalone CLI integration.

## Wave18 bounded FISTTP lowering

Opt-in fp80 emission recognizes image-backed `DF /1`, `DB /1`, `DD /1`
memory forms as 16/32/64-bit FISTTP. A direct ten-byte ST0 `TRUNC` uses the
existing integer `d2r_x87_trunc_x` bridge and clears C1. Guest RC/PC are
unchanged and do not control this conversion. Sticky exceptions remain
sticky; invalid conversions return the width's integer indefinite with IE.
The opcode widths, truncation and C1 behavior follow the
[Intel instruction reference](https://www.intel.com/content/dam/www/public/us/en/documents/manuals/64-ia-32-architectures-software-developer-vol-2a-manual.pdf).

Recognized FISTTP with mismatched width/source or a ROUND step traps with
`fp80-unrecognized-FISTTP-dataflow`. Bare TRUNC, unavailable/short image
bytes, register ModRM forms and other opcodes do not acquire this hook.
Destination stores and pop rotations still come from supplied P-code;
no new stack/tag, memory-fault ordering, unmasked exception or SSE3 feature
exception handling is provided. Arbitrary decoder templates are not accepted
as verified instructions. Constants and remainders still do not establish
implemented support. The two corpus-present x87 transcendental CALLOTHER
userops (`f2xm1`, `log2`) are implemented oracle-scoped in fp80 mode since
2026-10-09 (fp80.c `d2r_x87_f2xm1_x`/`d2r_x87_log2_x`; probe evidence and
the named FYL2X oracle-narrowing divergence class in docs/reversing/FP80.md);
fsin/fcos/fptan/fpatan still trap in fp80 mode and remain libm
approximations in binary64 mode.

At the wave18 checkpoint, `tools/recomp/test_pcodelift_fp80.py` ran 223 authored samples: the
previous 62, 160 FISTTP cases and one bare-TRUNC C1 preservation case.
FISTTP covers three widths plus an operand-size prefix, all four RC values,
24/53/64 PC settings, signed fractions, zero, signed range endpoints,
overflow, QNaN/SNaN/infinity/unsupported encodings, guarded stores, stack
rotation and TOP wrap, sticky flags, C1 replacement and unchanged CW.
That checkpoint used unique artifacts under `build/w18-fp80-lifter/` per invocation.
The frozen pre-fix emitter fails 160 cases at both O0 and O1/UBSan; the new
emitter passes 223/223 under GCC and Clang at both settings with C11
`-Wall -Wextra -Werror`. Static checks cover rejection/evidence boundaries,
default opt-ins and root's harness fix. No decoded game instruction, actual
boot, Apple build/device, hardware equivalence or full determinism is claimed.

## Wave19 decoded FISTTP acceptance

Ghidra 12.1.4 (`x86:LE:32:default`) decoded seven locally authored instructions
in an in-memory scratch program. The boundary suite preserves their raw
varnodes and operation order; `FISTTP_DECODED_JSON=/absolute/path/decoded.json`
requires exact equality against a fresh export before compiling. Normal runs
replay the captured authored layouts without requiring Ghidra.

Six templates pass dynamically: all three widths through EAX, operand-size
prefix on the 16-bit form, 64-bit SIB plus displacement, and 32-bit absolute
memory. The absolute-memory decoder emits TRUNC directly into a RAM varnode,
without a separate STORE. All six work with the existing emitter; no wave19
emitter change or acceptance-gate relaxation was required. New checks include
FPUInstructionPointer, effective address, untouched adjacent memory, all seven
pop rotations, TOP wrap, C1, sticky exceptions and unchanged control word.
These are decoded authored instructions, not evidence of game execution or
hardware equivalence.

The seventh template, address-size-prefixed 32-bit FISTTP using BX+SI, emits
an additional segmentation `CALLOTHER` (id 0). At wave 19 static checks
retained the unsupported-userop hook for it; since wave 94 `segment` is lowered
for the flat model (section below) and the static check asserts the template
lifts with no hook and no trap. It stays excluded from dynamic acceptance:
16-bit addressing has no FISTTP oracle evidence, so correctly recognizing its
FISTTP conversion does not establish segmented addressing.

The focused suite now has 463 samples (223 inherited plus 240 decoded-layout
cases). GCC and Clang each pass at O0 and O1/UBSan with C11
`-Wall -Wextra -Werror`. Artifacts now use unique directories under
`build/w19-fisttp-decoded/`. Frozen decoder export, provenance hashes and
serial compiler replay are documented in
[wave19 status](../fleet/status/w19-fisttp-decoded.md). Stack/tag faults,
unmasked exception delivery, SSE3 feature gating, memory-fault ordering and
full state save/restore retain their previous limitations. No boot, world,
Apple or multiplayer acceptance follows from this test.

## Software interrupts and privileged ops (wave 94)

Through wave 93 the whole-program 1.14d lift stopped at 3,800,854 of
3,800,882 ops: 26 `swi` CALLOTHERs were lifter traps and 2 userops (`in`,
`segment`) went through the unknown-userop hook. Wave 94 lowers all three
families, so the corpus lifts with **0 trapped and 0 hooked** ops. The corpus
itself is unchanged — nothing was carved out to make the number.

What the 28 ops are (all verified against the image bytes):

| sites | bytes | what it is |
|---|---|---|
| `0x41c160` (`__break`) | `CC C3` | real code: `int3; ret` |
| 16 sites `0x6a9a2d`–`0x6a9e54` (CRT `_adj_fdiv_*`) | `CD 06` | real code: the Pentium-FDIV workaround's "impossible operand" exits |
| `0x68f1a9`, `0x6b1a47`, `0x688102` | `CC` | padding directly after a noreturn call, reached by a fall-through edge only |
| `0x456547`, `0x484b09`, `0x4c0619`, `0x4f5605` (INT3), `0x4812ac` (INT1), `0x4616b4` (`in eax,dx`), `0x67d029` (INTO) + `0x67d02a` (`segment`) | jump-table bytes | data decoded as code in seven gap records seeded by a fall-through edge after `call 0x681e09` (`exit`); never executed unless `exit` returns |

### How Ghidra models them

```
INT3 / INT1 : tmp = n; intloc = swi(tmp); call [intloc]; return [0:1]
INT imm8    : intloc = swi(imm8);         call [intloc]
INTO        : intloc = swi(4); if (OF != 1) goto inst_next; call [intloc]
IN / OUT    : dst = in(port)   /   out(port, src)
16-bit EA   : ea = segment(SEG, offset16)
```

`swi` only *names* the handler; the `CALLIND` through its result is the
interrupt. The lifter therefore gives a constant-vector `swi(n)` the opaque
token `SWI_VECTOR_BASE | n` (`0xFFFFFF00 | n`, never a mappable guest
address) and recognises the `CALLIND` whose target is that still-live unique
within the same instruction (`FuncLifter.swi_vector`). That call becomes
`d2r_interrupt(c, n, pc, next_pc)`; an `INTO` whose OF is clear branches
around it and raises nothing, exactly like the hardware. An output-less
`swi` (reduced / hand-written P-code) is the whole interrupt and calls
`d2r_interrupt` directly. If the token is redefined before the call, the
`CALLIND` stays an ordinary `d2r_dispatch`.

### What the runtime raises (`d2r_interrupt_classify`, `runtime/src/cpu.c`)

The classification is what 32-bit user-mode Windows reports for the
instruction, not a guess per call site:

| instruction | exception | address |
|---|---|---|
| `INT3` (`CC`), `INT 3` (`CD 03`) | `EXCEPTION_BREAKPOINT` `0x80000003`, 1 parameter (0) | `next_pc - 1` |
| `INT1` / ICEBP (`F1`) | `EXCEPTION_SINGLE_STEP` `0x80000004` | `next_pc` |
| `INTO` (`CE`) with OF set, `INT 4` (`CD 04`) | `EXCEPTION_INT_OVERFLOW` `0xC0000095` | `next_pc - 1`, resumes at `next_pc` |
| `INT 29h` (`__fastfail`) | `STATUS_STACK_BUFFER_OVERRUN` `0xC0000409`, non-continuable, parameter = ECX | `pc` |
| `INT 2Ch` | `STATUS_ASSERTION_FAILURE` `0xC0000420` | `pc` |
| any other vector — the gate has DPL 0, so `INT n` from ring 3 is #GP: `CD 06`, `CD 01`, … | `EXCEPTION_ACCESS_VIOLATION` `0xC0000005`, parameters (0, `0xFFFFFFFF`) | `pc` |
| `IN` / `OUT` (IOPL 0) | `EXCEPTION_PRIV_INSTRUCTION` `0xC0000096` (`d2r_privileged`) | `pc` |

`d2r_interrupt_classify` is a pure function (unit-testable, and the place a
future SEH dispatcher would take its `EXCEPTION_RECORD` from). Delivery
follows the project's standing exception policy (BOOT.md B6, the
`RaiseException` adapter, divide-by-zero): **this runtime has no SEH
delivery**, so `d2r_interrupt` / `d2r_privileged` report the exact exception
through `d2r_trap` and execution stops there — loudly, at the executing
instruction, never silently. A faulting `IN` leaves its destination
unchanged.

The NT system-service gates (`INT 2Ah`, `2Bh`, `2Dh`, `2Eh`) are **not**
lowered: they enter the kernel instead of raising an exception, and there is
no kernel here. They remain lifter traps (`INT<n>-system-service`); a
non-constant vector traps as `INT?-swi`. Neither occurs in the 1.14b or
1.14d corpus.

### `segment(SEG, offset16)`

The address-size-prefixed (16-bit) effective address. In a 32-bit Windows
process ES/CS/SS/DS are flat (base 0), so the result is the zero-extended
16-bit offset; for FS the lifter adds the TEB base (`FS_OFFSET`, register
`0x110`). GS and anything else have no fixed base and keep the
unknown-userop hook. The one corpus site (`0x67d02a`) is jump-table data.

### Evidence

* `tools/recomp/test_pcodelift.py`: semantic cases (INTO with OF clear raises
  nothing; the `swi` token; `segment` with DS and FS) plus trap binaries
  asserting the exact report for `INT3`, reduced `INT3`, `INT1`, `INT 01h`,
  `INT 06h`, taken `INTO`, `IN`, and the `INT 2Eh` lifter trap.
* `tools/recomp/difftest`: the Unicorn pairing rule (HL-006) accepts the new
  runtime report and still requires the vector and the faulting instruction
  to match the CPU exception; repro REG-002 (`int3` + RETURN) passes.
* Whole program: `coverage: 3800882/3800882 ops lifted (100.000%), 0 hooked,
  0 trapped in 0 functions`, Clang 23.1.5 `-O1` 77 TUs, 0 errors, 0 warnings;
  the archive passes the 371/371 import preflight, `cookie114d`, and
  `entry114d` + `single-player-create.txt` into Rogue Encampment with 0 traps
  and 0 unresolved imports
  ([w94-lift100 status](../fleet/status/w94-lift100.md)).

Limits: 100 % is a statement about lowering — every P-code op of the corpus
has C semantics — not about verification of every function, and not about
exception *delivery*: a guest `__try` around one of these instructions would
still not run its handler.

## The dead-flag elision vs the step-boundary comparator (refresh-16,
2026-10-10): the d2gfx 0x6faa1970 case closed

The last open SHL-twin investigation ("downstream add-PF divergence")
is resolved as a **comparator-budget class**, not a lifter defect.

Anatomy (lifted.c, fn 0x6faa1970, w3-run1): the dead-flag solver
(`_solve_flags`, non-summary) keeps ALL flags live at every exit, so a
flag def is elided only when it is provably redefined before any read.
In this body the cascade is: SHL 0x6faa198b elides PF+OF (the ADD
0x6faa198e redefines PF three ops later; OF dies at the next SHL's
count==1 mux), SHL 0x6faa1990 elides OF+PF, ADD 0x6faa1993 elides
CF/OF/SF/ZF/PF (the 0x6faa1998 block re-derives everything from its
own operands), while 0x6faa198e's stores SURVIVE because the next
SHL's count-mux arms contain old-flag reads the solver conservatively
counts as uses even though the constant count=5 masks them to zero.

The elision is architecturally sound: any consumption of a stale image
(conditional branch, cmovcc, adc, ...) would surface as a pc,
register, memory-write or stub-call difference in the difftest stream;
the traces are identical in all of them. What differed was the flag
IMAGE at instruction boundaries, which the oracle comparison checks
but no instruction observes. `dead_flag_prefix` already witnesses
exactly this class (constant interval, identical stream, re-converge)
but conservatively refuses an interval that OPENS at the prefix cut —
seed 0's PF interval opened at 20001. At prefix 60001 the intervals
close: w3-run4-lp and w3-run5-lp (x2 verdict-identical, current lifter
7d15b2ff) re-witness 0x6faa1970 as untriaged-liveness; the other 10
rows keep their verdicts. The canonical cites w3-run4-lp (refresh-16):
DIVERGED 8 -> 7, UL 149 -> 150.

Standing rule: a DIVERGED whose triage is a flag-image-only delta at a
prefix cut is re-witnessed at 3x prefix before it is named a lifter
defect. The SHL-twin detector (find_shr_of_fixes widening) stands as
landed; no lifter arithmetic change is required for this function.
