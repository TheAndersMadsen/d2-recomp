# W52 audio preflight independent review

2026-10-08 — w52-audio-preflight-review

**ACCEPT for `--media-preflight --no-run` only. No blocking findings in the
reviewed closure.** This is a pre-entry preparation/retirement prerequisite,
not guest activation, running-child stopping, or native playback approval.
Dependencies media-session/Apple were reviewed and committed in `bef575b`.
Review base HEAD: `00943ca2d71aa23722ec81cadecffd90b5d6e64a`.

## Exact reviewed closure

Independent frozen evidence:
`build/w52-audio-preflight-review/verify-vip34rvt/`.
The 140-file `inputs.json` pins all focused sources, runtime adapter sources,
and runtime/host/Apple headers. Its SHA256 is
`36d5983b62a2d0bdef151719228860cd7c203898f3b764985542a0bacdc01146`.
It is identical to W51's `build/w51-audio-activation/verify-syq7_68t/inputs.json`.
Independent verification ended with `LIVE_DRIFT=[]`.

SHA256 pins for the four reviewed deliverables:

```text
a434656a7f141e27bb1558add864d8c8f1d5f735133a000e30f25f6c03904c8c  platform/host/boot_probe.c
9942a87f1d02a1a277fa680bd0ba9975619db944fdb78c2e6d9056643f107c13  tools/recomp/run_boot.py
264045ae996f5da77afdf1cd0105653a6ae2c596fe8a8274b230c90337c0b1d5  tests/astra_wave50/audio_activation_test.c
b313277d98b0a32f6aa34d911c575118a772f715fe8376827147b6523e7ece76  tests/astra_wave50/audio_activation_recipe.py
```

Key dependency pins (the manifest contains the remainder):

```text
014a53a72ebf8cbb4952ecc5495091a1a6d56186913ff6c8737b7aa1424bb5b3  platform/host/game_media_session.c
2906a635b486083e8ba2b2704889ec3082261a2807c009ce472f455d40cac476  platform/host/game_runtime.c
cbe3cbfed6802ffc967649e294aa007cb23d787e2a7b1cc1072a5c52777334db  platform/host/game_runtime_session.c
cc77a464e4f2b756af69d28bb2ed5cd482d2b105aa3ad23e4c9f7c7925880eab  platform/apple/apple_session.c
```

## Findings and acceptance boundaries

1. **Exclusive/default paths:** the macro is opt-in and the loaded-image media
   branch returns before legacy dispatch initialization, generated lane calls,
   main CPU/TEB setup, and guest entry. Media preparation owns baseline runtime
   registration and explicit DSOUND replacement. The CLI supplies NULL output
   hooks, hence output=none. SDL development/link dependencies are added only
   by the opt-in runner branch. Independent default preprocessor comparison
   with HEAD was byte-identical; SHA256
   `ecbfe5bba8b7775bc3ade579d8c7043265188d2af091bd9c0ab4173319d270c0`.
   This is translation-unit compatibility evidence, supplemented by W51's
   authored default runner result; it is not broad gameplay regression evidence.

2. **Identity assertions:** the runner hashes the frozen PE and constructs a
   digest from its frozen link input, build record, compiled source/header
   hashes, and generated lanes. Incomplete dependency binding is rejected.
   The runtime checks digest syntax, image base/size, actual PE entry, mapped
   entry/target membership, contracts and launch configuration. It does not
   recompute hashes or authenticate the image. Independently passing arbitrary
   valid 64-character digest strings still passed the authored test, confirming
   that boundary. The closure records build/link flags; `-MMD` excludes system
   headers and external toolchain/SDL library bytes are not pinned. This is
   source provenance, not a hermetic toolchain or standalone trust mechanism.

3. **Barrier and producer ordering:** runtime-session abort first drives
   `d2r_game_runtime_quiesce`: close child admission, join barrier, group end.
   Only then does `boot_media_fence` close watchdog admission under its mutex,
   signal the condition, and actually `pthread_join`. READY is latched only
   after successful join. A failed child rollback leaves watchdog, composition,
   dispatch and arena alive. Watchdog expiry uses `_exit(4)` as containment;
   it does not claim retirement. The tested child is failed CreateThread
   rollback with retained mappings, not a running guest worker.

4. **Union/gfx lifetime:** gfx receives the exact media-owned target union.
   Binding close finishes before gfx uninstall; uninstall restores that union
   while dispatch and arena remain live. Backend clearing precedes runtime
   retirement. Image/arena destruction follows dispatch retirement; the union
   is freed only after successful resource release. Pending image/arena release
   retains the union and owner. Gfx startup failure before successful install
   does not publish borrowed target ownership; arena release handles any
   preparatory mapping. The test checks union identity and reads it at teardown
   boundaries, including retained retries.

5. **Failure/retry handling:** failures after owner acquisition retain that
   owner; failures before acquisition use the same probe fence/resource hooks.
   Completed composition stages are latched, so repeated pending retries do
   not double-close output or uninstall gfx twice. The CLI makes at most 100
   cleanup attempts with 1 ms pauses and returns failure retaining its static
   owner/context on exhaustion. This is an attempt bound, not a universal
   wall-clock bound on arbitrary hooks/joins. Pre-entry admits only its own
   watchdog, whose fence wakes it. The runner additionally bounds the probe
   subprocess at 120 seconds. No unconditional arena free follows failure.

