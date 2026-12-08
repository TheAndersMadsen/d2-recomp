# SW_EXACT — reference-exact fnstsw for the fp80 lane (wave 44, glm2-sw-exact)

Mission: make the lifted fp80 status word match the reference `fnstsw` —
the last non-passing float-corpus row, `FUN_00604fe0` (DT-010 class).

## Root cause (reproduced, not inferred)

Instrumented harness over the corpus's own lifted TU + seeds
(build/glm2-sw-exact/repro/): seed 0 produced EAX 0x9c663002 vs reference
0x9c663000; seed 3 produced 0x2920 vs 0x2900. The extra bits are **DE**
(seed 0) and **PE** (seed 3), both **spurious** — the sticky EXC ledger
accumulated them where the reference engine raises nothing:

1. seed 0: `fld qword [esp+0x18]` loads subnormal double
   `0x000000062002f3b0`; fp80's `from_ieee` widened it exactly (se 0x3BEF)
   **and set DE** (fp80.h's FLD contract). The reference keeps DE clear.
2. seed 3: `faddp` of 360.0 + 4.01e-25 is inexact at 64-bit mantissa;
   `round_core` **set PE**. The reference keeps PE clear.

An oracle probe matrix (build/glm2-sw-exact/repro/uc_flags*.py against
Unicorn 2.1.4 x86-32 — the corpus ground truth, FPUCW 0x027F) shows its
`fnstsw` surfaces **no DE/PE/OE/UE on any arithmetic, load, store, compare
or round op, and no IE at all** (even 0/0 reports ZE only); divide-by-zero
alone sets ZE. C0..C3 and TOP are tracked normally. (Prior briefs read the
comparator columns backwards: expected=reference=0x…3000/0x2900,
got=lifted=0x…3002/0x2920 — the lifted bits were spurious, not missing.)## Rule table as implemented (fp80.c bridge layer)

| event | d2r_fp80_* primitive flags | bridge -> sticky EXC ledger | reference fnstsw |
|---|---|---|---|
| divide by zero (1/0) | ZE | ZE | ZE ✓ surfaced |
| invalid (sqrt(-n), SNaN quiet, 0/0) | IE | IE | never surfaced; kept (golden-pinned) |
| denormal m32/m64 FLD source | DE | — (filtered) | never surfaced |
| extended-denormal operand (arith/compare) | DE | — (filtered) | never surfaced |
| inexact result (arith/round/store) | PE (+C1) | — (filtered) | never surfaced |
| overflow / underflow (masked) | OE/UE (+PE) | — (filtered) | never surfaced |
| FIST/FISTP inexact | PE | **PE** (full ledger) | n/a (ledger pinned by fist gate) |
| FIST/FISTP out of range | IE + indefinite | **IE** (full ledger) | n/a (ledger pinned) |
| round-up | C1 flag | C1 **byte** (bit 9 when composed) | byte kept; reference bit 9 unverified |

So `d2r_x87_sw_exact` (cpu.h composition, unchanged) now reproduces the
reference word because its EXC input carries only the reference-scoped
set. Value semantics are untouched — `round_core` still rounds once,
exactly, at guest PC/RC. fp80.c gained `d2r_x87_status` (the long-declared
composition body; behavior-identical to the cpu.h inline, pinned equal by
the new suite).

## Golden evidence (runtime/src/fp80_test.c, 50 checks, gcc+clang clean)

- corpus words: FLD m64 subnormal -> EXC 0, composed 0x3100/0x3000;
  faddp 360+4e-25 -> EXC 0, composed 0x2900; 1/0 -> EXC ZE, composed
  0x3004; ES/B set iff IE unmasked (CW 0x037E). Ledger rules kept: FIST
  3.5 -> PE+C1; fistp +2^1041 -> IE + indefinite (the FUN_0069d0be edge);
  div-by-zero -> ZE; sqrt(-1)/SNaN -> IE.
- primitive rules (IA-32): 1/3 -> PE|C1 (+PC53 round-down), 2.5 tie ->
  even/no C1, 2.625 -> 3/C1, 0/0 -> IE, 1/0 -> ZE+inf, denormal load -> DE,
  overflow -> OE|PE|C1+inf, underflow -> UE|PE+subnormal.
- TOP: push x3 -> 5, pop -> 6, wrap x9/x12; composed 0x3800 at TOP 7.

## Before / after (the corpus row, exact EAX)

| seed | before | after | reference (comparator expected) |
|---|---|---|---|
| 0 | 0x9c663002 | **0x9c663000** | 0x9c663000 |
| 3 | 0x00002920 | **0x00002900** | 0x00002900 |

## Downstream effect — float corpus rerun (documented flow, my dirs)

`run.py ... --lifter pcodelift_fp80.py --workdir build/glm2-sw-exact/sw-run1`
: **23/26 pass outright** (was 22 + 1 fallback-recovered fail);
float-op rows **12/12 verified outright** (was 11/12); zero lift-traps,
zero new divergences, zero comparator edits. The 3 non-pass rows are the
pre-existing UNTRIAGED-LIVENESS controls; the `--only-failed --merge`
fallback is a no-op (empty selection — nothing to recover). 5-module
roll-up (scale.py report): **119/128 VERIFIED-IDENTICAL, 0 DIVERGED** —
the count is unchanged because the row was already counted via the
binary64 fallback; what changed is that the fp80 primary verifies it
outright, closing the documented sticky/TOP divergence. Known remaining
surface (no corpus exposure today): a fnstsw read directly after FIST or
an IE-generating op would still surface full-ledger bits where the oracle
raises none; C1-after-round differs from the oracle's never-set bit 9.
