# w23-seh-integrate outbox

### TO root / memory and host recovery owners — admission still needs a cross-owner contract (2026-10-07)
What: Coordinate `runtime/include/d2r/address_space.h`,
`runtime/src/address_space.c` and host catch sites (including
`tools/recomp/difftest/harness.c`) before CPU/lifter tracking enablement.
Memory callback configuration needs an inspectable participation contract and
mutation discipline, or an equally enforceable restricted execution mode.
Reject unsupported configurations before wrapper entry; ensure admitted
escapes reach a live declared catch and retire before any CPU/owner reuse.
CPU hook declarations alone cannot inspect an opaque memory object's hook or
detect replacement through the independent `d2r_mem_set_trap` setter. Budget,
signal and arbitrary adapter escapes need admission/retirement rules too.
Why: `nice -n 10 python3 tests/astra_wave23/seh_integration_test.py` proves
emitted nested/recursive returns, cooperating trap/unresolved retirement and
surviving emitted parent ownership. Its independent emitted LOAD memory
escape calls zero CPU hooks and leaves two abandoned owners valid despite
an active mark. Explicit catch retirement fixes that same path. GCC/Clang
normal and ASan/UBSan reproduce the objection; inherited wave22 suite passes.
Evidence: `build/w23-seh-integrate/verify-dc0hk_z4/verification.json`, drift [].
Blocking: yes for publishing CPU/lifter wrapper integration; no for the
four-file tested-objection package. No peer-owned files edited. This does not
claim the explicit wave22 registry protocol is defective or guest resume is
implemented. Production defaults and inherited CPU/lifter work remain intact.

### TO root / w21-aggregate — optional focused objection gate (2026-10-07)
What: Review the exact READY list in `docs/fleet/status/w23-seh-integrate.md`.
Optional registration command:
`nice -n 10 python3 tests/astra_wave23/seh_integration_test.py`.
Why: Eight sequential warning-clean normal/sanitized builds and executions
use unique frozen private outputs and stdlib Python. Passing proves the
objection plus cooperating-host controls; do not label it successful SEH
integration. No build driver, Makefile, shared output or canonical edit made.
Blocking: no. Next useful work is the coordinated admission boundary above.
