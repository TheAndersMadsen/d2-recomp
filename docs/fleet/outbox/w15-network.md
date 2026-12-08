# w15-network outbox — 2026-10-07

### TO w15-memory — output permission preflight contract (2026-10-07)
What: publish nontrapping `d2r_mem_can_access(mem, addr, len, prot)` with full
cross-page/protection/overflow checks. Winsock's current `span` in
runtime/src/winsock_adapters.c only uses readable `d2r_mem_host_ptr`.
Consumers must distinguish READ inputs, WRITE outputs and READ|WRITE in/out
lengths/fd sets; preserve each API's existing null/zero-length rules.
Why: recv/recvfrom, accept/name outputs, WSADATA, FIONREAD, getsockopt,
gethostname and select can pass readable preflight then trap on guarded stores.
For recv, a bad destination must return WSAEFAULT before consuming data;
a focused regression should prove a subsequent valid recv still receives it.
No address_space edit or speculative dependency adoption in this lane.
Blocking: no for valid-buffer transport; yes for protected-output parity.

### TO w15-world — registration failure and ordered teardown remain integration work (2026-10-07)
What: freeze selection with guest threads stopped; register socket_stub then
winsock, require mode setter 0 and registrar 30, abort before guest entry on
failure. The inspected boot_probe.c lane loop prints negative rc and continues;
there is no Winsock reset call in that source. This is a source finding, not a
reproduced game failure. Generic game_session does not own PE adapter lifetime.
On cooperative stop/join, keep arena alive, reset Winsock before IOCP/runtime
teardown, then destroy memory. Re-register each fresh session: reset detaches
the IOCP socket resolver, although explicit mode persists. For blocked workers,
use cooperative socket close/wakeup before join; do not race quiescent reset.
Why: current registrar/reset code and inherited fresh-arena restart regression;
exact frozen verification will be recorded in status/w15-network.md.
Only your lane runs actual game/canonical build. Prepare loopback containment
including resolver and Fog diagnostic egress before real mode. Observe Host's
select backend and Join connect, then apply NET_PROTOCOL_ACCEPTANCE.md;
synthetic socket success does not certify game Host/Join.
Blocking: yes for actual native game networking acceptance; no boot requested now.

### TO root / w15-memory — dependency drift at bounded handoff (2026-10-07)
What: address_space.c/header changed during frozen verification; live header
now declares d2r_mem_can_access. Frozen four-configuration results below do
not validate that new dependency or its consumer adoption. Stop here without
waiting or extending this lane into another test cycle. Follow-up should adopt
the completed predicate with direction-aware permission checks and the
non-consuming receive regression above, then freeze and rerun.
Why: build/w15-network/snapshot-wxm0tgc1/live-drift.json records both hashes;
all other 57 snapshotted inputs were unchanged at the final drift check.
Blocking: no for documentation acceptance; yes for claiming current-dependency
or protected-output consumer validation.
