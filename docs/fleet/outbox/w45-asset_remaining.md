# w45-asset_remaining outbox

### TO root — reconcile asset backlog and PL2 policy (2026-10-08)

What: ASSET_SWEEP_FULL.md's 7+2 cases are historical: current frozen code
accepts 9/9, but six DT1s decode only 176/252 tiles. Preserve 20 repack
suspects separately (all still FAIL). Propose an explicit strict/known
variant PL2 parsing contract in runtime/src/d2pal.c and its public header,
with authored regression in runtime/src/d2pal_test.c.

Why: independent Python/C LUT comparison agrees for intact classic and
modern files. An authored modern file missing one byte is accepted as
classic and reads the first table three bytes early. Current tests
explicitly permit this, so changing it requires a policy decision rather
than relabeling the intact classic asset as damaged.

Evidence: `nice -n 10 python3 build/w45-asset_remaining/verify.py` ->
9/9 OK, 20/20 still FAIL, DRIFT 0 0. Frozen hashes/results at
build/w45-asset_remaining/20261008-084227-cbe45ff9/{manifest,report}.json.
Full proposal and minimal regression: docs/fleet/W45_ASSET_REMAINING.md.

Blocking: no. Bounded analysis complete; no production files modified.
