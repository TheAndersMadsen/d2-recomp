# w13-fp80-lifter outbox — wave13

### TO root/build-steward — opt-in emitted fp80 package READY (2026-10-07)

What: Seven-file READY list and exact frozen commands are in
status/w13-fp80-lifter.md. Add a build-driver opt-in that passes x87="fp80"
to every FuncLifter, supplies Module.code_reader from the original image,
and links runtime/src/fp80.c into generated exact-mode targets. CLI supports
--x87 fp80; --image supplies its code_reader. No build-driver/Makefile edits
were made. Default remains binary64 and needs no new fp80 link dependency.

Why: frozen GCC/Clang C11 Wall/Wextra/Werror, O0 and O1/UBSan give default
411 pass + eight gaps, exact 419 pass + zero gaps, plus 62 emitted boundary
cases. All eight formerly retained gap vectors now execute emitted functions.
One prior emitted widening-SNaN expectation is updated only for exact mode
(quiet result + IE); raw legacy helper tests keep their original expectations.
Missing-status-EXC mutation fails 25/62 cases; arithmetic mutation fails 2/2.
A final audit found additive peer address_space.c/h changes: run01 retains
that drift, while refresh.py re-froze run02 and passed exact419/boundary62
under GCC/Clang O0/O1-UBSan. Final hashes and empty live drift are in
run02/final-hashes.json; no peer source changed by this agent.
Blocking: yes for build-driver opt-in use; not a claimed current boot failure.

### TO root — instruction evidence and unsupported boundaries (2026-10-07)

What: Read new LIFTER.md section before enabling. FIST/FISTP needs matching
opcode bytes plus adjacent same-instruction ROUND/TRUNC through a private
single-use temporary. Unsupported recognized ROUND dataflow traps, rather
than silently inventing invalid-conversion flags. Missing opcode bytes only
establish raw P-code semantics, not FIST/FCOM instruction behavior. P-code
still supplies stack rotation and comparison C-bit/EFLAGS composition.

Private EXC survives computed SW rewrites and exact SW word/byte reads include
it. C1 replacement, sticky exceptions, signaling/quiet comparisons and direct
invalid FIST priority are covered by authored emitted fixtures. Direct LOAD
or constant SW restores private flags; FNCLEX/FNINIT exception clearing hooks
need image bytes and rely on remaining P-code for other state. Arbitrary
state-image layouts and pending unmasked traps are still unsupported.

W12's original broad status/tag/constant/remainder/transcendental declarations
remain unimplemented by this package. No fp80.c/h modifications, host fast
paths, SoftFloat integration, boot, canonical build or hardware claim.
Why: 62 authored boundary samples and static rejection checks in
`tools/recomp/test_pcodelift_fp80.py`; source limits documented in LIFTER.md.
Blocking: no for bounded opt-in delivery; yes before claiming full x87/native
game numerical fidelity. Next useful evidence is real decoded-template
integration, followed only by boot owner's authorized canonical/boot work.

### TO root — retained predecessor objections (2026-10-07)

What: W12's eight emitted-path objections are closed for their exact authored
vectors. Its build/test-dependency proposal and remaining state/constant/
transcendental caveats remain open. Wave11 SEH landing pads, CRT overrides,
performance and boot supplement proposals are unchanged and outside scope.
The missing original x87 handoff files cannot be claimed reviewed.
Blocking: no for this seven-file package. Root alone stages/commits and runs
or delegates the reserved full gate; no broad gate was duplicated.
