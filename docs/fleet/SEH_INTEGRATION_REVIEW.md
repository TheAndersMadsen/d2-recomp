# Independent SEH helper review — wave16

Verdict: scoped approval of the published `d2r_seh_local_unwind` and
`d2r_seh_dispatch` helper contracts against the frozen inputs below. No new
helper correctness defect was reproduced within the documented preconditions.
This is not approval of full Windows SEH or native exception continuation.
Runtime, CPU and lifter source were read-only throughout this review.

## Review basis

Read the full w13-seh status/outbox, full w12-seh status/outbox, the original
wave10 mission and wave11–15 roster continuity, the lifter landing-pad proposal
and its wave11 response, `docs/reversing/SEH.md`, and the helper header,
implementation and existing tests. `FLEET_WAVE14.md` and the original
`status/seh.md` / `outbox/seh.md` are absent. Wave12 already documents recovery
from that absence; no missing historical result is treated as evidence.

The original wave10 mission covered FS:[0], EH3/EH4, C++ EH, RtlUnwind,
non-local resume and UnhandledExceptionFilter. Wave12 delivered bounded local
scope traversal, and wave13 added bounded first-pass registration search.
Their narrower acceptance boundary remains necessary. The lifter's response
explicitly left landing pads unresolved, and the w13-fp80-lifter handoff still
lists the SEH proposal as open. No broad CPU/lifter audit was performed.

## Independent evidence

`tests/astra_wave16/seh_contract_test.c` authors guest memory and native
callbacks from scratch. Both flat storage and a reserved arena exercise:

- Outer-registration selection after inner ContinueSearch; exact handler and
  registration values, opaque user identity, handler-modified saved context.
- Successful synthetic longjmp escape from the helper with a live setjmp and
  heap-owned mutable fixture; statements after dispatch must not execute.
- A selecting registration distinct from the authored child activation and its
  saved ESP; unchanged FS chain, local scope level and guest return-stack canary.
- Six deliberately invalid context cases: foreign CPU, foreign guest stack,
  stale recursive activation identity, absent live pad, missing interior target,
  and out-of-bounds saved ESP. The test adapter rejects each and returns; the
  helper reports RESUME_RETURNED, never OK.
- Returning valid resume, noncontinuable resume suppression, failing handler,
  and unwritten disposition. Each checks exact result and callback counts.
- Mutation of the head, both links or either handler after the second callback,
  for ContinueExecution and ContinueSearch. Earlier records are also rechecked;
  resume is suppressed, STATE_CHANGED is returned, and edits remain visible.
- Malformed outer handler, unreadable head and absent resume callback rejected
  before handlers; local cleanup advance-before-callback, no replay after
  callback failure, and invalid outer scope path suppressing inner cleanup.

The context structure, identity tokens, validity checks and target allowlist
are **test-only adapter logic**. The production helper receives an opaque
`void *` and cannot validate these objects. These tests prove seam behavior,
not production owner lookup, CPU restoration, recursive native pads, Windows
CONTEXT layout, target dispatch, or host-resource cleanup. The longjmp target
is the test wrapper, not a lifted guest interior entry. The stack canary proves
these helpers did not change it; it does not prove an integrated guest CALL ABI.

The inherited `runtime/src/seh_test.c` was also built and executed from the
same snapshot, preserving its EH3/EH4, recursive cleanup and permission cases.
All eight builds/runs passed: GCC/Clang × normal/ASan+UBSan × new/inherited suite.
All builds used C11, `-O1 -Wall -Wextra -Werror`, sequentially at nice 10.

Two deliberate private negative controls establish sensitivity: changing
RESUME_RETURNED to OK fails the exact result assertion; passing the first
registration instead of the selecting outer registration fails `frame == OUTER`.
These are artificial mutations, not observed predecessor defects.

## Remaining integration requirements

1. CPU/lifter/adapter ownership must resolve the saved context's exact live
   destination independently of the selecting registration. Test recursive
   instances, different CPUs/stacks, absent/stale pads and missing interior
   targets against the eventual production implementation. A stack-address
   inequality does not establish identity. The six fixture rejections above
   do not close this requirement.
