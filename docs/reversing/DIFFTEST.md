# Differential testing: original x86 vs lifted C

`tools/recomp/difftest/` runs selected Game.exe functions twice from identical
random states — the **original x86** in the Unicorn emulator (the oracle) and
the **pcodelift.py output** compiled against the real runtime — and compares
the final registers, flags, memory and the log of calls out of the function.
Diverging seeds are re-run with instruction traces on both sides to name the
first diverging instruction and the P-code op responsible; every non-passing
function is mapped to a root cause below (`known.py`), so a report shows
counts per DT-/HL- id.

Usage and file roles: `tools/recomp/difftest/README.md`.

## Regression command

```sh
python3 tools/recomp/difftest/run.py --funcs all --seeds 2 --jobs 8 \
    --workdir build/difftest/full                                    # ~11 min
# after a lifter fix: re-test only what did not pass (seconds to a minute)
python3 tools/recomp/difftest/run.py --only-failed build/difftest/full/report.json \
    --seeds 2 --jobs 8 --workdir build/difftest/recheck
# same, but write a complete report (previous passes + re-tested functions)
python3 tools/recomp/difftest/run.py --only-failed build/difftest/full/report.json \
    --merge --seeds 2 --jobs 8 --workdir build/difftest/full2
python3 tools/recomp/difftest/repros.py        # synthetic repro per DT id (lifter acceptance)
python3 tools/recomp/difftest/test_difftest.py # synthetic harness, oracle and CLI guards
```

`--only-failed` re-tests `fail, flags, lift-trap, lift-error, compile-error,
driver-error` by default (`--verdicts ...,inconclusive` to include those) and
prints a `old -> new` verdict table plus every function whose bucket changed.
Wall time is dominated by the ~500 largest functions; `--jobs` scales
linearly.

`--funcs notin:<index-or-report.json>` selects the functions a newer export
added (e.g. the seeded re-export vs the stock one).

Generated destinations, including `--workdir` and `index.py --cache`, must
resolve under this repository's ignored `build/` tree. Traversal and existing
directory/file symlinks that escape it are rejected. Reports record input
paths, file identities and SHA256 hashes, seed/budget settings and the
lifter/runtime/harness source hash. A merged report retains `base_meta` and
lists `retested_entries`: its new provenance applies only to those entries.
Older reports without input provenance remain historical evidence.
The CLI exits nonzero for failures, traps, errors or inconclusive functions;
it rejects empty selections and nonpositive seed/budget values.

## How it works

**Venv.** Unicorn (and optionally capstone, for mnemonics in reports) live in
`build/venv` (`python3 -m venv build/venv && build/venv/bin/pip install
unicorn capstone`); `run.py`/`show.py` re-exec themselves under it. Everything
else is stdlib. Unicorn 2.1.4 on aarch64 Linux is what the numbers below were
produced with.

**Address space (both sides).** The PE image is mapped at its VAs with every
IAT slot patched to a unique import sentinel (`0xFE000000 + 16*i`). The stack
top is `0x0FFF0000`, holding a return sentinel; FS points at a TEB page
`0x7FFDE000`. Any other page is mapped **lazily** by the oracle on first
access, filled deterministically from (entry, seed, page VA), and replayed
verbatim into the lifted run. Accesses below 64 KiB or above 2 GiB are access
violations: the original faults, the lifted side must memtrap at the same pc.

**State seeding** (`state.py`, a pure function of (entry, seed)): GPRs from a
"plausible 32-bit" mixture (small ints, small negatives, heap-window
pointers, `.data` pointers, uniform), random CF/PF/AF/ZF/SF/OF, DF=0.
Fixed as in a Win32 user thread: EFLAGS reserved bit 1 + IF (`0x202`), x87
control word `0x027F` (53-bit precision — Unicorn's default `0x037F` caused
false rounding diffs), MXCSR `0x1F80`, segment selectors identical on both
sides (`SEGS`), Ghidra's `eflags` register (0x280) pre-seeded with `0x202`.

