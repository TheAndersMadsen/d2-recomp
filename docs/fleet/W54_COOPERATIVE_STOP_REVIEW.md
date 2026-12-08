# W54 independent cooperative stop review

2026-10-08 — w54-cooperative-stop-review

**ACCEPT W53 as an opt-in, authored cooperative stopping prerequisite. No
blocking defect found in the reviewed changes. REJECT extending this acceptance
to game activation, arbitrary lifted objects, or native playback.** The minimal
next slice is a separately owned primary adapter with checked partial setup and
ordinary outcome cleanup, described below. Existing preflight remains pre-entry.

Read docs/FLEET.md, docs/fleet/README.md, W53_COOPERATIVE_STOP.md and
W52_AUDIO_PREFLIGHT_REVIEW.md. Independently inspected the four uncommitted
runtime/runtime-session files, the W53 C fixture and recipe, and the relevant
CPU, dispatcher, winshim, Apple and game-session dependencies. Review HEAD was
`a3db49616c650022400e9c3ef4dc415bc7276cbf`; exact content is pinned below.
Production and tests were read-only. No game boot, activation, broad aggregate,
git write, schedule, nested agent or native device playback was performed.

## Findings and boundaries

1. **Ownership and stop lifetime.** `game_runtime.c:validate` rejects mixed
   borrowed/owned inputs and mismatched certificate pointer/count. Session
   creation copies function pointers after validating every certificate ABI;
   it does not retain certificate storage. Early group refusal frees only the
   newly owned session. After acquisition, rollback leaves a runtime owner,
   including when retirement succeeds. Retirement clears configuration but
   retains the session and process token; destruction frees an owned session
   exactly once. Borrowed sessions are never freed by this owner. Borrowers
   must keep them alive through all CPUs, callbacks and runtime destruction;
   these pointers are not reference counted. Standalone retire/destroy still
   require external primary/callback completion and checked resource release.

2. **Binding/admission and races.** Preparation builds the dispatcher stop
   binding and installs it in the group before dispatcher/configuration mutation.
   The group copies it under the shim mutex; admitted children copy that immutable
   binding before native launch. Stop publication uses the existing packed atomic
   first-code-wins state; it does not mutate certificate storage or bind a worker's
   CPU from another thread. A CreateThread already racing stop can finish native
   creation, but remains grouped and observes stop before entry or at cooperative
   checkpoints. Stop is not instantaneous completion. Dispatcher/adapter mutation
   must still be externally serialized as the existing header requires.

3. **Actual closure, not blanket certification.** The fixture executes an actual
   authored PE import thunk, registered `authored.dll!Spawn` body and nested
   callback; the callback invokes the host CreateThread primitive. Only primary,
   child and callback guest bodies are allowlisted. The baseline kernel32
   CreateThread import is not certified or executed. Missing guest certificates
   trap at guest admission; an ordinary shim has ABI zero and traps before its
   body in cooperative dispatch. Preparation does not statically validate the
   complete reachable closure. A certificate or cooperative shim registration is
   a trusted declaration, not source authentication. Direct generated calls,
   callback paths and native blocking bodies still need an independent audit.
   The W53 test checks invalid certificate ABI, but does not execute missing-body
   or uncertified-import negative cases. Enforcement here is source-inspected.

4. **Bridge and completion order.** The composition stop API publishes before
   requesting Apple stop/wake. Direct Apple/lifecycle stop is forwarded with code
   zero on owner polling; it is not asynchronous guest publication. Repeated stop
   preserves the first code. Wrong-thread and recursive composition use rejects.
   Game-session completion performs the real primary pthread join before Apple's
   completion fence. That fence closes child admission, joins children (including
   native TLS completion), ends the group, then fences producers. Output close
   joins the authored renderer before input detach/media release. Apple destruction
   precedes runtime retirement, checked caller resources, then session destruction
   inside runtime destruction. The composed path therefore retains the shared
   guest session throughout all these uses.

5. **Suspended/blocked children and retry.** The authored running child remains
   blocked on its gate even after observing stop; BUSY retains all dependencies.
   Suspended children require explicit resume-and-wait or close-before-run policy;
   the test checks both without executing the suspended guest body. Failed primary
   join leaves the runtime PREPARED; failed child join leaves INCOMPLETE and stops
   producer/output teardown. Producer PENDING/FAILED/invalid statuses, media
   PENDING/FAILED, main stack unmap and arena munmap failures retain the appropriate
   stage. Completed stages are latched rather than repeated. Checked resource
   retry still exposes the guest-session borrow after runtime retirement.

6. **Failure before start and partial setup.** Tests cover preparation refusal,
   later add-image rollback with retained owner, unstarted abort and failed Apple
   pthread creation. They do not implement or test partial main-stack/TEB/PEB
   setup recovery: the primary asserts successful `d2r_thread_setup_main`.
   That helper can leave earlier maps committed when a later map fails. This is
   an explicit next-adapter obligation, not a new W53 regression. Likewise the
   nested import/callback completes before stop is published; the test does not
   prove stop arriving during that callback. The authored running cases exercise
   STOPPED; natural completion coverage comes from the unchanged legacy fixture.

