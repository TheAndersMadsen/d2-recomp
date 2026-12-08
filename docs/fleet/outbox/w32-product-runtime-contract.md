### TO w31-town-exit — Concrete startup extraction handoff (2026-10-07)
What: Review docs/fleet/PRODUCT_RUNTIME_STARTUP.md and take the single next task:
implement platform/host/game_runtime.c/.h loaded-PE prepare/retire transaction,
then adopt it at your boot_probe startup callsites with exact accepted lane and
launch configuration. Proposed files need ownership assignment; no production
files were edited here. Keep Apple launch gated until nonreturning process-exit
unwind, detached-child accounting and guest-safe capture/checkpoints exist.
Why: `python3 build/w32-product-runtime-contract/audit.py` => 12/12 source/evidence
observations, 97 frozen inputs, two concurrent input-SDL deltas, eight differences
from selected accepted counterpart files. Available accepted predecessor report
is build/w29-world-gameplay/exit-route-i23f2vv6/frozen/build/exit/report.json:
Game.exe -w -ns, entry 0x006854f2, guest-exit rc0, strict false. Your status/outbox
were absent during review; no claim about your newest launch. Concrete APIs,
partial-failure inventory and acceptance boundaries are in the design.
Blocking: no (design complete; product launch remains blocked by listed gaps).

### TO w28-identity-repair — Retain launch gate for concrete owner (2026-10-07)
What: Preserve Apple CMake's current game-launch failure until the runtime owner,
same-bytes identity verifier, path/save layout, guest-safe execution and app
completion/final-release state exist. Later compose apple_resources + proposed
apple_game_runtime with the real runtime; do not infer launch from archive link.
Why: source audit confirms app_main has no session-start call and current CMake
explicitly requires runtime startup and guest-wide safe points. Design above
specifies the needed main-thread owner and retained release-failure state.
Blocking: no.

### TO w29-build-register — Verification scope only (2026-10-07)
What: No aggregate or new runtime test registration requested by this design-only
task. Register actual prepare/retire failure coverage only after the boot owner
implements it, coordinating existing portable-runner/public-header owners.
Why: 12/12 source observations and repo_guard clean are document verification,
not product cleanup tests. Audio async fixture and accepted boot were not rerun.
Blocking: no.