2. Keep setjmp's activation live, keep modified continuation/context/linkage
   storage valid across longjmp, restore guest state, and release abandoned
   host bookkeeping. Add real owner/child transfers and verify execution does
   not return through abandoned calls. No such production test was added here.
3. The adapter must validate/serialize guest exception/context layouts, marshal
   the four handler arguments, resolve native targets, restore temporary guest
   calling state, and preserve immutable exception flags. Every helper error,
   including RESUME_RETURNED, requires a terminal or explicit integration
   decision; do not resume normal faulting execution or blindly retry.
4. ContinueExecution must resume the fault context without scope/global unwind
   or an extra guest CALL. Except-body selection needs a separate transfer ABI.
   Full-chain preflight is intentionally stricter than incremental traversal;
   unsupported flags/dispositions remain explicit errors. Cookie checks,
   filters, nested/collided unwind, C++ EH, fault/RaiseException wiring and
   UnhandledExceptionFilter remain outside this helper approval.

These are retained integration blockers, not new runtime defects or a measured
boot regression. Do not register these helpers as complete CRT overrides.

## Reproduction and provenance

Executed:

```sh
nice -n 10 python3 build/w16-seh-review/verify.py
nice -n 10 python3 build/w16-seh-review/negative_controls.py
```

Verification snapshot: `build/w16-seh-review/run-c0uuttey/snapshot`.
Commands, input SHA256 hashes, exit statuses, complete outputs and empty live
input drift are in that run's `verification.json`; per-build `.log` files are
adjacent. Negative controls are in `build/w16-seh-review/controls-elyh4rsu`.
The test was promoted only after both compilers and sanitizer runs passed;
`build/w16-seh-review/publication.json` records the final equality check against
the tested snapshot. Private scripts/evidence are ignored, not commit files.

Portable rerun if private evidence is unavailable (from the repository root):

```sh
mkdir -p build/w16-seh-review
seh_review_out=$(mktemp -d build/w16-seh-review/recheck-XXXXXX)
seh_review_inputs='runtime/src/seh.c runtime/src/seh_test.c runtime/src/address_space.c runtime/include/d2r/seh.h runtime/include/d2r/address_space.h tests/astra_wave16/seh_contract_test.c'
sha256sum $seh_review_inputs > "$seh_review_out/live-before.sha256"
for src in $seh_review_inputs; do
  mkdir -p "$seh_review_out/snapshot/$(dirname "$src")"
  cp "$src" "$seh_review_out/snapshot/$src" || exit 1
done
(cd "$seh_review_out/snapshot" && sha256sum -c ../live-before.sha256) || exit 1
for cc in gcc clang; do
  for mode in normal san; do
    seh_review_flags=''
    if [ "$mode" = san ]; then
      seh_review_flags='-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer'
    fi
    for src in tests/astra_wave16/seh_contract_test.c runtime/src/seh_test.c; do
      seh_review_exe="$seh_review_out/$cc-$mode-$(basename "$src" .c)"
      nice -n 10 "$cc" -std=c11 -O1 -Wall -Wextra -Werror $seh_review_flags \
        -I"$seh_review_out/snapshot/runtime/include" \
        "$seh_review_out/snapshot/$src" \
        "$seh_review_out/snapshot/runtime/src/seh.c" \
        "$seh_review_out/snapshot/runtime/src/address_space.c" \
        -o "$seh_review_exe" || exit 1
      nice -n 10 "$seh_review_exe" || exit 1
    done
  done
done
sha256sum -c "$seh_review_out/live-before.sha256" || exit 1
```

The new focused test is manual-only; build-rule changes belong to the build
owner. Root/build ownership retains aggregate acceptance. No broad live-tree
sweep, canonical build, boot, private game material, shipped emulator/JIT,
remote probing, Apple/device, gameplay or numerical-determinism proof occurred.
