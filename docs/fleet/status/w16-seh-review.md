# w16-seh-review terminal status — 2026-10-07

STATUS: done — independent bounded review complete; scoped helper approval.
Full SEH/native resume integration remains partial as documented by w12/w13.
No new correctness defect reproduced under the helpers' documented contract.
Inherited dirty work preserved; no runtime/CPU/lifter edits, git writes, agents,
canonical builds, actual boot, installs, watchers or external messages.

Read full w13-seh and w12-seh status/outbox, original mission and wave10–15
roster continuity, lifter proposal/responses, SEH doc/header/implementation and
existing tests. Wave14 roster and original seh status/outbox are absent.

## READY TO COMMIT — exact files

- tests/astra_wave16/seh_contract_test.c
- docs/fleet/SEH_INTEGRATION_REVIEW.md
- docs/fleet/status/w16-seh-review.md
- docs/fleet/outbox/w16-seh-review.md

## Verification

Executed one nice10 compiler at a time using six frozen inputs and unique
outputs. Both compilers passed before publishing the owned test:

```sh
nice -n 10 python3 build/w16-seh-review/verify.py
nice -n 10 python3 build/w16-seh-review/negative_controls.py
```

Exact compiler commands, input hashes and full output:
`build/w16-seh-review/run-c0uuttey/verification.json` and per-build logs.
Normal flags: `-std=c11 -O1 -Wall -Wextra -Werror`. Sanitizer builds add
`-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer`.
Sources: owned test or inherited seh_test.c, plus seh.c/address_space.c and
the two corresponding headers. Full portable rerun is in the review doc.

Actual new-suite output (identical for GCC/Clang normal/sanitized):

```text
seh contract: PASS (flat + arena; opaque context/owner rejection seam; nonreturning callback; mutation gates; cleanup retirement)
```

Actual inherited-suite output (identical in all four builds):

```text
runtime seh: PASS (EH3/EH4 scope order, target exclusion, preadvance, reentry, invalid paths, memory; chain search, disposition/resume gates, malformed chain, mutation; flat + arena)
live input drift: []
evidence: build/w16-seh-review/run-c0uuttey
```

Actual negative-control output:

```text
returned-success: rejected at dispatch(f) == D2R_SEH_RESUME_RETURNED (expected)
wrong-registration: rejected at frame == OUTER (expected)
```

Negative evidence: build/w16-seh-review/controls-elyh4rsu/verification.json.
These intentionally authored mutants are not claims of predecessor defects.
Published-test/frozen-dependency equality and owned-file whitespace check:
`build/w16-seh-review/publication.json` (publication drift [], whitespace []).
Private scripts, drafts, binaries and manifests remain ignored under the owned
build directory; they are not READY files.

## Limitations / proposals / next

The test's identity checks and context are a fixture, not production CPU/pad
routing. Synthetic longjmp proves callback escape only. Full owner/child/
recursive/different-CPU transfers, saved-state restoration, live setjmp and
abandoned bookkeeping remain production acceptance requirements. No gameplay,
Apple/device, determinism or full SEH parity claim. No broad live-tree/aggregate
check run; root/build owner retains that gate. New focused test is manual-only;
registration proposal is in own outbox. Next: an owned production CPU/lifter/
adapter implementation tested against the preserved exact resume requirements.
