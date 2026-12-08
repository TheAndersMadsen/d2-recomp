# W50 independent audio composition review

2026-10-08 — w50-audio-review.

STATUS: DONE. Accept the frozen W48 composition for its documented portable,
host-serialized contract. No blocking implementation defect reproduced or found
in the reviewed paths. This is not acceptance of boot activation, gameplay,
Apple pause policy, a real producer fence, or device output.

Read `docs/FLEET.md`, `docs/fleet/README.md`, and
`docs/fleet/FLEET_WAVE50.md` before review. The brief's root-level
`fleet/README.md` and `FLEET_WAVE50.md` do not exist; the latter two paths above
are the actual coordination documents. Reviewed W48_AUDIO_COMPOSE and the
new game_media_session C/header read-only, following calls into binding,
runtime, runtime-session, Apple-session, dispatch and DirectSound adapters.
No reverse engineering was needed.

## Findings and evidence

- State and ownership: prepare rejects incomplete teardown/output hooks and
  undecided approval before allocation or registration (`game_media_session.c`,
  lines 65–70). It publishes a retained cleanup handle after runtime ownership,
  but exposes the session only after successful audio registration/attachment.
  Partial registration and failed output startup go to abort, never entry.
  The existing fixture executes registration-ordinal, output-open/start and
  runtime-add-image failures, as well as failed primary-thread creation.
- Union lifetime: the merged array is allocated before runtime mutation;
  runtime and dispatch borrow it. `resources()` frees it only after the
  caller's resource hook returns READY. Runtime retirement clears its spec,
  not that array. Fixture reads the union during pending media/resource
  cleanup, including after dispatch shutdown; ASan/UBSan reports no error.
  gfx must release its cached reference when release_media returns READY.
- Producer fence order: running cleanup joins primary, then quiesces the real
  child group, then invokes the supplied non-group fence. Only READY permits
  binding close and other-media release, followed by session destruction,
  dispatch retirement and checked resource release. An actual failed child
  rollback cleanup blocks every release hook in the fixture. Pending fence
  blocks output close. Completed fence and output-close steps are latched.
- Checked close: 1 maps to READY, 0 to PENDING, and -1 to FAILED (-2 in the
  session convention). Actual unmap failure retains the arena and owner and
  prevents reinitialization; repeated attempts close the stream once. The
  fixture's close -1 injection is synthetic, not a naturally reproduced
  foreign-handle failure. Output-start failure closes its opened stream once
  inside output_open; later teardown does not repeat that close.
- Pre-adoption cleanup: runtime-prepare failure retains an owner whenever the
  underlying runtime took ownership. The fallback retries checked quiesce,
  fence/media, session destruction, retirement, resources, runtime destruction.
  Runtime quiesce/retire accept an already retired runtime, so retrying after
  a pending resource hook does not revive dispatch. The recipe exercises
  runtime preparation failure, but does not inject adoption allocation failure.
- Missing hooks and creator thread: source inspection confirms all three
  hooks are mandatory; borrow/spec/drive/destroy check pthread identity.
  Recursive drive/destroy is refused. Process-wide external serialization,
  no recursive lifecycle callbacks and no independent legacy owner remain
  explicit preconditions. Missing-hook and wrong-thread calls were inspected,
  not separately executed by this review. No new start is allowed after poll
  begins; callers must obey that documented rule on the borrowed session.
- Borrowed configuration: the launch structure itself can expire after
  prepare, but the contracts array and its strings remain borrowed, as stated
  in `game_runtime.h`. Lifecycle/input/backend callback contexts and output
  user/stream dependencies must also survive until their cleanup completes.

The existing recipe provides relevant real-module coverage; no new C test was
created because this review found no concrete defect to reproduce. It would
not satisfy this brief to duplicate the implementation's state machine.

## Frozen verification

Evidence root: `build/w50-audio-review/review-gyn7mxcp/`.
Copied the recipe's exact 128-file closure before compiling, preserving paths
and recording SHA256 in `inputs.json`. Ran the unchanged recipe inside that
copy so even its hardcoded w48 build path stays inside this lane's ownership.
Its nested run is `source/build/w48-audio-compose/verify-ioe0j7j6/`.
One compiler at a time, nice 10; GCC, Clang, Clang ASan/UBSan with leak checks;
no install, assets, guest boot, global aggregate, git write, or production edit.

Executed command (exit 0):

```sh
python3 build/w50-audio-review/review-gyn7mxcp/source/tests/astra_wave48/game_media_session_recipe.py > build/w50-audio-review/review-gyn7mxcp/recipe.log 2>&1
```

Each of the three lanes printed exactly:

```text
PASS close FAILED/PENDING/READY: fence once, close once, union/arena retained, reinit refused
PASS actual child rollback barrier: incomplete worker cleanup precedes every release hook
PASS failed primary launch: checked rollback retains arena until audio completes
PASS real primary session: registration/attach before entry, single output close
PASS partial registration, output open/start and runtime prepare failures: retained abort ownership
PASS union collision/undecided approval rejected without activation; NULL output has no backend effects
game media session: PASS (authored portable composition; no game/device activation)
```

Recipe final line: `LIVE_DRIFT=[]`. The outer check also compares the frozen
inputs against the actual shared worktree, not merely against the recipe's
already frozen parent. Executed command (exit 0):

```sh
python3 build/w50-audio-review/review-gyn7mxcp/check_evidence.py
```

```text
gcc: 6 scenario groups PASS; clean compiler log; output hashes verified
clang: 6 scenario groups PASS; clean compiler log; output hashes verified
asan-ubsan: 6 scenario groups PASS; clean compiler log; output hashes verified
FROZEN_INPUTS=128
INPUT_MANIFEST_SHA256=101911fc9232b21b6e1dd64ddb39a2f6f0e435cffed94f2037b7b4148b56b210
LIVE_WORKTREE_DRIFT=[]
```

Final recheck during handoff exited 1 with:

```text
LIVE_WORKTREE_DRIFT=["platform/apple/apple_session.c", "platform/apple/apple_session.h"]
AssertionError
```

Those two files changed concurrently after the earlier clean check. The frozen
copy and all executable output hashes still verified before the live comparison
failed. Acceptance is strictly for the frozen original closure. The changed
Apple closure requires fresh verification by its owner/root; this lane does
not overwrite or adopt those edits. A later rerun against the live tree can
therefore fail the drift check without invalidating the historical result.

The manifest matches W48's reported input-manifest hash exactly. Compilation
commands/logs, executable output/hashes, nested input/output manifests and the
outer live drift report are retained. The evidence checker initially counted
the summary PASS as an additional scenario and failed; corrected it to count
only lines beginning `PASS `. No production/test source changed for that fix.

Also executed `python3 tools/repo_guard.py tree` (exit 0):

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

`git diff --check` exited 0, no output. Inherited dirty edits were preserved.
Focused verification replaces the generic global gate per the Wave 50 brief.

## Handoff

FILES: this report; `docs/fleet/status/w50-audio-review.md`;
`docs/fleet/outbox/w50-audio-review.md`; private evidence directory above and
`build/w50-audio-review/current-run.txt`. No audio_review_test.c was necessary.
VERIFY: exact commands and actual outputs above.
STATUS: DONE; bounded acceptance of frozen W48 inputs. Final live Apple inputs drifted.
PROPOSALS: no production fix requested. Root/activation owner must still
validate its actual startup/producer fence/resource callbacks, output ownership,
and union use. This review does not approve a concurrently authored boot path.
NEXT: activation owner uses this accepted helper contract and submits actual
production-path evidence; any modified closure needs its own verification.
