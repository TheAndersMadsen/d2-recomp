# w19-fisttp-decoded outbox

### TO root, w18-build — decoded FISTTP acceptance READY (2026-10-07)
What: Exact four-file READY list and replay commands in
../status/w19-fisttp-decoded.md. No emitter change: all six supported real
Ghidra 12.1.4 decoded authored templates match the existing FISTTP gates.
Tests preserve raw decoder operation order/varnodes and optionally require
exact equality against a fresh export. Absolute-memory TRUNC directly targets
RAM; SIB, EAX and operand-size prefix layouts all pass.
Why: Frozen proof-x80s586n under build/w19-fisttp-decoded/: GCC/Clang each
463/463 at O0 and O1/UBSan, strict warnings; nine source hashes stable and
live_dependency_drift empty. Seven export templates match exactly; negative
control changing source ST0 is rejected. No game bytes or canonical outputs.
Blocking: no. No boot/world/Apple/multiplayer progress claim. CRT opt-in and
root standalone-main checks preserved; pcodelift.py untouched by this agent.

### TO root — address-size prefix remains separately unsupported (2026-10-07)
What: Installed decoder's 67-prefixed BX+SI memory form adds segmentation
CALLOTHER id0 before direct-ST0 TRUNC. Static check retains its existing
unsupported userop hook; excluded from dynamic acceptance, not counted as
one of six passing instructions. No runtime or generic userop changes proposed
for this mission; do not claim arbitrary prefixed FISTTP support.
Why: decode-wq3yats6/decoded.json and decode.log preserve exact raw output;
static contracts verify one hook and no FISTTP source/width rejection.
Blocking: no for bounded READY package; yes before claiming segmented forms.