**Stub policy.** "The function" is the set of instruction addresses in its
P-code. Every transfer outside it (direct/indirect call, tail jump, import
sentinel, fall-through past the body) is a *stub*: the call is logged
`(target, ESP, [ESP])`, the return address and the callee's own `ret imm16`
bytes are popped, EAX/ECX/EDX get the seed's k-th stub triple, and execution
continues at the return address; a non-call exit ends the run. Lifted side:
`d2r_call_extern`/`d2r_dispatch` are renamed out of `cpu.c` and replaced by
the harness. **Noreturn calls:** a call whose fall-through lies outside the
body (Ghidra decided the callee never returns: `__invoke_watson`, `_exit`,
the FUN_00684e0b fatal-error helper ...) ends the run at the call on both
sides (status `noreturn`) — see HL-001. **Host-dependent instructions:**
`cpuid`/`rdtsc` are answered from `state.CPUID`/`TSC0` on both sides (oracle:
per-pc code hooks; lifted: `d2r_cpuid`/`d2r_rdtsc` renamed and wrapped when
`cpu.h` declares them).

These doubles test agreement of isolated bodies under that policy. They do
not execute external callee bodies, emulate import side effects or validate
the real calling convention; unknown/import cleanup defaults to zero. The
EAX/ECX/EDX triples repeat after 64 calls. The synthetic harness guards check
both engines against a known `ret imm16` cleanup and caller-saved return
triple, but this is not whole-program execution.

**Verdicts.** `pass`; `pass-prefix` (the original hit the 200k-instruction or
512-page budget — random state often makes loops endless — and both sides
agree on the pre-states, stored bytes and stub calls of the completed common
prefix within a 20,000-instruction trace budget); `fail`; `flags` (only final flags
differ after masking architecturally undefined flags: imul/mul SF/ZF/PF,
multi-bit shift OF, bsf/bsr ...; AF is never compared); `lift-trap` (the
lifted code trapped loudly where the original ran on); `inconclusive`; error
verdicts. CPU exceptions pair with lifter traps at the same instruction:
`#DE` ↔ division-by-zero trap, `int3`/`int n`/`ud2` ↔ `CALLOTHER swi` trap.
Shift/rotate masks use the decoded immediate or current CL count; OF remains
compared for count one, and SHLD/SHRD's defined arithmetic flags remain
compared. Without decoder detail these masks are conservatively disabled.
Masks end when a later instruction writes a defined result. Trace triage
cannot upgrade mismatched stop statuses or noreturn targets to `pass`.
Missing/incomplete references and nonzero/timeout harness processes never
produce `pass`, including completed-looking seeds printed before a failure.
Prefix checks require at least one completed common instruction and equal
write/call log lengths; an ambiguous budget boundary is inconclusive.

**Triage.** For failing seeds both sides are re-run with traces; the first
instruction whose successor state differs (or first differing store) is
reported with its P-code and the op(s) writing the diverging output.
`known.py` then assigns the root-cause id.

**Negative control.** `--mutate` injects a known lifter bug before lifting.
On `leaf:600`, 2 seeds: `AND>OR` is caught in 96/128 mutated functions,
`SLESS>LESS` (mostly corrupts SF, rarely consumed) in 14/127.

## Results

### Function sets

The stock export (`build/ghidra/backups/game114b_unseeded_*`, 10,445
functions) is **the original recognized set only**. The canonical dump is now
the seeded re-export (13,226 functions, promoted to `build/ghidra/` on
2026-10-07 08:49), which adds 2,781 functions: constructors, WndProc and
callbacks Ghidra had not recognized. A fresh sweep now tests all 13,226
seeded bodies with two seeds each at source hash `753c27935e1c` (baseline
`46312a0`). Its inputs remained stable throughout the run. Exact input
hashes, coverage, commands and limitations are recorded in
[SEEDED_ACCEPTANCE.md](SEEDED_ACCEPTANCE.md); private artifacts are under
`build/claude-wave4/canonical_sweep/`.

