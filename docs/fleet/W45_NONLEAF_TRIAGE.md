# W45 nonleaf triage — 0x0067a140

STATUS: bounded triage complete; production repair remains proposed. The retained
FAIL must stay FAIL. The earlier claim that stale prologue flags cause the
memtrap is contradicted by the first data/control divergence. The concrete
seed-0 chain is missing x87 callee results → stale physical x87 slot reuse in
the oracle versus discarded slot contents in the lift → different output and
loop progress → stack descent under incorrect zero callee cleanup → lifted
access to a page absent from the oracle replay. This is not established as a
valid-input arithmetic or flag-liveness bug.

## Evidence and scope

Read `docs/FLEET.md`, both READMEs, recovery status, `CALLEE_STUBS.md`, and the
frozen `build/w45-difftest_recovery/run-m2y3ytu7/` evidence before execution.
Private new evidence: `build/w45-nonleaf-triage/run-wXtbjevl/`.
No production changes, comparator changes, installs, git writes, nested agents,
aggregate builds, or boots. Three additional seeded engine executions total:
one traced oracle seed 0, one frozen lifted seed 0, one read-only instrumented
oracle seed 0. All serial under nice 10. The first probe setup failed before
execution (missing index entry field); `probe2.py` corrects setup in a distinct
file. Existing outputs were not overwritten. Remaining execution allowance: 3.

Ghidra skill used. Existing `/Game.exe-af0ea9` was analyzed and both indexes
complete. Metadata SHA-256 matches the frozen PE:
`631066c1649c4ea9ffe48bf97e24c00bca1f7a6759c21150f1a79982589adaaf`.
`ghidra.json` retains caller/callee disassembly only inside ignored build.
`source-hashes.json` fingerprints the actual harness, trace input, image,
stub table, lift, PE, p-code, oracle and comparator used.

All three existing regime reports retain seeds 0/1/3 FAIL at 0x67a1b8 and seed 2
PASS with oracle fault/lifted memtrap. Seed 2 is not a returned execution.
The two 0x679190/0x679250 rows remain separate untriaged-liveness results;
this lane did not execute or reclassify them. Detailed causal replay below is
seed 0/default only; no assertion that the full path was traced for every seed.

## First observable cause, not merely first reported difference

`probe2.log`, `oracle.json`, and `lifted.json` reproduce the retained lengths:
4,163 oracle versus 21,669 lifted instruction snapshots. Indexes below are
zero-based. Snapshots describe state before the named instruction.

- Prologue 0x67a143 has elided flag writes and therefore an early trace-image
  difference. It is not the cause of the diverging branch: both paths stay
  equal through trace index 191; relevant conditions are freshly computed by
  later comparisons. GPRs stay equal through index 180.
- First differing whole write is index 59, at 0x67a1dd, address 0x0ffeffdc,
  width 8: oracle 368640000 (0x15f90000), lift 0. This is the fourth loop
  iteration, EDI=64. The retained report's byte-write index 250 refers to the
  first differing byte of that same store, not an earlier flag-driven store.
- First GPR difference is index 181 at 0x67a1e3: EAX 368640000 versus 0,
  after loading that result. At index 189, 0x67a1f9 compares EBX/EDX:
  oracle 5624/65535, lift 65535/65535. Its freshly computed ZF is 0 versus 1.
- Branch 0x67a1fe, index 191, consequently differs. First different PCs at
  index 192 are oracle 0x67a200 versus lifted 0x67a21d. No stale prologue ZF
  is consumed here. A flag-elision fix is not justified by this evidence.

## x87 and call contracts

Ghidra confirms callees 0x40b330 and 0x40b350 each take a stack argument,
produce an x87 result, and have four bytes of callee cleanup. Neither is the
integer-only conversion helper suggested by the old CLI example's label.
Their bodies are absent from this six-function export. The frozen index-based
stub table therefore defaults both cleanup values to zero (confirmed in
`probe2.log`), and seeded/pinned stubs update only EAX/ECX/EDX. Neither stub
provides the required x87 push. Pinning 0 or 1 cannot repair either omission.

`fpu-trace.json` captures the unmodified oracle through a read-only hook. At
entry its tag word is 0x5555, TOP=0, physical values zero; the oracle explicitly
sets control word but does not seed a shared complete x87 stack/tag state.
The lifted harness clears its register storage and sets the control word.
The caller's temporary push/pop leaves a physical 9600 value in oracle slot 7.
Missing callee pushes cause two extra x87 pops per iteration. In iteration four,
TOP reaches 7 at 0x67a1bd and the tag word is 0xffff (all empty), yet the oracle
multiplies the retained physical 9600 by 38400 and stores 368640000. The oracle
status remains without a reported stack exception in this trace. This observation
is not a claim that reading an empty x87 stack is architecturally valid.

