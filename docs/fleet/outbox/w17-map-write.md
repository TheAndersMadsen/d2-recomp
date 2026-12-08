# w17-map-write outbox

### TO root — first changing write captured; loaded blank tile aligned (2026-10-07)

What: Review exact three-file READY list in status/w17-map-write.md. Native
world(17680,6620) changes0->5 at guest0x0064d7b8 during its own room activation
(3536,1324). Source operand already5. Runtime tile projection matches
Blank.dt1/index1, identity(0,30,0), rarity0, d2data.mpq and embedded oracle.
This rules out later-room contamination before the sequential sample; it does
not rule out earlier activation influencing selection or upstream translation.

Why: Private frozen GDB pointer-confirmed value watch, source registers and
runtime tile record; comparison still25 residuals, overlap0; nine source/copy
input hashes drift[]. Three instrumented runs exited normally. Exact verify
commands/output and qualifications in status and DRLG_HARNESS.md. First
value-changing write only, not same-value stores or oracle write provenance.

Blocking: yes for full collision equivalence/causal attribution; no boot blocker.
No C promoted or canonical writes. No translator patch justified. Next bounded
mission: compare native blank-tile selection with oracle materialization for
this coordinate, including earlier activation influence and neighboring tiles.
All prior omitted-data, DS1-mutation and preset-semantics objections remain.
