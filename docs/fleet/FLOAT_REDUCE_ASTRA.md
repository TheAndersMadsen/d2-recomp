# FLOAT_REDUCE_ASTRA — frozen-row reductions (2026-10-08)

Verdicts: 0x604fe0 = resolved reference-vs-fp80 status semantics;
0x4b7180 = comparator prefix-boundary/liveness policy limitation, not float.
No new lifter bug established. Only the three assigned documents were edited.
The brief's “two DIVERGED-FLAGS” label is stale: widen2_tables.md actually
lists both inherited widen rows as DIVERGED; 0x4b7180 has has_float=false.
The 119/128 headline belongs to a different five-section roll-up.

## Evidence and reproduction

Run the executable Python block via the command in [outbox](outbox/astra-float-reduce.md).
It repeats run.py's oracle/seed/harness/comparator flow, using frozen cases
and executables; index construction and the extended case are memory-only.
Before: build/glm2-gameexe-float/float-run1; integer case:
build/glm2-gameexe-widen/triage-4b7180-s1 (referenced by widen2's aggregate).
After: build/glm2-sw-exact/repro/float-run1/harness_new; sw-run1's
per-function binary was pruned. Frozen inputs/evidence remain read-only.
Full real outputs and gate results are in the outbox; no disassembly is copied here.

## 0x604fe0 — two exception producers, one observer

Seed 0 dependency chain: load @0x604fe9 → compare @0x604fec →
status transfer @0x604fee → EAX; intermediate 0x9c663100/0x9c663102,
final expected/got 0x9c663000/0x9c663002. The seeded binary64 input is
0x000000062002f3b0: nonzero subnormal, widened exactly to normal fp80.
The frozen trace_exc.txt first sets EXC=02 before 0x604fec: load produces DE;
the comparison and status transfer merely expose it. TOP=6 agrees.
Minimal synthetic witness: FLD m64(minimum subnormal); FNSTSW AX.
Fresh Unicorn output: SW=3800 EXC=00; ISA requires DE (SW=3802).

Seed 3 chain: negative input loaded @0x604fe9 → sign comparison →
addition/pop @0x605002 → EXC=20 at 0x605004 → later status reads → EAX.
Actual seeded input is 0xbae34e8800000000 = -4.990681185226418e-25;
the older SW_EXACT prose/probe's positive ~4e-25 is not the exact seed.
Adding it to 360 rounds back to 360; PE persists after later C1 clearing.
Final expected/got: 0x00002900/0x00002920; TOP=5 and C0 agree.
Minimal producer with initialized operands: one addition, then status read.
Self-contained synthetic witness: FLD 360; FADD m64(2^-60); FNSTSW AX.
Fresh Unicorn: SW=3800 EXC=00; ISA requires PE (SW=3820).

CW=027F means PC=53, RN, all exceptions masked, not PC=64.
At 360, PC53 spacing is 2^-44; the seed magnitude is far below half an ulp.
Its exact sum is nevertheless different from 360: masked precision loss sets PE.
FLD m64 subnormals set DE even when widening is exact; FLD m80 differs.
Masking suppresses delivery of an exception, not its sticky status bit.
These are architectural flags, not undefined flags that a comparator may ignore.
See [Intel SDM Vol.1 §§8.5.2, 8.5.6](https://cdrdv2-public.intel.com/789574/253665-sdm-vol-1.pdf).
The fp80 primitive behavior agrees with those rules. The {IE,ZE} bridge
deliberately narrows the exposed ledger for this reference; “spurious” means
spurious relative to Unicorn, not to IA-32. FIST retains its separate full ledger.
Fresh replay: old harness seeds 0/3 fail, 1/2 pass; after harness all 4 pass.
Frozen fp80_test_gcc: `runtime fp80: PASS (50 status-word checks)`.
Verdict: resolved DT-010 reference gap; no pcodelift.py/fp80.c patch proposed.

## 0x4b7180 — first mismatch is not the reason liveness rejects

Seed 1: stack subtraction @0x4b7183 changes defined PF/SF/OF from 1 to 0;
the lifted TU elides those dead writes and retains 1. Stack/register values agree.
47-instruction body → 20,000-state prefix → first dead write at index 2 →
actual rejection at final state index 19,999. No differing interval changes
its pair of values before reconvergence. All pc/GPR snapshots agree;
all 5 writes and 0 calls agree. The original long run stops on page budget.
Final local chain: comparison @0x4b71b0 (index 19,998) → branch observer
@0x4b71b4 (19,999) → successor @0x4b71e4 (20,000).
The comparison's PF/SF definitions are elided; its ZF definition is retained,
and the branch reads ZF only. Its successor will overwrite the dead flags.
Minimal policy witness: one dead compare write, one final pre-state snapshot;
PF/SF expected/got=0/1 reopen at the last snapshot. dead_flag_prefix explicitly
rejects any open interval starting at n-1, even when earlier intervals qualify.
One extra replayed instruction preserves the mismatched pair and witnesses the
same branch target: unchanged comparator returns `untriaged-liveness` at 20,001.
This is a boundary-sensitive conservative classification, not an undefined-flag
or x87 semantic issue. No completed-function VERIFIED claim is warranted.

## Exact next steps and limits

Corpus owner: refresh 0x604fe0 from the after evidence; retain primitive flag rules.
Integer corpus owner: rerun seed 1 with --prefix 20001 in a new owned run directory
and keep UNTRIAGED-LIVENESS separate from verified. Preserve both prefix lengths.
No comparator edits proposed. A future policy review needs explicit flag-liveness
proof and boundary negative controls; simply dropping the final snapshot is unsound.
Native x87 measurement is absent: this host is aarch64 (failed probe disclosed
in outbox). Reductions cover these seeds/prefixes, not all function inputs.
