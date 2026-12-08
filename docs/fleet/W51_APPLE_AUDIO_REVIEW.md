# W51 combined Apple/audio composition review

2026-10-08 — w51-apple-audio-review.

STATUS: DONE. ACCEPT W50 borrowed Apple audio and W48 media composition together
at the exact 132-file closure below, for their documented host-serialized
portable contracts. No blocking implementation defect found or reproduced.
This supersedes the earlier Apple-drift limitation for this specific closure.
It does not authorize installing both retirement drivers on one session.

Read docs/FLEET.md, docs/fleet/README.md, W50_APPLE_AUDIO.md,
W50_AUDIO_REVIEW.md and W48_AUDIO_COMPOSE.md. The brief's fleet/README.md resolves
to docs/fleet/README.md. Production and inherited work were read-only. No git
writes, nested agents, schedules, boots, aggregate build or device execution.

## Findings

- **Exactly one closer.** In W50 borrowed mode Apple never acquires its direct
  audio flag, so rollback, successful join and destroy cannot directly close
  the binding's stream. Only the owner callback drives binding try_close.
  open_audio and repeated borrow are refused. W48 creates an audio-unconfigured
  Apple session, installs its runtime coordinator fence, and drives binding
  close only from its media hook. Its caller must not install borrow_audio or
  replace that fence; this remains a trusted caller contract, not an opaque
  capability enforced against an arbitrary caller of the borrowed pointer.
- **Pending/failure and success latches.** Apple joins primary before the fence;
  a pending/failed fence prevents retirement, detach and result publication.
  Fence READY is independent of audio READY: retrying failed/pending retirement
  does not repeat a successful fence. Retirement sets audio_retiring before the
  callback; pump/stop then stop issuing pause changes. READY latches audio_done;
  subsequent joins/destroy cannot repeat the retirement callback. Destroy never
  drives an unresolved borrowed retirement. W48 separately latches producer,
  audio, other-media and resource completion; only complete cleanup publishes
  the worker result through its public poll.
- **No double stream close or second shutdown owner.** Binding detach clears
  attached and SDL-reference flags; adapter output_close clears the stream.
  try_shutdown's subsequent output_close therefore has no second hook call.
  Pending unmap retries are intentional checked shutdown retries, not duplicate
  ownership. Runtime retire resets registration/runtime state but does not call
  DirectSound shutdown. W48 release_media follows binding retirement; session
  destruction and dispatch retirement precede checked resource release. The
  target union survives until resource READY, including retries after dispatch
  retirement. Output-start failure closes the newly opened stream inside
  output_open and never publishes it as attached, so abort cannot close it again.
- **Failed/unattempted startup.** W50 borrowed destroy refuses until explicit
  try_join finishes retirement. A failed borrowed start sets audio_retiring and
  prevents restart; neither attachment failure nor pthread-create failure
  directly closes borrowed output. No primary means the Apple completion fence
  is skipped by contract: the external owner must fence producers before join.
  W48 instead explicitly drives runtime quiescence and the producer fence during
  abort_unstarted, including preparation failures and failed primary launch.
  The pre-adoption fallback retains its owner and retries checked cleanup.
- **Thread completion ordering.** game_session observes atomic done, then calls
  pthread_join and marks joined only on success; Apple fences only afterward.
  Runtime quiesce closes child admission, performs the actual group join barrier,
  then ends the group. winshim's barrier uses pthread_join (including native TLS
  destructors), retains failed stack/TEB cleanup, and cannot return COMPLETE
  merely because the guest-visible exited flag was set. Only then does W48
  invoke its required non-group producer fence and media release.

## Executed coverage and limits

W50's unchanged recipe runs legacy, binding and coordination fixtures under
GCC, Clang and Clang ASan/UBSan. Binding tests exercise running, never-started
and failed-input-attachment paths, pending producer fence, callback-reported
failure, two real adapter-unmap failures, retained input/result, exact-once
output close, refused destruction/reinitialization and latched completion.
The legacy fixture tests native pthread-create failure and threaded output
joining; the coordination fixture counts native joins. The borrowed fixture
itself does not inject pthread-create failure; that branch was inspected.

W48's unchanged recipe runs three compiler/sanitizer variants with actual
binding/runtime/session/worker modules. It covers close FAILED/PENDING/READY,
child rollback cleanup blocking every release hook, failed primary pthread
creation, real native primary completion, registration/open/start/runtime
prepare failures, union lifetime and early rejection. Its one-shot close -1
is synthetic; unmap and thread-create failure wrappers exercise actual cleanup.
Missing-hook/wrong-thread protection, successful native child TLS completion
ordering and pre-adoption allocation failure were inspected rather than newly
fault-injected. READY producer fencing remains the caller's responsibility.
No concrete blocker required a private authored regression. No production or
tracked test changes were made. No hardware, Mac/iOS, acoustic, gameplay or
boot activation claim is made; these are Linux authored tests and SDL dummy.
W48 still has no automatic Apple audio pause policy or production activation.

## Frozen verification

