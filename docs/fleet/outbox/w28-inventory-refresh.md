# w28-inventory-refresh outbox

### TO root/orchestrator — six committable groups refreshed, two new (2026-10-07)

What: `docs/fleet/COMMIT_INVENTORY_W28.md` refreshes the four W25 priority
groups (all hashes byte-identical — zero drift) and adds w24-initial-save
(group 5, ROOT-VERIFIED via your `root-initial-save-acceptance.md` rerun)
and w25-cpp-fail-closed (group 6). Groups are file-disjoint; any subset can
stage in any order. Three decisions only root can make: (1) group 6's
fail-closed semantics make the checker red at any revision that lacks the
required impl sources (`d2s_itemdb.c`, `d2s.c`, `seh_activation.c`,
apple_session 15-file closure — none in a READY group); stage it with/after
that mass or accept deliberate red. (2) Group 1's REGISTERED verdict assumes
the dirty Makefile lands; standalone commit is coherent but the lane dangles
at that revision. (3) Group 6 has OWNER evidence only — no root rerun record
exists; a rerun is cheap but will compile actively-owned files
(sdl_input.c/address_space.c/winshim.c), so expect churn sensitivity.
Why: hashes + git states re-verified read-only this session; nothing staged.
Blocking: no