| set | functions | pass | pass-prefix | fail | lift-trap | inconclusive |
|---|---|---|---|---|---|---|
| canonical seeded bodies, fresh sweep | 13,226 | 13,120 | 87 | 3 | 0 | 16 |
| canonical seeded bodies, fresh sweep after DT-013 correction | 13,226 | 13,121 | 87 | 2 | 0 | 16 |

The failures are HL-004 (stubbed x87 return), HL-005 (overlapping decode)
and a newly observed defined shift-flag mismatch at `0x429440`, still
`untriaged` in the frozen report. The 16 inconclusive functions have no
complete shared reference. The CLI correctly exits nonzero. Mean oracle
instruction coverage among passing functions is 59.6%; 3,527 have reported
rounded coverage at least 0.999, and 3,158 have no seed reaching a normal
or presumed-noreturn end.
This measures isolated bodies under doubles, not CRT startup or game boot.

The subsequent complete sweep at source hash `462a5c01e516` independently
confirms that only `0x429440` changes in its seed results, coverage or lift
statistics. The other 13,225 bodies retain those fields exactly. Its 26,452
seed runs contain 26,016 pass, 368 pass-prefix, three fail and 65 inconclusive
outcomes. Input hashes are unchanged and `inputs_stable` is true. The CLI
still exits 1 for HL-004/HL-005 and the unresolved inconclusives. The new
report is `build/claude-wave4/canonical_shift_sweep/report.json`, with SHA256
`83a2eea920c1ad451ded6e2a3b0aee6d6dd7a8a962bad5fb3fb19057831d6bd6`.
Both complete reports remain preserved separately.

Historical comparison: the stock set had 10,349 pass / 93 prefix / 1 fail /
2 inconclusive; seeded-only additions had 2,772 pass / 8 prefix / 1 fail.
Those reports mixed export and source generations and are superseded by
the fresh sweep above. Their stricter reclassification should not be
interpreted as a demonstrated regression in game behavior.

Session start (same 10,445, 2 seeds, lifter `4ebb880c28ac`, old harness):
9,982 pass / 71 fail / 297 lift-trap / 95 inconclusive. Both remaining
fails were classified as harness/export limitations (HL-004, HL-005).
No DT-id lifter bug remained in those historical reports; that finding
does not establish full coverage of the final canonical export.

## Lifter bugs and corrections

The historical reports left no open DT-id failure at lifter `a0596280afe3`.
The fresh canonical sweep exposes an additional shift-flag correctness
issue, corrected below as DT-013. Its frozen report still records the
original failure. The separate shift suite covers this correction; the
existing **18** authored repros and **21** harness/CLI guards also pass.
The earlier entries were fixed during this session. Each gives the symptom, the
affected functions, examples, a synthetic P-code repro (also in `repros.py`
under the same id, now a regression guard) and the expected semantics.
Repros use Ghidra x86 register offsets; `#n` = const, `uN` = unique. New
failures that no rule in `known.py` matches show up as `untriaged`; add them
here using an unused DT-id.

### DT-013 — SHR rewrites a defined overflow flag (corrected)

The fresh sweep fails at `0x429440` after a variable-count right shift
at `0x42951d`. With effective count zero, the oracle preserves OF while
the exported semantics and lifted execution change it. An independent
probe also finds the count-one case wrong: the export clears OF where the
oracle sets it to the original operand's sign bit. Both counts leave the
flag defined, so expanding undefined-flag masks would conceal a real
correctness issue. The frozen report retains its `fail` / `untriaged`
verdict. The game-visible effect has not been assessed.

`pcodelift.py` now recognizes the defective x86-32 SHR flag dataflow and
checks its instruction encoding when a PE reader is available. It captures
the operand, masked count and old OF before destination writes, preserving
OF at count zero and taking the original operand's sign at count one.
Memory forms reuse existing loads. Other shifts, corrected exports,
unproved encodings and unsupported patterns retain their existing lowering;
undefined OF choices and the comparison masks are unchanged.

Independent verification at differential source hash `462a5c01e516`:

