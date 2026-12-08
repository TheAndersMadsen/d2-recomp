# astra-encodepointer-fls — terminal research status

2026-10-08: **DONE (design-only); no implementation or fresh boot claimed.**

Owned outputs: `docs/fleet/ENCODEPOINTER_FLS_DESIGN.md` (110 lines), this status,
and `docs/fleet/outbox/astra-encodepointer-fls.md`. No runtime, header, binary,
test, predecessor document, or evidence directory was edited by this lane.
Required make verification may regenerate its normal build products.

The supplied premise is refuted for the actual canonical fixture: its 58-call
startup ends on an explicit SEH shared-tail resolution trap, not an endless
TlsGetValue/EncodePointer loop. Seven early encode requests correspond to finite
initialization; a later decode, critical-section binding and eighth encode are
visible before InitializeCriticalSection. The report itself names the trap at
0x0068c9c9 targeting 0x0068c9fa. Existing BOOT_RUNNER documentation agrees.

Both images' relevant routines match VS2005 Release in Ghidra. Direct inspection
establishes identity on absent EncodePointer/DecodePointer, independent of the
guest /GS cookie. The getter-cache TLS slot contains a raw callable function
pointer; the separate PTD index is still -1 at the early probe sequence. No
special FLS slot-zero contract or missing host encoding cookie is demonstrated.

The w41 run is also 1.14b, and already reached gameplay/frame_loop and saved XP66;
it does not substantiate a 1.14d boot spin. Broader historical ring census and a
current-tree boot remain outside this lane. Do not promote those unknowns into
an exhaustive two-suspect diagnosis.

PROPOSAL: comment-only winshim.c correction, exact diff in the design. Preserve
the applied LastError correction and current TLS behavior; introduce no XOR
encoding state. Root should reconcile stale assertions in FLS_FAMILY.md,
GETPROCADDRESS_FIDELITY.md and their handoffs; these files remain read-only here.
Boot/lifter owners should compare current accepted lift against the old shared
tail trap before assigning any fresh blocker to a shim.

Verification: `set -o pipefail; make poc test runtime 2>&1 | tail -n 18` exited 0;
runtime winshim PASS. `python3 tools/repo_guard.py tree` exited 0, zero violations.
Read-only canonical/w41 fact checks passed; exact commands/output are in outbox.
No new game bytes, disassembly, or decompiled code were written to tracked files.