7. **Default and test limits.** All-zero new fields choose legacy group entry;
   default composition forwarding becomes a harmless failed optional publication.
   The unchanged W40 test passes all three compiler lanes. This is focused default
   evidence, not broad gameplay regression. ASan/UBSan plus source inspection do
   not constitute a ThreadSanitizer run or exhaustive race proof. The output
   callback renders silence through real binding/mixer plumbing and is actually
   joined; no device/acoustic/native playback result is claimed. No defect
   requiring a private reproducer was found.

## Independent bounded verification

Evidence: `build/w54-cooperative-stop-review/verify-_8rmn2zs/`.
All six builds/runs were sequential at nice 10. Compile limit 180 seconds;
execution limit 25 seconds plus in-test 20-second alarm. The recipe was executed
unchanged except for an in-memory replacement of its output parent, respecting
W54 ownership. The frozen recipe remains the original input. Exact command:

```sh
nice -n 10 python3 - <<'PY' > build/w54-cooperative-stop-review/latest.log 2>&1
from pathlib import Path
p=Path('tests/astra_wave53/cooperative_stop_recipe.py').resolve()
s=p.read_text().replace("ROOT / 'build/w53-cooperative-stop'", "ROOT / 'build/w54-cooperative-stop-review'")
exec(compile(s,str(p),'exec'), {'__file__':str(p),'__name__':'__main__'})
PY
```

Exit 0. Actual selected output (the two PASS lines appear in each compiler lane):

```text
INPUTS_SHA256=ffb777cf387ed105472ba3c0d50f34d762345f945b1fd70e84966261bc4f1f74
PASS cooperative shared stop: owned/borrowed; actual import/callback; suspended resume/close; primary/child/producer/output joins; checked retention
PASS runtime-session composition: natural/stop/unstarted/create-failure; owner/reentry; real child, producer and output joins
LIVE_DRIFT=[]
```

GCC cooperative/default, Clang cooperative/default and Clang ASan/UBSan
cooperative/default all exited zero. Manifest has 129 frozen repository inputs
and matches W53's cited manifest exactly. Command JSON, compile/run logs, drift
and output hashes are retained. System headers, toolchain and SDL bytes are not
pinned. Reviewed deliverable hashes:

```text
257a96a3526ca9f03e223b4d3fcccc5593020015c48fd878d60dad56e5df846d  platform/host/game_runtime.c
c1bfbbcc4a27ec94657313673d261fc207d00f236260c9a4f4966ce86abd52ba  platform/host/game_runtime.h
a8e19967f663e7f244c7b4d5ddd297df1d631d7e20aa21dc4f0b4260a9a16250  platform/host/game_runtime_session.c
d078d348efb089e106f88a9d54cb789c653aadfe298c4c4390978c75e252f92c  platform/host/game_runtime_session.h
06a21111fad8e18c1f47a0a5ba134ebfe04a3ab21129a127eed74c68dded0603  tests/astra_wave53/cooperative_stop_test.c
867f44c99f6a388e4dea204c04d4c41791db8b58d9afaee5c39cf8d1986c45b6  tests/astra_wave53/cooperative_stop_recipe.py
```

Also ran `nice -n 10 python3 tools/repo_guard.py tree`:
`repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`.
Scoped `git diff --check` exited zero with no output. No broad make target was
run, per this review's explicit focused-only scope.

## Minimal next primary adapter contract

Keep the CLI pre-entry. Add a separately owned adapter accepting the prepared
session borrow, arena and explicit entry/arguments; do not infer certificates
from target addresses. Freeze/audit the exact reachable generated/import/callback
bodies, including the actual CreateThread shim and each blocking service, before
any real entry is proposed.

The adapter must record each successful stack/TEB/PEB acquisition and restore the
prior TEB/current-CPU context on every ordinary setup or entry outcome. Never use
an uninitialized CPU after setup failure. Bind the prepared shared session before
entry, call `d2r_call_guest_ex`, consume EAX only on RETURNED, and unbind/clear CPU
state before primary return. Partial setup and checked unmap failures retain
per-region ownership for retry; they must not manufacture completion or release
an arena still referenced by workers/callbacks.

Keep primary native join before the child barrier, producer/output joins before
media retirement, and checked resource release before runtime/session destruction.
Use the owner stop bridge or continued owner polling, with explicit suspended
resume/close and blocked-service wake/completion policies. Prove partial setup
failure, stop-before-entry, stop inside a nested callback, RETURNED and STOPPED,
and cleanup retry using authored inputs first. This is the next bounded adapter
slice, not approval to activate existing lifted code.