- **216 authored fixtures / 17,280 cases:** native C at `-O2`, ASan/UBSan
  at `-O1`, and actual x86 instructions in Unicorn agree on defined flags.
  These include byte/word/dword operands, immediates and CL, register aliases,
  high bytes, memory operands, SHL/SAR controls and 21 recognition guards.
- **19 prior fail/inconclusive functions, two seeds:** `0x429440` changes
  from fail to pass. HL-004, HL-005 and the 16 inconclusive functions remain.
  The recheck exits nonzero and makes no claim about the remaining bodies.
- **`0x429440`, 16 seeds:** 14 passing seeds and two matching prefixes.
  Thirteen passing seeds pair a fault with a memtrap; one returns normally.
  Prefixes agree for 19,999 instructions each. Mean reported coverage is
  58.3%, so this is bounded evidence under the documented doubles.

```sh
make test-shift
python3 tools/recomp/difftest/run.py \
    --only-failed build/claude-wave4/canonical_sweep/report.json \
    --verdicts fail,inconclusive --seeds 2 --jobs 4 \
    --workdir build/root-shift-recheck-20261007
python3 tools/recomp/difftest/run.py --funcs 0x429440 --seeds 16 --jobs 2 \
    --workdir build/root-shift-game-20261007 --keep
```

Private reports are under those work directories and
`build/root-shift-verification-20261007/`. The earlier complete sweep is
unchanged. A new complete sweep must establish the correction's effect on
all canonical bodies before publishing revised aggregate counts. That sweep
has now completed: its results and limitations are recorded above.

### DT-007 — pushfd: packed EFLAGS lacks reserved bit 1 (fixed)

* Symptom: a `pushfd` stores e.g. `0x0246`-style values without bit 1; the
  CPU always pushes bit 1 = 1. Ghidra's pushfd p-code packs the flag bytes
  (CF, PF, AF, ZF, SF, TF, IF, DF, OF, NT, AC, VIF, VIP, ID) into `eflags`
  (0x280) and stores it — the reserved bit is never set.
* Affected: 4 — `0x0069b6c3` __get_sse2_info, `0x00698bdc` _abort,
  `0x0068bb03` __invoke_watson, `0x0068afb6` ___report_gsfailure (CRT
  context capture / CPUID-bit probing).
* After the bit-1 fix all 4 still differed by exactly `0x10`: see DT-012.
* Repro (`DT-007`):
  ```json
  [{"pc":4096,"next":4097,"seq":0,"op":"INT_ZEXT","inputs":[{"space":"register","offset":512,"size":1}],"out":[{"space":"unique","offset":16,"size":4}]},
   {"pc":4096,"next":4097,"seq":1,"op":"INT_ZEXT","inputs":[{"space":"register","offset":521,"size":1}],"out":[{"space":"unique","offset":20,"size":4}]},
   {"pc":4096,"next":4097,"seq":2,"op":"INT_MULT","inputs":[{"space":"const","offset":512,"size":4},{"space":"unique","offset":20,"size":4}],"out":[{"space":"unique","offset":24,"size":4}]},
   {"pc":4096,"next":4097,"seq":3,"op":"INT_OR","inputs":[{"space":"unique","offset":16,"size":4},{"space":"unique","offset":24,"size":4}],"out":[{"space":"register","offset":640,"size":4}]},
   {"pc":4096,"next":4097,"seq":4,"op":"INT_SUB","inputs":[{"space":"register","offset":16,"size":4},{"space":"const","offset":4,"size":4}],"out":[{"space":"register","offset":16,"size":4}]},
   {"pc":4096,"next":4097,"seq":5,"op":"STORE","inputs":[{"space":"const","offset":417,"size":4},{"space":"register","offset":16,"size":4},{"space":"register","offset":640,"size":4}],"out":[]},
   {"pc":4097,"next":4098,"seq":6,"op":"LOAD","inputs":[{"space":"const","offset":417,"size":4},{"space":"register","offset":16,"size":4}],"out":[{"space":"register","offset":0,"size":4}]}]
  ```
  with CF (0x200) = 1, IF (0x209) = 1.