6. **CLI restrictions:** both runner and probe reject entry/argument activation
   in media mode. Runner rejects explicit plans, scripted input, registry/state,
   install-data, trace/workarounds, extra sources/registrars and changed source
   roots before input/build work. Direct probe also rejects diagnostic output
   descriptors. Launch paths and PE entry are validated through the runtime.
   `--trace-max` alone is harmless: it starts no diagnostic producer. Timeout
   zero disables the watchdog but does not remove the runner subprocess bound.

7. **Test scope and bounds:** focused C includes the production probe and calls
   its real entry/prepare/abort paths; it does not duplicate lifecycle logic.
   It asserts no guest calls or legacy lane calls, wraps actual joins and gfx,
   and injects output, registration, runtime, watchdog, identity and checked
   resource failures. Output hooks are counters, not acoustic or SDL callback
   join evidence. The recipe's authored runner target traps on accidental entry;
   no archive construction or private input is used. Three sequential compiler
   lanes have 180-second subprocess limits; test executions have 25-second
   limits plus a 20-second alarm; each runner invocation is limited to 180
   seconds. Its final <1 GiB assertion is a post-run size check, not a quota.
   Root is rerunning that recipe; this reviewer did not duplicate the full
   compiler/runner matrix. Direct pthread_join failure and CLI retry exhaustion
   are not injected by this test; source inspection supports retention in both.
   These are optional coverage additions, not blockers for this restricted mode.

## Independently executed verification

```sh
python3 build/w52-audio-preflight-review/verify.py > build/w52-audio-preflight-review/verify.log 2>&1
cat build/w52-audio-preflight-review/verify.log
```

Exit 0. Private verifier freezes the same 140 inputs, builds GCC C11 with
`-Wall -Wextra -Werror` at nice 10, runs the authored test, reruns it with valid
but deliberately unrelated digest assertions, checks 16 runner rejection cases,
and compares default preprocessed probe bytes against HEAD. Each command and
stdout/stderr is retained under the evidence directory. Key actual output:

```text
PASS actual probe entry selects exclusive preflight; no legacy lanes or guest entry
PASS production fence joined watchdog; FAILED/PENDING retain union/arena; gfx uninstall before free; close once
PASS real child rollback barrier precedes watchdog fence and output close
PASS production startup failures: output open/start, partial registration, runtime, watchdog, identity, gfx
audio activation prerequisite: PASS (no guest boot, no native playback)
PASS syntactically valid asserted digests accepted (not runtime authentication)
PASS 16 runner restriction cases rejected before input/build
PASS default preprocessed bytes equal HEAD sha256=ecbfe5bba8b7775bc3ade579d8c7043265188d2af091bd9c0ab4173319d270c0
LIVE_DRIFT=[]
INPUTS_SHA256=36d5983b62a2d0bdef151719228860cd7c203898f3b764985542a0bacdc01146
```

Also executed:

```sh
python3 tools/repo_guard.py tree
git diff --check -- platform/host/boot_probe.c tools/recomp/run_boot.py
```

Actual output: `repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`.
Scoped diff check exited 0 with no output.

Read-only inspection of W51's retained logs confirmed GCC, Clang, sanitizer,
and real frozen media/default runner PASS evidence on the identical manifest.
Those Clang/sanitizer/runner runs belong to W51, not this independent rerun.

## Next minimal cooperative stopping work (proposal only)

Keep this CLI pre-entry until a separately owned integration proves an authored
primary and child can stop and release resources through ordinary unwind.
Existing primitives are already present: `d2r_guest_session_create`, CPU session
binding and `d2r_call_guest_ex` explicit RETURNED/STOPPED outcomes;
`d2r_dispatch_worker_binding` plus `d2r_thread_group_begin_stop`; Apple/game
session worker start, stop request and checked join. Current runtime preparation
uses ordinary `d2r_thread_group_begin`, and Apple stop only changes host/session
stop state; neither alone propagates a cooperative guest stop.

The smallest next slice should add an explicit opt-in shared guest-session
ownership/configuration contract to runtime preparation, choosing the cooperative
child binding before admission. A primary Apple worker callback must establish
its CPU/main stack/TEB, bind the same guest session, use `d2r_call_guest_ex`, and
restore/unbind and release checked primary resources on return or stop. Bridge
the host stop request to the shared guest stop state while that state is alive.
Keep primary completion/join, child admission/barrier and producer fences ahead
of media/runtime release, with BUSY/INCOMPLETE/failed cleanup retained for retry.

Prove this first using explicitly authored certified functions: primary and
running child observe the shared stop, suspended/blocked children retain their
resources until their documented resume/close/completion policy succeeds, and
primary/child joins precede arena/session destruction. Certificates must cover
actual audited callback/import bodies; the worker-binding API does not certify
CreateThread imports or arbitrary generated code. Do not bless old lifted
objects by address. This is proposed work only; no running guest target, stop
integration, native output, unowned production/test edit, boot, relift, archive
build, aggregate, git write, nested agent or schedule was performed here.
