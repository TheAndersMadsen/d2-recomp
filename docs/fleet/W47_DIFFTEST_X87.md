# Wave 47 explicit x87 callee contracts

STATUS: implementation and bounded verification complete. Original 0x67a140
FAIL is retained. The new modeled run is conditional evidence, not a repair
or verification of the two real callees or a canonical corpus promotion.

## Grounding and interface

Read FLEET.md, fleet README, WAVE47, W45_NONLEAF_TRIAGE and CALLEE_STUBS;
preserved inherited dirty changes before edits. W45's existing Ghidra-grounded
facts establish four-byte callee cleanup and an x87 return for 0x40b330 and
0x40b350. No new RE, exports, relifts of the image, boots or installs were
performed. Read the ghidra-analysis skill before using retained analysis.
CALLEE_STUBS's old causal flag explanation is superseded by W45 triage.

New repeatable CLI:

```
--callee-contract ADDR=CLEANUP[=X87_INT]
--callee-contract 0x40b330=4=1 --callee-contract 0x40b350=4=1
```

CLEANUP is an explicit ret-imm16 byte count (0..65535), overriding only that
callee's inferred cleanup. Optional X87_INT is an exact signed-int32 constant
pushed as an 80-bit x87 return. The example's 1 is deliberately a **test
model**, not the observed result of either real callee. Omitting X87_INT
changes cleanup only. Unknown callees retain existing defaults. Duplicate,
malformed and out-of-range CLI contracts are rejected.

Integer pins/seeded triples and their ring consumption remain independent.
Native bodies bypass contracts; noreturn calls stop before applying them.
Both engines push a matching extended value and update TOP; the lifted side
rotates logical ST registers, while Unicorn writes the corresponding physical
register and tag. When any x87-return contract is configured, initialization
explicitly selects empty tags and TOP=0; legacy runs retain prior initialization.
Normal pushes require available stack space. This does not implement or
certify masked stack overflow/underflow semantics.

A D2DX trailer follows the existing D2DP table, with sorted fixed-width records
(address, cleanup, has-x87, int32-bits). The harness rejects malformed,
truncated, duplicate, unsorted and invalid records or trailing bytes. Legacy
D2DS/D2DP readers' behavior is preserved. image.py was not edited: run.py
appends the new trailer. Contracts enter the cache key and report metadata.
Comparator and verdict taxonomy are unchanged.

## Authored regression

Five new tests execute independently authored x86 and p-code, with no game
bytes. The main fixture performs twelve argument-push/call/FIMUL/FISTP
sequences with an older x87 value live below each returned value. It checks
exact stores, all call ESPs, final ESP, TOP through compared FNSTSW stores,
retention of the older value, and final empty **oracle** tags. It runs in
binary64 and exact fp80 modes with constants 1, -7, 0, INT32_MIN/MAX (multiplier
1 for endpoints). Negative controls omit the push, change its return, or omit
cleanup only on the lifted side; all must remain FAIL. Other tests cover CLI
reporting, parser bounds and malformed trailers.

Full lifted tag tracking is still incomplete: existing p-code pops do not
maintain FPUTagWord, and final x87 state is not part of the comparator. The
regression therefore does not claim lifted tag-word equivalence. Values and
TOP are made observable through compared memory stores. Physical-slot reuse
on an empty stack and architectural stack exceptions remain out of scope.

## Verification and bounded real target

Private evidence: `build/w47-difftest-x87/`. `inherited/` preserves the starting
owned sources; `frozen/source-hashes.json` pins sources, tests, runtime and
metadata. `target-input-hashes.json` records PE, six-function export, metadata,
wrapper and inherited default report. Nothing was written outside owned paths.
Tests and compilers ran serial under nice 10; no aggregate gate was run.

Commands actually run:

```
nice -n 10 build/venv/bin/python -B build/w47-difftest-x87/verify.py
# difftest_x87_test: Ran 5 tests in 13.948s; OK
# callee_stubs_test: Ran 12 tests in 6.566s; OK
# test_difftest: Ran 23 tests in 3.673s; OK
# difftest_scale_test: Ran 6 tests in 0.078s; OK
# difftest_recover_test: Ran 12 tests in 0.078s; OK
# gcc exit 0, no diagnostics
# clang exit 0, no diagnostics
```

The verification driver records the five complete logs and compiles harness.c
with both compilers at `-std=c11 -Wall -Wextra -Werror`. All **53 inherited
plus 5 new tests** pass. GCC/Clang compilation is separate from the executable
regression runs, which use the default compiler.

```
nice -n 10 build/venv/bin/python -B build/w47-difftest-x87/target2.py > build/w47-difftest-x87/target-summary2.log 2>&1
# cleanup_only rc=1 inputs_stable=True fail
# seeds 0/1/3: fail, lifted limit @ 0x0067a1dd; seed 2: pass
# x87_model1 rc=0 inputs_stable=True pass
# seeds 0/1/2/3: pass
# PASS: corpus input and inherited report hashes unchanged
```

These are two bounded regimes of **one target**, 0x67a140, four seeds 0..3,
one worker, instruction budget 200000, prefix 20000, exact fp80 wrapper pinned
to the frozen real lifter, no cache/context generation. Exact argv is retained
in `cleanup_only-command.json` and `x87_model1-command.json`; reports are in
`frozen/build/{cleanup_only,x87_model1}/`. Do not rerun the evidence-producing
driver into these directories; use a fresh private frozen tree.

Cleanup alone removes the downstream stack descent but does not resolve the
missing-return divergence. Constant-1 contracts compare equal with returned
executions for seeds 0/1/3. Seed 2 remains oracle fault/lifted memtrap matching,
not a returned execution. These are the inherited randomized object states,
not validated game objects. The original uncontracted FAIL and both liveness
rows remain unchanged; no baseline or milestone was updated.

Initial `target.py` failed at output-path validation before any target execution
because a frozen runner requires outputs inside its own ignored build tree.
`target-summary.log` and `cleanup_only.log` retain this setup failure;
`target2.py` corrects the path. An initial CLI fixture used the wrong memory
case shape; the corrected committed fixture passes.

```
python3 -B build/w47-difftest-x87/drift.py
# PASS: owned files and verified dependencies match frozen hashes; comparator unchanged
# Other concurrent drift: ['runtime/src/excel_compile.c', 'runtime/include/d2r/excel_compile.h']
python3 tools/repo_guard.py tree
# repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
git diff --check -- tools/recomp/difftest/emu.py tools/recomp/difftest/harness.c tools/recomp/difftest/run.py
# exit 0, no output
```

A final drift recheck additionally recorded runtime/src/tbl_test.c,
runtime/src/tbl.c and runtime/include/d2r/tbl.h. Excel/TBL drift is outside
this lane and outside the actual harness include closure (cpu.h -> address_space.h; fp80.h -> cpu.h). It was not overwritten.

NEXT: validate a concrete caller object and include/independently model the two
actual callee computations in a bounded chain. Assign full x87 tag/stack-fault
semantics to the fp80/lifter owner; do not infer them from empty-tag Unicorn
behavior. Correct stale claims in CALLEE_STUBS in its owner's lane.