* Expected: EAX = `0x203`. Fix: OR `0x2` into any value written to `eflags`
  (0x280), or into the value a STORE of `eflags` writes.

### DT-010 — x87 TOP (FPUStatusWord bits 11–13) is never maintained (fixed)

* Symptom: `fnstsw ax` / `fstsw ax` after loads return TOP = 0; the CPU
  reports the current stack top (e.g. `0x3000` after two `fld`s from an empty
  stack). The condition codes C0–C3 are correct. Ghidra models ST0–ST7 as
  fixed registers (a push is the rotation `tmp=ST7; ST7=ST6 … ST1=ST0;
  ST0=tmp; ST0=v`), so nothing in the p-code updates TOP.
* Affected: 5 — `0x004b5cf0`, `0x00514800`, `0x006040c0`, `0x0068a462`,
  `0x006bf790`. In all of them only AH bits 3–5 differ. The game code tests
  `ah & 0x41/0x05/0x44` (C0/C2/C3), so the visible effect is a different final
  EAX, not different control flow. Low priority.
* Repro (`DT-010`): one rotation push (`tmp=ST7; ST7=ST6 … ST1=ST0; ST0=tmp; ST0=FLOAT2FLOAT 1.0`, ST regs at
  `0x1100 + 16*i`, size 10), then `u = COPY FPUStatusWord(0x10a2):2;
  EAX = INT_ZEXT u`.
* Expected: `EAX & 0x3800 == 0x3800` (TOP = 7 after one push). Fix: keep a
  TOP counter (decrement on the rotate-push pattern, increment on the pop
  pattern, ±n for the `fincstp/fdecstp` userops) and merge it into
  FPUStatusWord reads. Alternatively, have the lifter recognise the pattern.

### DT-011 — a NaN created by an FP op is the host default NaN, not x86 indefinite (fixed)

* Symptom: `fstp dword` stores `0x7FC00000` where the CPU stores
  `0xFFC00000`. On x86 an invalid operation (0/0, ∞−∞, √−1 …) with masked
  exceptions yields the **negative** "real indefinite" QNaN; arm64 (the
  macOS/iOS target, and this Linux host) produces the positive default NaN.
  An x86_64 host would hide the bug.
* Affected: 1 — `0x0050b650` (random inputs reach 0/0).
* Repro (`DT-011`):
  ```json
  [{"pc":4096,"next":4098,"seq":0,"op":"FLOAT_DIV","inputs":[{"space":"const","offset":0,"size":4},{"space":"const","offset":0,"size":4}],"out":[{"space":"unique","offset":16,"size":4}]},
   {"pc":4096,"next":4098,"seq":1,"op":"COPY","inputs":[{"space":"unique","offset":16,"size":4}],"out":[{"space":"register","offset":0,"size":4}]},
   {"pc":4096,"next":4098,"seq":2,"op":"FLOAT_SUB","inputs":[{"space":"const","offset":9218868437227405312,"size":8},{"space":"const","offset":9218868437227405312,"size":8}],"out":[{"space":"unique","offset":32,"size":8}]},
   {"pc":4096,"next":4098,"seq":3,"op":"SUBPIECE","inputs":[{"space":"unique","offset":32,"size":8},{"space":"const","offset":4,"size":4}],"out":[{"space":"register","offset":8,"size":4}]}]
  ```
* Expected: EAX = `0xFFC00000`, EDX = `0xFFF80000`. Fix: after FLOAT_*
  arithmetic / INT2FLOAT / FLOAT2FLOAT, if the result is NaN and no input was
  NaN, return the indefinite (sign set). NaN inputs propagate quieted with
  their payload, as x86 does.

### DT-012 — AF is never computed (fixed)

* Symptom: the stored EFLAGS image differs by exactly `0x10`. Ghidra's x86
  SLEIGH has no AF semantics for add/adc/sub/sbb/cmp/inc/dec/neg, so the
  lifted AF keeps its previous (seeded) value. Only pushfd/lahf and
  daa/das/aaa/aas can observe it.
