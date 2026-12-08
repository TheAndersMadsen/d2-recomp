# W53 cooperative stop prerequisite

2026-10-08 — w53-cooperative-stop

Implemented an opt-in shared guest-session contract in runtime preparation and
an owner-thread stop bridge in runtime-session composition. This is an authored
cooperative stopping prerequisite, not approval for native game entry/playback.
`preflight9f7c203` and W52's reviewed media path remain pre-entry only.

## Contract

A zero-initialized launch specification keeps `d2r_thread_group_begin` and legacy
child entry. Cooperative callers supply exactly one of:

- `guest_session`: borrowed; caller owns destruction after every CPU, callback,
  group and runtime owner has finished.
- `guest_certificates` plus nonzero `guest_certificate_count`: preparation uses
  `d2r_guest_session_create`, which copies the allowlist. Runtime owns that session
  through retirement and resource-release retries, destroying it only at
  `d2r_game_runtime_destroy`. Early refusal frees its newly created session;
  later failure retains it with the returned runtime owner.

Preparation builds `d2r_dispatch_worker_binding` and selects
`d2r_thread_group_begin_stop` before any dispatcher/configuration mutation or
possible admission. No target-address-derived certificates, new worker abstraction,
entry wrapper, or certification of existing adapters is introduced. The prepared
spec normalizes the certificate inputs to the resulting borrowed session pointer.
`d2r_game_runtime_guest_session` returns that borrow on the owner thread, including
retirement/resource retries. Primary CPUs must independently bind it before entry.

`d2r_game_runtime_request_stop` publishes through the existing CPU/session stop API
using a temporary control CPU that never executes guest code. It is owner-thread
only; legacy, retired and wrong-thread owners reject it. First stop code wins.
`d2r_game_runtime_session_stop(owner, code)` publishes and requests Apple stop/wake.
Continued owner polling forwards an independently requested Apple/lifecycle stop
with code zero. Direct Apple stop alone does not publish until the next poll.
There is no asynchronous signal-handler or arbitrary-thread owner API.

Stop is not completion. Suspended children still require resume or handle-close
policy; blocked native calls require their own release/completion policy. The
existing order remains primary join, child admission closure/barrier/group end,
producer fence, output close/input detach, media release, Apple destruction,
runtime retirement, checked caller resource release, runtime destruction.
BUSY/INCOMPLETE and hook PENDING/FAILED preserve the existing retry stage.
A standalone runtime caller must still prove primary/callback completion before
retirement/destruction; no new API independently establishes those fences.

## Authored proof and exact scope

`tests/astra_wave53/cooperative_stop_test.c` loads an inert, authored PE with an
actual `authored.dll!Spawn` import. Its separately authored certified primary
calls that import through `d2r_call_guest_ex`. The registered cooperative import
body consumes the explicit outcome of a nested certified callback. That callback
uses the host `d2r_CreateThread` primitive to create running and suspended children.
It does **not** call or certify the baseline kernel32 CreateThread import.
Only the three authored guest bodies have certificates. Registration certifies
only the actual authored import body; this is a trusted audit declaration, not
runtime authentication of source hashes.

The actual Apple primary callback sets up its CPU/main stack/TEB, binds the shared
session, consumes STOPPED without using EAX, verifies ESP/current-CPU restoration,
unbinds, restores its prior TEB and clears the CPU on ordinary return. After joins,
the owner releases primary stack/TEB/PEB with checked unmaps and retained per-region
progress, followed by checked arena destruction (which releases the attached PE).
Production child entry is the existing dispatch worker binding. Both running
bodies observe the shared stop; the child deliberately remains blocked on an
authored gate after observation, proving retention until the gate is released.

Assertions and linker fault injection cover:

- Invalid session/certificate configuration, invalid certificate ABI, foreign
  group refusal without dispatcher mutation, later add-image failure with owned
  session retained until checked resource release and runtime destruction.