Evidence: `build/w51-apple-audio-review/review-s13ocn2b/`.
Copied the union of both recipes' sources, fixture files, recipes and recursively
collected runtime/host/Apple headers once; both unchanged recipes ran from that
same copy. Their own nested build directories remain inside W51 ownership.
One compiler at a time, nice 10, C11 -Wall -Wextra -Werror. ASan/UBSan included
leak detection. Installed compiler/SDL/platform versions are in environment.json.
System compiler and SDL binaries are not part of the source manifest.

Exact recipe commands (both exited 0):

```sh
python3 build/w51-apple-audio-review/review-s13ocn2b/source/tests/astra_wave50/apple_audio_recipe.py > build/w51-apple-audio-review/review-s13ocn2b/w50-recipe.log 2>&1
python3 build/w51-apple-audio-review/review-s13ocn2b/source/tests/astra_wave48/game_media_session_recipe.py > build/w51-apple-audio-review/review-s13ocn2b/w48-recipe.log 2>&1
```

Full stdout in those logs; each ends `LIVE_DRIFT=[]`. Per-command JSON,
compile/run logs, executable hashes and nested source/output manifests remain
in source/build/w50-apple-audio/verify-* and source/build/w48-audio-compose/verify-*.
The outer verifier checks both nested closures against the common manifest,
checks their source/output hashes and compares ALL outer inputs to the actual
shared tree. This avoids mistaking a recipe's frozen-parent drift check for
verification of current live inputs.

Executed (exit 0):

```sh
python3 build/w51-apple-audio-review/review-s13ocn2b/check_evidence.py
```

```text
w50: 9 builds/runs PASS; compiler logs empty; nested source/output hashes verified
W50_INPUT_MANIFEST_SHA256=e1b756aa6a6f94a05efc9892bc5e50f751997c66ef2af62136112f43008125b9
W50_OUTPUT_MANIFEST_SHA256=cbaddb4c6621a9f436a7d1754a82bf9fd8a20e01e078f396d9a272cf7cf51d69
w48: 3 builds/runs PASS; compiler logs empty; nested source/output hashes verified
W48_INPUT_MANIFEST_SHA256=0506d3cc03c9bb7f6fb465b889a86c1ec00e75ecb700fac372443d6d58871ddc
W48_OUTPUT_MANIFEST_SHA256=40cb77cf7cbde7b3aa12d9fba5d1572f5e6995dd0d278ec14e89eec05be550df
FROZEN_INPUTS=132
INPUT_MANIFEST_SHA256=f73ba34327ddcf0d06d3aae71e65d2b993f6609fc385db24dc01a67ae0770842
LIVE_WORKTREE_DRIFT=[]
```

Key input SHA-256 hashes (all 132 are in inputs.json):

```text
cc77a464e4f2b756af69d28bb2ed5cd482d2b105aa3ad23e4c9f7c7925880eab  platform/apple/apple_session.c
269e7cb7fe29d4e463df2378875fd10146f0de7d6965f250ec7be71b096b4988  platform/apple/apple_session.h
014a53a72ebf8cbb4952ecc5495091a1a6d56186913ff6c8737b7aa1424bb5b3  platform/host/game_media_session.c
d4ec5bc4a19f7570879d509009c198e090b7015a7b366b550aa644bd16e49f3e  platform/host/game_media_session.h
03bb3b25dbb8e9bc9f8f1d2ac79307a97b3b54f95a87146bbe48f6a103f3e2e1  platform/host/game_audio_binding.c
67257bfeebdb4c951e6c0c3a5ff21c1f44161827d562bdabc222d3ec81ab6dda  platform/host/game_audio_binding.h
cbe3cbfed6802ffc967649e294aa007cb23d787e2a7b1cc1072a5c52777334db  platform/host/game_runtime_session.c
2906a635b486083e8ba2b2704889ec3082261a2807c009ce472f455d40cac476  platform/host/game_runtime.c
00dc7247084266d77f67b51aa33268a1833668a3f14cbe0e0852b8e681c8959b  platform/host/game_session.c
c5da0dc9aed27ec36264a655583bad41402d02bf3e6f1a482aa7ef7394f2b998  runtime/src/dsound_adapters.c
34b49057992025346f0d8fa96ce67eb6822321a2a75322f89051c4d34a3f22f5  runtime/src/winshim.c
3e53d8a317597f8e6803c8dc2ca05a4352b03a57f73239b0190ed4fff73dc6f5  tests/astra_wave50/apple_audio_recipe.py
efd9ef9ac64e3f0fe470d68183c6d46f723a8cb7aa73ffc1e843de154f065919  tests/astra_wave48/game_media_session_recipe.py
```

Also executed (exit 0): `python3 tools/repo_guard.py tree`:

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

`git diff --check -- platform/apple/apple_session.c platform/apple/apple_session.h platform/host/game_media_session.c platform/host/game_media_session.h platform/host/game_audio_binding.c platform/host/game_audio_binding.h`
exited 0 with no output. This is a focused check, not an aggregate acceptance.

FILES: this report; own status/outbox; build/w51-apple-audio-review evidence.
PROPOSALS: no blocking production changes. Optional test-owner follow-up: add
borrowed-mode native pthread-create failure coverage explicitly, beyond the
existing legacy and W48 injection coverage.
NEXT: root may accept this exact combined closure. Re-run the outer checker at
handoff; any changed input requires renewed review/verification. Future device
activation must select one closer and supply the actual producer fence and
resource/pause policy.