* Affected: the same 4 CRT functions as DT-007.
* Repro (`DT-012`): `CF = INT_CARRY EAX,#8; OF = INT_SCARRY EAX,#8;
  EAX = INT_ADD EAX,#8` then `EBX = INT_ZEXT AF(0x204)`, with EAX = 8, AF = 0.
* Expected: EBX = 1 (AF = bit 4 of `a ^ b ^ result`). The comparator still
  never compares AF, because the lifter only derives it for the arithmetic
  patterns.

### Fixed earlier in the session (regression guards in repros.py)

| id | root cause | baseline count | examples |
|---|---|---|---|
| DT-001 | p-code-relative branch resolved to `idx+1+off`; Ghidra's convention is `idx+off` (proof: the cmpxchg8b/cpuid/bsf if/else shape `if(c) goto L; …; goto end; L:` only lines up with `idx+off`) | 4 (13 have such branches) | `0x00515b78`, `0x00409da0`, `0x00404970` |
| DT-002 | execution started at the lowest body address instead of the entry | 10 | `0x00690c21`, `0x0067b8f0`, `0x00425070` |
| DT-003 | fall-through past the end of the body (or after a "noreturn" call) ran the next listed op / returned instead of transferring to `next` (1-byte NOP holes inside bodies, 250 functions, must still fall through: `DT-003c`) | 1 (+177 call sites) | `0x00689d70` |
| DT-004 | register file ended at 0x1000: every x87/SSE instruction trapped (FPUInstructionPointer 0x10ac first) | 122 | `0x0046f8c0`, `0x0069d6df` |
| DT-005 | INT_LEFT/RIGHT/SRIGHT with mixed operand widths trapped (div/idiv `[8,4]`, shift by CL `[4,1]`, rcr, bts `[1,4]`) | 164 | `0x00473e70`, `0x00471830`, `0x0062b0e0` |
| DT-006 | CALLOTHER LOCK/UNLOCK (17/18) trapped | 5 | `0x006878e1`, `0x0040c220` |
| DT-008 | x87 80-bit arithmetic/FLOAT2FLOAT not implemented (more were hidden behind DT-004) | 1 | `0x004db5c0` |
| DT-009 | CALLOTHER rdtsc (76) / cpuid* (45–61) trapped (the dump carries no userop table; the lifter now has a built-in x86 one) | 2 | `0x0040a390`, `0x0040a520` |

`repros.py`: 18 repros, 18 pass in the fresh synthetic check. The original
session also recorded 18 pass at lifter `a0596280afe3`; the earlier reference
to 17 repros was a documentation count error.

## Harness limitations

Oracle-side issues: function-boundary decisions Ghidra made, and
emulator/harness modelling. Fixed ones are kept as notes, because they
explain old reports.

* **HL-001 noreturn calls (harness policy).** 50 functions failed at baseline
  as "call → fallthrough": the body ends in a call Ghidra believes never
  returns, but a stub always returns. Now the run ends at such a call on both
  sides. Statically, 143 noreturn call sites go to `FUN_00684e0b`, 51 `__invoke_watson`, 1 each `_abort`
  and `__exit`. Caveat (Ghidra boundary issue): **`__fload_withFB` (2 sites)
  returns normally**, yet Ghidra treats it as noreturn, so the callers'
  code after those calls is missing from their bodies and is untested.
* **HL-002 state seeding (fixed).** Segment-register stores (`mov m16, ss`),
  pushfd's IF/bit 1 and x87 precision differed only because the two sides
  started differently. Both sides now get the Win32 values listed above.
* **HL-003 inconclusive (16 in the fresh seeded sweep).** Thirteen functions
  have unequal write/call log lengths at the traced budget boundary. Two,
  `0x00438030` and `0x00554200`, fault reading `[ESP]` at a stub
  (`fault-esp`); `0x005bf650` has one seed of each kind. The historical
  stock report had 93 budget cases classified as `pass-prefix`.
  Ghidra's mistaken noreturn decision for the returning `__fload_withFB`
  also leaves caller bodies truncated (HL-001); missing body coverage must
  be repaired in the export rather than counted as a lifter success.
