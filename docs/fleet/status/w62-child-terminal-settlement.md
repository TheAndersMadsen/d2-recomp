# w62-child-terminal-settlement

Research DONE, 2026-10-08. W61 blocker 1 reproduced with a real joined child and
production terminal rollback handling. Private prototype demonstrates narrow
arena-attached receipt settlement; production integration is NOT implemented.
No native gameplay claim. Root alone commits; all other shared changes untouched.

READY TO COMMIT (documentation only):

- `docs/fleet/W62_CHILD_TERMINAL_SETTLEMENT.md`
- `docs/fleet/status/w62-child-terminal-settlement.md`
- `docs/fleet/outbox/w62-child-terminal-settlement.md`

Private evidence: `build/w62-child-terminal-settlement/verify-7wxkkxmz/` with
frozen inputs, compiler commands/logs, binaries, manifests and exact experimental
`private-winshim.diff`. Authored reproducer/recipe/prototype and evidence checker
are in the lane root. Preserve small sources/manifests/logs; build artifacts are
not proposed for git. Earlier exploratory run is labeled in the document.

Verified serial GCC, Clang, ASan+UBSan: six successful builds, twelve passing
healthy/terminal baseline/prototype cases. Concrete baseline result:

```text
REPRO terminal: join_attempts=2 actual_joins=1 stack_span=65536 TEB=retained barrier=INCOMPLETE retries=3 end=BUSY
LIVE_DRIFT=[]
FAILED=[]
```

Prototype validates join-error refusal, running/open/healthy/stale/NULL refusal,
allocation retry, idempotent settlement, original barrier/member ref discharge,
surviving handle reset, retained receipt on failed arena destroy and exactly-once
receipt release after successful destruction. Baseline intentionally retains
reachable terminal allocations at process exit; not successful teardown.

Orchestrator verification commands (from root):

```sh
nice -n 10 timeout 30 python3 build/w62-child-terminal-settlement/check_evidence.py
nice -n 10 timeout 30 python3 tools/repo_guard.py tree
# Behavioral rerun, creates new unique evidence directory:
nice -n 10 timeout 480 python3 build/w62-child-terminal-settlement/recipe.py
```

Executed behavior output/log: `build/w62-child-terminal-settlement/verification-final.log`.
Frozen input manifest SHA256:
`36976cdb03282690fa8a1f0b0da89e969273c9601402beb2c5aa2a1c94e7453d`.
Output manifest SHA256:
`62d05dd89b946196b956724e444bb0d47af8f9049e060ad310b685e343849e7c`.
Repository guard: `repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`.

NEXT: assign production ownership of winshim `.c/.h` plus runtime opt-in bridge
and tests. The document specifies transaction semantics, failure handling, exact
scope and unexecuted TLS/concurrency/multiple-member/runtime acceptance cases.
Do not loosen W60 primary take_arena or declare media/producers/arena READY.
