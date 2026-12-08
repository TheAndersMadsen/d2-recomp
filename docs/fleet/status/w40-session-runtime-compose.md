# w40-session-runtime-compose

STATUS: done — isolated owner adapter and real composition test. READY TO COMMIT.
No gameplay/Apple device/launch acceptance; no app wiring, start API, installs,
nested agents, git writes, shared aggregate or canonical rebuild. Inherited
worktree edits preserved. All new tracked-path writes stay within ownership.
No applicable AGENTS.md was found in repository/owned ancestors.

FILES (complete and green):
- platform/host/game_runtime_session.c
- platform/host/game_runtime_session.h
- tests/astra_wave40/game_runtime_session_test.c
- docs/fleet/GAME_RUNTIME_SESSION.md
- docs/fleet/status/w40-session-runtime-compose.md
- docs/fleet/outbox/w40-session-runtime-compose.md

Own ignored helper/evidence: build/w40-session-runtime-compose/.

Implementation: exclusive same-thread adoption of PREPARED runtime and unstarted
Apple session; session primary join precedes actual runtime quiesce; mandatory
non-group producer fence precedes session output close/input detach. Checked
media cleanup, session destruction, runtime retirement, checked resource release,
runtime destruction follow in order. BUSY/errors retain and retry; success stages
latch. Real pre-start setter proves unstarted rollback eligibility. No capability
or primary-worker-binding workaround/start API. Partial runtime prepare failure
continues to use existing runtime rollback (cannot adopt non-PREPARED owners).

VERIFY (root should rerun these exact commands):
```sh
nice -n 10 python3 -B build/w40-session-runtime-compose/verify.py
python3 -B tools/repo_guard.py tree
```

Final frozen run: build/w40-session-runtime-compose/run-15y6setn/.
Each GCC/Clang compile and test exits 0, C11 Wall/Wextra/Werror ASan/UBSan.
Actual output (same five PASS lines from both compilers):
```text
gcc compile exit 0
gcc positive exit 0
PASS mode 0: real runtime/session/group; ordered fences/media/retire/release; retained retries
PASS mode 1: real runtime/session/group; ordered fences/media/retire/release; retained retries
PASS mode 2: real runtime/session/group; ordered fences/media/retire/release; retained retries
PASS mode 3: real runtime/session/group; ordered fences/media/retire/release; retained retries
PASS runtime-session composition: natural/stop/unstarted/create-failure; owner/reentry; real child, producer and output joins
clang compile exit 0
clang positive exit 0
Source drift: []
Initial handoff drift: []
Final handoff drift: ['runtime/src/dispatch.c']
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Actual real group BUSY, primary native join error, child native join INCOMPLETE,
non-group PENDING/FAILED/invalid status, media PENDING/FAILED, and real arena
munmap failure all retain dependencies. Last resource failure retains process
token and rejects replacement prepare. Real producer and output pthread joins,
DSOUND render with live arena, real binding close, and session destination
cleanup precede retire/arena release. No sleeps used as completion proof.

Snapshot has inputs.json SHA-256 manifest, exact gcc/clang-command.json,
compiler versions, outputs, source copy and drift.json/handoff-drift.json.
Standalone closure also documented in GAME_RUNTIME_SESSION.md. Earlier
run-vn42o5tn passed too; final run adds completed-started abort rejection.

PROPOSALS: nonblocking focused build registration to assigned build owner;
production adoption remains separate root scope with actual producer protocols,
cooperative capability/worker binding, gfx/cine cleanup, complete target union,
SDL lifetime and failed-start resource ownership. See own outbox.
NEXT: root review/commit the six-file isolated adapter, then assign focused
registration. Keep Apple launch gate closed.

Final handoff update: dispatch.c changed after validation; frozen pass remains
valid only for run-15y6setn. The saved handoff-dispatch.diff records the live
change. Root should freeze/retest its final integrated closure; no aggregate
or repetition of the moving tree was run here.
