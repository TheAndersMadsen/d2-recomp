# Standalone FP80 validation — instruction-policy repair (2026-10-07)

This dossier supersedes the earlier GLM verdict that adding DE to FST was a
proven correction. Scope is the standalone value library, its tests and this
dossier. CPU/lifter integration is not implemented or accepted here. No claim
is made that eight emitted-path gaps have become supported.

## Primary contracts and source hierarchy

Sources are Intel SDM revision 093: [Volume 1, 253665-093](https://cdrdv2-public.intel.com/929351/253665-093-sdm-vol-1.pdf)
and [Volume 2A, 253666-093](https://cdrdv2-public.intel.com/929353/253666-093-sdm-vol-2a.pdf).
The frozen PDFs have SHA-256:

- Vol.1: `f6ffc430dfa2dada4f791b1ecb462810e59827befe9a9c23f9160941eea642f9`
- Vol.2A: `87c5acb6f27e24d9d364841a0d2346c91a8482e36f403409954e2d2a8c817bac`

All descriptions below paraphrase the sources; there are no extended quotations.
The instruction-specific reference takes precedence over a general instruction
classification. Vol.1 §8.5 directs readers to the instruction reference for
applicable exceptions. Table 8-9 groups narrow FST and FIST with arithmetic,
and §8.5.2 gives a general denormal-operand rule. That grouping alone does not
settle which exceptions these particular instructions signal.

Vol.2A FST/FSTP (printed pp.3-386–387) explicitly excludes #D when storing a
denormal and lists #IS, #IA, #U, #O and #P. FIST/FISTP (pp.3-347–348) lists
#IS, #IA and #P, without #D. Accordingly narrow stores and integer conversions
do **not add DE**, for either true subnormal or pseudo-denormal sources.
Existing sticky DE is preserved. Narrowing still applies invalid, overflow,
underflow and precision handling; integer conversion retains invalid and
precision handling. Stack faults are outside this value-only API.
This interpretation is primary-source grounded, but has not been tested on
real x87 hardware. Emulator flags cannot supply that missing evidence.

## Rounding and NaN policies

Vol.1 §4.9.1.5 (starting p.4-23), Table 4-12 and §8.5.5 test tininess after
rounding at destination precision, with the exponent unrestricted. x87 PC
participates in this rounding; masked underflow also requires inexactness.
This is not a test of the final delivered encoding alone. For example,
`(2^64-1)*2^-16446` can deliver minimum normal with UE at PC64, while PC53
rounding eliminates tininess. `round_core` retains this behavior. Overflow
responses are described by Table 4-11, not the tininess table.

Reduced-PC subnormal results use quantum `2^(emin+1-p)`. The exact references
and tested Unicorn values corroborate this format-anchored lattice across
PC24/53/64. Vol.1 §8.1.5.2 supplies the precision-control context; this bounded
software evidence does not substitute for hardware boundary tests.

NaN handling is in **Table 4-8**, not Table 4-7. In mixed quiet/signaling pairs,
the quiet operand supplies the result; same-class pairs select by larger
significand, with signaling results quieted. Equal-payload opposite-sign ties
are not resolved by the table. Positive-sign preference is a selected policy
corroborated only by the tested emulator cases.

Combined flags remain explicitly hardware-unverified: negative minimum
subnormal FSQRT returns indefinite with IE|DE; minimum subnormal divided by
zero returns infinity with ZE|DE; a quiet NaN operand suppresses DE from the
other operand. Vol.1 §4.9.2 establishes exception priority but does not prove
all these simultaneous flags. Reference tests pin the chosen policy; matching
those references cannot independently establish hardware behavior.

## FSQRT and exact arithmetic

The retained FSQRT algorithm uses integer Newton iteration followed by 64
restoring fractional steps and an exact sticky remainder, then one rounding
through `round_core`. Vol.1 §8.1.5.2 makes FSQRT PC-sensitive. Vol.2A FSQRT
Table 3-39 (p.3-384) and its #IA/#D/#P list, together with Vol.1 Table 8-10
and NaN rules, support the special-value handling. Negative zero is preserved;
negative nonzero is invalid; signaling NaNs are quieted. Positive finite
inputs have exact roots in `[2^-8222.5, 2^8192)`; rounding may reach the upper
endpoint but cannot overflow or underflow extended precision.

The original 172 regression checks are retained with corrected store
expectations and subnormal names, supplemented by a signed RC/width matrix
covering exp=0 with J=0 and J=1, sticky flags, invalid/overflow preservation,
combined-policy examples and the PC64 counterexample. Discriminating C checks
are regression vectors, not executed mutants. Private verification separately
runs alternate reference policies and mutated store implementations.

The prior 419-check suite includes 800,000 host differential samples at
PC24/PC53 and one million integer identities. It proves no universal host-double
compatibility. Both `1` and `2^-53` are exactly representable binary64 inputs,
but their PC64 sum is `3fff:8000000000000400`, with no inexact flag; binary64
nearest-even produces `1`. The emitted CPU/lifter bridge must be measured
separately before claiming preservation of its 411 supported cases or closure
of any of its eight gaps.

## Reproducible evidence and limits

The exact candidate, dependencies, primary PDFs/text, ownership metadata,
commands, logs, reference-policy adaptations, manifests and live drift are in
`build/astra-fleet-wave4-20261007/fp80_policy_repairs_round3/`.
From the repository root, run its `verify.py`; it compiles only frozen inputs,
serially, with GCC O2 and Clang ASan/UBSan, C11, warnings-as-errors,
`-fno-strict-aliasing -frounding-math -ffp-contract=off`.
The artifact report records actual results and hashes, rather than treating
historical runs as new verification. Exact dyadic and independently squared
FSQRT midpoint references are reused from the prior independent review.

`fp80_oracle.py` retains 55 exact value assertions. Unicorn 2.1.4 does not
reliably report x87 exception flags in this setup. Agreement is limited to
asserted values; known FSCALE precision/NaN and pseudo-denormal discrepancies
exclude blanket emulator fidelity. No host long double is used by the library.

Not provided: FPREM/FPREM1, FXTRACT, F2XM1, FYL2X, FYL2XP1, FPTAN, FPATAN,
FSIN, FCOS, FSINCOS, FBLD/FBSTP, stack/TOP/tag management and stack faults,
condition codes C0/C2/C3, full environment/control/status save/restore behavior,
and unmasked exception delivery. CPU/lifter wiring, full x87 support, game
boot/menu/gameplay and Apple SDK/device fidelity remain unverified.

## Proposals outside ownership

Root should update `docs/reversing/FP80.md` to this instruction-specific DE
policy, Table 4-8 citation, primary tininess contract and FSQRT availability.
Root owns build integration; CPU/lifter owners must map precision, rounding,
status and stack semantics and run actual emitted-path regressions. Convert
each gap only after its integrated test passes. No canonical promotion is
part of this package. Real x87 tests should eventually cover store denormals,
pseudo-denormals, equal-payload NaN ties and simultaneous exception flags.
