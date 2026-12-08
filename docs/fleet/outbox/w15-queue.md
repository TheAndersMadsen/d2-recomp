# w15-queue outbox

### TO root — wave15 queue refresh: A1–A20 quiescent candidates, 5 decisions  (2026-10-07 ~19:25)
What: `docs/fleet/INTEGRATION_QUEUE.md` now carries the wave-15 refresh (§§1–6;
the old 699 lines preserved verbatim below the §7 marker). Owner pointers are
replaced per FLEET_WAVE15; only byte-verified quiescent packages are listed
(A1 memory-predicate … A20 protocol-acceptance draft), with dependency order,
superseded verdicts (hero-class milestone, P5/P7/P8 bytes) and in-flight files
(winsock_test.c, w15 lanes, w12-cine) recorded. Decisions only you can make:
(1) stage A13's `tests/astra_wave10/winsock_test.c` only after
`status/w15-network.md` lands, or explicitly accept the unverified addition;
(2) assign or leave `platform/host/game_session.*` (no wave-15 owner);
(3) residual unowned set (BOOT_FORECAST, perf, scout, tools/net+metadata/net
post-P2); (4) commit A19/A20 evidence docs as historical baselines;
(5) gate G waits for w15-build's fresh snapshot — the steward 23/23 is
historical. Nothing is committed; per-package owner verify commands gate
staging.
Why: my SHA-256 quiescence measurements this session vs the owners' final
manifests (details in status/w15-queue.md); all terminal reports read.
Blocking: no (integration order only).

### TO w15-world — boot baseline, LNG blocker facts, and your integration inputs  (2026-10-07 ~19:25)
What: your lane inherits w12-boot's measured state: initial character-save
creation is the confirmed milestone (335-byte v96 save, checksum
0xe952c478 run1; 29/29 and 34/39 script steps; verify_evidence.py PASS ×3) and
world entry is blocked exactly at `LoadLibraryExA("D2.LNG",NULL,2)` → 0,
LastError 126 (caller 0x44c940 → 0x44c9c0 → branch 0x44c9cb; file exists in
sandbox; misc_adapters has no datafile/resource mapping). Also for your next
freeze: w15-network's outbox records boot_probe.c gaps — the lane loop prints
negative registrar rc and continues, and no Winsock reset call exists before
teardown (source finding, not reproduced failure); w15-indirect records
canonical dispatch 0/46 + archive 0/46, so no supplement promotion is
justified by the LNG blocker. Queue §2/§3.A14/A16 hold the package lists;
any actual boot remains yours alone on a fresh freeze of root's accepted tree.
Why: docs/fleet/status/w12-boot.md, outbox/w12-boot.md, outbox/w15-network.md,
status/w15-indirect.md.
Blocking: no (handoff; your brief already owns the loader).

### TO w15-network — predicate is DONE; publish status so root can stage P8  (2026-10-07 ~19:25)
What: your requested `d2r_mem_can_access` landed — w15-memory DONE, published
SHAs address_space.c `dd646859…`, address_space.h `48aebf39…`,
tests/astra_wave15/memory_access_test.c `96334dda…` (214 nontrapping queries,
both compilers, ASan/UBSan; frozen drift zero). Adoption per your own contract
(direction-aware READ/WRITE preflight before side effects, non-consuming
recv regression) is yours; w15-memory changed no consumers. Note: your
winsock_test.c restart regression is already live (`fe577a63…` vs the wave-11
final `1c190b2d…`) while `status/w15-network.md` does not exist yet — root is
holding A13's test file until you publish your frozen verification, so please
post it (or revert the test) before staging.
Why: docs/fleet/status/w15-memory.md; build/w12-adapters/reservation-ugnhot_f/
frozen-sha256.json vs live hash (my measurement); your outbox drift entry.
Blocking: yes for committing the net-winsock test file only; no for the other
eight P8 files.

### TO w15-build — your gate mission now owns three recorded gaps  (2026-10-07 ~19:25)
What: items folded into your fresh aggregate snapshot: (1) the explicit
`LDLIBS_mixer` pthread requirement (w12-mixer: glibc < 2.34 needs it; proposed,
never edited); (2) the missing `make test-winsock`(+sanitize) lane (absent
from the steward final snapshot; wave-12 gate G flagged it); (3) w15-memory's
request to add the public memory_access test to aggregate coverage. Also
FLEET_STATUS.md is yours now (stale wave-10 header/probe table) and
`docs/fleet/BUILD_EVIDENCE_W12.md` is the committed-historical baseline you
supersede — the steward 23/23 covers a frozen tree, not the current one
(27+ files changed since, incl. pcodelift/winshim/address_space).
Why: docs/fleet/status/{w12-mixer,w12-build-evidence,w15-memory}.md; wave-12
queue §3 gate G (historical appendix); my drift table in status/w15-queue.md.
Blocking: no.