The lifted pop sequence shifts logical ST1..ST7 down without preserving the
old ST0 in the bottom slot; its TOP helper only adjusts TOP. The old physical
9600 consequently never returns through the lifted stack. Its conversion stores
remain zero. Missing return semantics expose a disagreement in invalid/empty
x87 stack handling and physical-slot preservation. Do not patch the lift merely
to imitate this oracle empty-tag behavior; correct the contract/preconditions
and establish architectural stack-fault behavior with an independent authored
fixture before selecting a runtime/lifter change.

## Why the memory trap and apparent successful seed are misleading

Oracle executes 80 loop iterations, 77 output updates and 160 stub calls, then
returns. Lift executes 504 loop heads, zero output updates and 1,007 completed
stub calls. With cleanup incorrectly zero, two argument pushes cost 8 bytes per
iteration on both sides. The frozen harness maps only the oracle's captured
pages. The longer lifted loop's next call push reaches 0x0ffeeffc at 0x67a1b8,
below the captured stack page. This is a downstream replay memtrap, not the
first semantic difference and not proof of a hardware stack guard violation.
Even oracle return is not a sound full-ABI result: unremoved arguments also
occupy the stack where restored registers would normally be found.

These are plausible-random states, not validated game objects. ECX inputs for
seeds 0..3 are 0x4ba056af, 0x7e324aa0, 0xd01970e3, 0x06976695. The oracle maps
arbitrary eligible user pages with generated contents; mapped does not mean a
valid object. Seed 2's ECX exceeds the 0x80000000 user ceiling. Its first object
read at 0x67a149 is therefore predicted to fault from source/input inspection,
consistent with the recorded fault/memtrap PASS; that exact stop PC was not
newly executed. Keep that pass limited to matching-fault evidence.

## Minimal repair proposal and authored regression specification

1. Difftest/corpus owner: provide explicit, reviewed four-byte cleanup for both
   callees even when their bodies are absent. Do not infer arbitrary ABI from
   integer pins or change the global unknown-cleanup default to four.
2. For this row, integer-only pins cannot model the required ABI. Supply an
   explicit x87-return contract with matching push/TOP/tag behavior on both
   engines, or include the two callee bodies in a bounded native chain. Validate
   the input object and x87 preconditions. A modeled x87 return still certifies
   only that chosen contract, not the real callees or full game behavior.
3. Independently address initial x87 state and masked stack faults/physical
   slot preservation with the fp80/lifter and oracle owners. No verdict upgrade
   is justified pending valid-contract differential evidence. Retain the frozen
   failure and both liveness rows unchanged; do not weaken flag/memory checks.

Proposed independently authored regression (no game bytes): caller with a
mapped output buffer and loop counter; push one scalar argument; call a
synthetic callee returning an exact x87 1.0 and cleaning four bytes; multiply
by an exactly representable integer and store through FISTP. Repeat more than
eight times to cross TOP wrap. Assert expected stores, fixed post-call ESP,
TOP/tag balance and exact call log, using the unchanged comparator. Add a
negative case where the x87-return contract is deliberately omitted: it must
remain unsupported/untriaged/failing, never gain equivalence from matching
integer pins. Separately author an empty-stack fault and physical-slot reuse
fixture with explicit initial tags, CW and known slot values, and compare to
an architectural reference before treating Unicorn's result as authoritative.
This production regression is specified, not installed or claimed passing.

An authored read-only evidence regression **is** implemented in `verify.py`:
it asserts the first write/GPR/PC differences, empty-tag reuse, loop/call counts,
all retained regime verdicts, and frozen hashes. It is not a substitute for the
proposed synthetic execution regression or for the predecessor's 53 tests.

## Verification

Commands actually run:

```sh
nice -n 10 build/venv/bin/python -B build/w45-nonleaf-triage/run-wXtbjevl/probe2.py
# seed0 ('fail', 'lifted memtrap @ 0x0067a1b8 0ffeeffc 4 w') lengths 4163 21669
# call_count 160 1007
nice -n 10 build/venv/bin/python -B build/w45-nonleaf-triage/run-wXtbjevl/fpu_probe.py
# status ok calls 160
nice -n 10 python3 -B build/w45-nonleaf-triage/run-wXtbjevl/verify.py
# PASS: frozen hashes; first write/GPR/PC divergence; x87 empty-tag reuse; loop/call counts; all three retained regimes
# Seeded executions by this lane: 3 (2 oracle + 1 lifted), serial nice 10; no new verdict promotion
```

Replay scripts are one-shot evidence producers. Re-run in a fresh private
output directory, never overwrite this run. The read-only verify command is
safe to repeat. Aggregate tests were deliberately not run, as instructed.

NEXT: assign the difftest/fp80 owners the authored x87-return/cleanup regression
and explicit stack-state contract first; then rerun this single body with a
validated object and correct callee ABI before expanding the corpus. Correct
`CALLEE_STUBS.md`'s causal flag claim and misleading callee label in its owner's
lane. No production patch proposed solely from the prologue flag mismatch.
