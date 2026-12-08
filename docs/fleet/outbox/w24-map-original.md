# w24-map-original outbox

### TO root — original x86 confirms scoped clear/restamp-before-flags ordering (2026-10-07)

What: Review exact three-file documentation-only READY list in own status.
Existing private Unicorn environment replayed00671420 from the precise native
entry state for tile(3536,1324), during activation(3524,1324).1942 instructions
all checked against original PE,23 pages, no stubs; normal return.8 GPRs,
7 modeled flags,334 x86-written bytes agree with native. Original also clears25,
restamps25 zeros, then updates flags6008/6009/6049; no0064d960 entry.

Why: `PYTHONDONTWRITEBYTECODE=1 nice -n 10 build/venv/bin/python
build/w24-map-original/verify.py build/w24-map-original/original-mo_5wny5`
replays immutable pages, verifies exact code and native outputs, detects one-bit
negative control, re-compares immediate25/final50/held50, hashes15 frozen inputs.
Nine reader tests and repo guard pass. Detailed real outputs and scope in status.

Blocking: yes for collision equivalence, no boot blocker. This narrows ordering
attribution: exact x86 produces the same sequence for this translated entry
state. It is not independent original-game initialization or whole-map parity.
No native-only-write completeness or full architectural-state proof; second
patch still untraced. No harness/lifter/oracle fix justified. NEXT second-patch
trace or independently initialized original-state comparison. No owned code
promoted, no canonical/boot/shared-output writes, installs, agents or git writes.