* **HL-004 x87 return values of stubbed callees (1).** `0x0067d050` calls a
  float-returning function and consumes ST0 after it. The stub pushes
  nothing, so both sides read an empty x87 register: QEMU uses the stale
  physical register, and the lifted code uses the rotated stack. Fixing this
  needs a stub that pushes a deterministic value when the return site
  consumes ST0 (both sides; oracle via an emulator-only `fld` trampoline).
* **HL-005 branch into the middle of a listed instruction (1, seeded export).**
  `0x00584cd0`: the body contains a misdecoded 5-byte instruction at
  `0x584d4d` while a `jne` targets `0x584d4f` (the real code there is the
  function's `pop/xor/ret` tail). The oracle runs the true bytes; the lifter
  can only dispatch out. This is an overlapping-decode issue in the export.
  It is the only such body in either dump (static census).
* **HL-006 exception pairing (fixed).** `int3` (2 stock) and `int 6` (16 seeded,
  `INT6-swi`; bytes `CD 06`, not `ud2`) were lift-traps; they now pass when the
  CPU exception and the lifted side's interrupt report hit the same
  instruction. Since wave 94 that report comes from the runtime
  (`d2r_interrupt`: `INT 06h raises …`) instead of a lifter trap; the pairing
  rule accepts both spellings and still requires the vector to match
  (LIFTER.md "Software interrupts and privileged ops").
* **HL-007 oracle: RETURN that is not a `ret` (fixed).** Ghidra ends `int3`
  with a RETURN op; the oracle performed a `ret` there by hand. RETURN pcs now
  count only for `C3`/`C2`/`F3 C3` bytes.
* **HL-008 oracle: duplicated store / trace entry (fixed).** Unicorn
  occasionally re-runs one instruction from the same pre-state (TB restart)
  and reports its stores twice. The trace now drops the repeated entry and
  its repeated stores; this affected trace triage only.
* **HL-009 harness: `dt_step` missing in functions with ≥1000 ops (fixed).**
  The op-comment regex expected 3-digit sequence numbers, so 516 large
  functions lost step hooks after op 999. Final-state verdicts were
  unaffected, but traces and the step budget were wrong for them.
* **HL-010 undefined flags / AF.** The flags the SDM leaves undefined are
  masked per instruction (`compare.UNDEF_FLAGS` and count-aware shift/rotate
  masks), and BSF/BSR with a zero source mask only their destination. Later
  defined writes end those masks. AF is never compared (SLEIGH does not model
  it; see DT-007 for where it leaks into memory).
* **Coverage (historical stock sweep).** Mean oracle instruction coverage of passing functions is
  ~58% with 2 seeds; 2,460 stock functions are 100% covered. More seeds raise
  coverage roughly logarithmically (`--seeds 8` for focused runs).

## Wave12 bounded cache correction (2026-10-07)

The inherited `context.py` cache keyed exports and supplements by resolved
path, size and mtime only. Four synthetic cases reproduced stale keys after
same-size edits or replacements with restored mtimes (base export and
supplement separately). Context version 2 additionally keys ctime, device and
inode, matching the function index's filesystem identity policy. This prevents
ordinary local file replacement/edit workflows from silently reusing obsolete
indirect-entry ownership. It is an identity cache, not a content-addressed
integrity guarantee against filesystems that preserve all identity fields.

`python3 tools/recomp/difftest/test_context.py` runs three stdlib test methods
covering these four invalidations and unchanged-input reuse. Before correction:
`FAILED (failures=4)`; after: `Ran 3 tests ... OK`. The existing 21 oracle/harness
guards pass with both GCC and Clang from frozen sources.

A separate bounded corpus used current lifter SHA256
`a89260a928f6d15216873445b60ce48c6e4c7e7f22e1f1cf24f72b5bfb36f03b`
and difftest hash `4e9f496cb8e2`. Both GCC and Clang at C11,
`-Wall -Wextra -Werror`, one compiler at a time, report six passing units / twelve
passing seeds: five bodies (`0x40a3b0`, `0x40b340`, `0x40bde0`, `0x4312b0`,
`0x42c350`) plus interior entry `0x40be97` of `0x40bde0`. The first three
are callers identified in predecessor boot trace inventory
`build/difftest/w10/boot1.txt`; the callbacks are from the lifter owner's
confirmed-gap handoff. Ten seeds return normally. **Both interior-entry seeds
only match oracle fault/lifted memtrap stops**, not completed final states.
Mean reported instruction coverage is 68.1%; two body units reach 100%.

This used a private five-body extraction with an explicit interior-entry seed,
not the complete production module context or hero-screen guest state. External
calls remain doubles. No true semantic divergence appeared in this bounded
selection; it does not resolve HL-003/004/005, certify the inherited broad sweep,
or establish boot, gameplay, network, device or deterministic execution.
The last confirmed interactive milestone remains hero-class selection from
boot-lead's independent evidence; this task did not execute a boot.

Private preparation, frozen inputs, reports, logs and manifests are under
`build/w12-difftest/`; exact reproduction commands and the narrowly scoped ready
package are in `docs/fleet/status/w12-difftest.md`. Both oracle reports have
`inputs_stable: true`. Final live-tree comparison found peer edits to `runtime/include/d2r/fp80.h`,
`runtime/include/d2r/dsound_adapters.h`, `tools/recomp/crt_match.py` and
`tools/recomp/test_crt_match.py`; results remain for frozen inputs. Historical
acceptance above is unchanged.

## Wave13 prefix boundary correction and valid interior state (2026-10-07)

`prefix_check` previously claimed N completed instructions after comparing only
N pre-states, dropping the successor needed to observe instruction N's result.
Two new synthetic methods reproduce four false `pass-prefix` outcomes: changed
EAX, changed defined CF, changed successor PC, and changed CF alongside an
undefined ZF. The comparator now retains N+1 pre-states for N completed
instructions. Equal logs remain required; missing or unequal references are
still inconclusive. Undefined-result masking remains instruction-sensitive.
This fixes a concrete prefix acceptance defect related to HL-003; it does not
resolve all historical HL-003 cases or change old reports.

Before: `Ran 2 tests ... FAILED (failures=4)`. After: both pass, and the full
23-method harness suite passes with GCC and Clang, C11/Wall/Wextra/Werror.
The predecessor's three context-cache methods also pass.

Private authored state now starts the existing alternate entry `0x40be97`
with a frame/stack, strings, zeroed allocation, linked-list sentinel and explicit
stub return triples. Both compilers return normally to the return sentinel,
visit 77 instruction addresses and agree on compared final registers, flags,
memory and 12 stub calls. Mutating returned EAX is rejected. This is one
constructed state under external-call doubles, not captured hero-selection
state, a real calling-convention proof, or x87/numerical equivalence. Unknown
external cleanup still defaults to zero. No game boot was run.

A separate three-body/two-seed check (1,000 instruction, 100 prefix budgets)
keeps the remaining limitations visible:

- HL-005 `0x584cd0`: seed 0 still fails; seed 1 only pairs fault stops.
- Historical HL-003 `0x688ec1`: both seeds expose intermediate flag differences
  after `0x688ecd`, rather than producing a complete reference. Generated code
  omits flag writes there under local flag liveness; trace comparison of such
  omitted intermediate flags needs a defined policy before attributing this
  to a semantic lifter defect.
- Historical HL-004 `0x67d050`: this reduced context returns for seed 0 and
  pairs faults for seed 1. This is **not a fix**: the stub still does not push
  an x87 return. Subset extraction changes available external cleanup facts,
  so this cannot supersede the historical full-context failure.

Evidence, exact commands, hashes and drift:
`docs/fleet/status/w13-difftest.md`; private artifacts under
`build/w13-difftest/`. The bounded check is not a new seeded acceptance sweep.
