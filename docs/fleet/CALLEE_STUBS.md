# CALLEE_STUBS — oracle-grade verification of non-leaf corpus functions

Non-leaf bodies call unresolved addresses. The harness already stubs every
call out of a body identically on both sides (seeded EAX/ECX/EDX triples,
k-th call -> triple k % 64). This lane adds ADDRESS-KEYED stub pins on
top: for a selected callee, every call to it returns a CHOSEN value — so
isolated non-leaf bodies verify like leaves, and the verdict reads
"verified modulo stubs".

## Trust model

A stub is a trusted input, never verified: the oracle defines each pinned
stub's return, the lifted build gets the identical pin, and the compare
covers everything EXCEPT the stubbed callees — GPRs/EIP, modeled flags
(except AF), memory, every call site (target, ESP, ret), stop point. A
wrong pin can steer both sides down the same wrong path equally: a pinned
run certifies the body relative to its stub contract, not the callees.
Mitigation: run the same body under independent regimes (seeded triples,
pin=0, pin=1); agreement is evidence for the sampled inputs only.
Noreturn calls keep priority over pins; flags are not stubbed (the
pre-call image passes through); pins supply integer returns only.

## CLI + semantics

    run.py --stub ADDR=RET[=NAME]     # repeatable; e.g.
    run.py --funcs 0x67a140 --stub 0x40b330=0=__ftol2 --stub 0x40b350=1

A pinned call returns RET in EAX with ECX = EDX = 0 (both deterministic,
both sides), pops the return address + ret_n (stub table / contract
bytes / 0), continues at the return address, and is still logged — the
full call log is compared. Pinned calls do NOT consume the seeded triple
ring. One parse feeds both sides: `emu.Oracle(stubs=)` and the lifted
harness via the stubs.bin "D2DP" trailer (image.py `dump(..., pins)`,
harness.c `pin_val`). Pins enter the cache/static key and report meta
(`stubs: [{addr, ret, name}]`); per function the report records
`stub_hits`. Serializer rejects duplicates/out-of-range values, the
harness rejects malformed trailers, legacy D2DS files keep triples.
`--callee-contract ADDR=CLEANUP[=X87_INT]` (W47_DIFFTEST_X87.md) models
explicit cleanup + an optional signed-int32 x87 push, separate from pins.

## Selection integration

`scale.py select --nonleaf-float N` reserves N slots for NON-leaf
FLOAT-hinted census candidates in no earlier pool (leaf strata and
`--nonleaf` drop float rows), computed jumps excluded, `--exclude`
honoured, disjoint from leaf picks, banded, deterministic. Real census
(13,048 fns): pool 139 non-leaf float candidates <= 200 insns (172 <=
800); e.g. 6 of 139 picked banded (build/glm2-callee-stubs/
nonleaf_float_entries.txt). The consumer exports p-code, prepares the
module, extracts each callee from the CALL ops, and pins them per run.

## Demonstration — the 6 non-leaf census FISTP functions

FISTTP_SHAPES.md: 16 FISTP sites in 10 functions; 4 verified corpus
leaves, 6 that could not enter the leaf-only flow. Stubbed widening runs
them end to end (module `gameexe114dfistp`, fp80-standalone lifter,
seeds 0-3, budget 200k/20k, jobs 1, 14 distinct callees pinned for the
pin runs) — all three regimes (default seeded triples, all pins = 0,
all pins = 1) give **3 pass / 2 untriaged-liveness / 1 fail**:

- `0x00605080`, `0x00605f00`, `0x0061bce0` VERIFIED-IDENTICAL in all
  regimes, all seeds — the first oracle-graded non-leaf FISTP rows
  (e.g. `0x605f00`: pin 0x605210 hit 256x per seed set).
- `0x00679190`, `0x00679250` UNTRIAGED-LIVENESS: 13k/26k stubbed calls in
  `__chkstk`-family loops, budget-bound seeds whose prefix agrees except
  liveness-elided dead flag images.
- `0x0067a140` FAIL in all regimes (seed 2 passes). W45_NONLEAF_TRIAGE.md:
  first divergence is missing x87 returns; wrong callee cleanup then
  descends the stack (not the earlier flag-elision reading).
  `--callee-contract` models cleanup + constant x87 returns; still fails.
  Bounded real-callee chains are the open follow-up.

Fresh closure rerun (2026-10-08): frozen tree copied to
`build/glm2-callee-stubs/demo-r2/`, all regimes re-run — identical
3/2/1, same per-seed outcomes, `inputs_stable=true`.

## Limits

Unknown cleanup defaults to zero on both sides (a shared wrong cleanup
can hide a contract error); zeroing ECX/EDX is chosen policy, not an
observation of the real callee. Pinned loops stay subject to the
budget/prefix taxonomy; no outcome is promoted because a pin was used.
Final x87 state is not compared — float evidence must reach outputs.

## NEXT

Widen the float corpus to non-leaf FISTP functions (the
glm2-gameexe-float-corpus NEXT — done above for the fistp module; extend
via `--nonleaf-float` + per-callee pins), then real-callee chains for
`0x67a140`.