- Owned and borrowed sessions, explicit stop code 53 and direct Apple stop
  forwarded as zero; repeated publication preserves the first code.
- Actual imported call plus nested callback completion before shared stop;
  primary and running-child ordinary STOPPED unwind, suspended resume/close
  without executing its guest body, and refusal of further child admission.
- Primary join failure, child join INCOMPLETE, blocked/suspended BUSY, producer
  PENDING/FAILED/invalid statuses, media PENDING/FAILED, primary stack unmap
  failure and arena `munmap` failure, all retaining resources for retry.
- Real primary/child joins before producer join and actual output callback join,
  before media and arena release; native child TLS destructor completion.
- Owned session destroyed once after arena release; borrowed session remains
  usable after runtime destruction and is explicitly destroyed by its caller.
- Unstarted rollback, failed Apple worker creation, wrong-thread and recursive
  lifecycle rejection; successful stages remain latched across retries.

The output callback renders silence with real mixer/binding plumbing. This proves
callback lifetime, not device/acoustic output. No existing lifted object executes.
The original W40 default test is compiled and run unchanged as a focused regression.
No broad aggregate or gameplay regression is claimed.

## Verification

```sh
nice -n 10 python3 tests/astra_wave53/cooperative_stop_recipe.py > build/w53-cooperative-stop/latest.log 2>&1
nice -n 10 python3 tools/repo_guard.py tree
git diff --check -- platform/host/game_runtime.c platform/host/game_runtime.h platform/host/game_runtime_session.c platform/host/game_runtime_session.h tests/astra_wave53/cooperative_stop_test.c tests/astra_wave53/cooperative_stop_recipe.py docs/fleet/W53_COOPERATIVE_STOP.md docs/fleet/status/w53-cooperative-stop.md docs/fleet/outbox/w53-cooperative-stop.md
```

Final evidence: `build/w53-cooperative-stop/verify-ypg3pcfl/`.
Its 129-file `inputs.json` SHA256 is
`ffb777cf387ed105472ba3c0d50f34d762345f945b1fd70e84966261bc4f1f74`.
Every compiler invocation and result is retained; `outputs.json` hashes outputs.
All six executions exited zero, sequentially at nice 10:

```text
gcc-cooperative / gcc-default: PASS
clang-cooperative / clang-default: PASS
san-cooperative / san-default: PASS
PASS cooperative shared stop: owned/borrowed; actual import/callback; suspended resume/close; primary/child/producer/output joins; checked retention
PASS runtime-session composition: natural/stop/unstarted/create-failure; owner/reentry; real child, producer and output joins
LIVE_DRIFT=[]
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

The recipe uses unique frozen directories, C11 `-Wall -Wextra -Werror`, GCC,
Clang, and Clang ASan/UBSan with leak checking. Each compile has a 180-second
subprocess bound, each execution 25 seconds plus a 20-second in-test alarm.
Hashes bind repository sources and headers, not system headers/toolchain/SDL
library bytes. Earlier run `verify-xf3nsojg` intentionally remains as failed-test
evidence: the test incorrectly expected closing a resumed child handle to imply
an immediate join. The corrected resume case waits for actual completion before
closing. This was a test-policy correction, not a production winshim change.

## Cross-owner next step

No missing cross-owner primitive blocks this bounded prerequisite. Do not activate
the CLI from this result. A separately owned production primary adapter must audit
its entire generated/import/callback closure, including CreateThread and native
blocking services, and handle partial main-stack/TEB setup failure with checked
cleanup. It must borrow the prepared shared session, use explicit outcome entry,
restore/unbind on ordinary unwind, and supply checked resource-release hooks.
Route host stop through the runtime-session bridge (or continue owner polling
for direct Apple/lifecycle stop), retaining the suspended/blocked-child policies.
The authored fixture's successful main setup is not a production setup-failure
implementation. Real guest activation, native output, dispatcher/winshim/Apple
changes and boot integration remain separate owner work.
