# w26-bink-review — 2026-10-07

STATUS: done. Independent scoped review passed; no blocking defect found in
terminal w23 optional lifecycle. Real-media successful guest open and playback
remain gated. Shared source read-only, all inherited dirty work preserved.

## READY TO COMMIT

- tests/astra_wave26/bink_binding_review_test.c
- docs/fleet/BINK_BINDING_REVIEW.md
- docs/fleet/status/w26-bink-review.md
- docs/fleet/outbox/w26-bink-review.md

Only these owned deliverables and ignored build/w26-bink-review artifacts were
written. No git writes, installs, nested agents, schedules, boot, canonical or
aggregate work. One sequential nice-10 compiler at a time. No source changes
requested as a prerequisite to accepting this bounded review package.

## VERIFY

Executed commands (from repository root):

```sh
nice -n 10 python3 build/w26-bink-review/verify.py
nice -n 10 python3 build/w26-bink-review/real_verify.py
nice -n 10 python3 build/w26-bink-review/review_verify.py
nice -n 10 python3 build/w26-bink-review/live_verify.py
nice -n 10 python3 build/w26-bink-review/controls.py
nice -n 10 python3 tools/repo_guard.py tree
git diff --check -- tests/astra_wave26/bink_binding_review_test.c docs/fleet/BINK_BINDING_REVIEW.md docs/fleet/status/w26-bink-review.md docs/fleet/outbox/w26-bink-review.md
```

The first two scripts are exact owner runners with only their output directory
changed into this review's private build root. Verified that equality explicitly.
Reproduction details and portable standalone link recipe are in the report.

Actual key output (repeated passing lanes condensed):

```text
RUN build/w26-bink-review/verify-9tz0vu3t
bink lifecycle: PASS (origin, ownership, flags, metadata, rollback, reset, stale object, arena cleanup)
audio stubs: PASS
runtime winshim: PASS
async_source_test: 522 checks, 0 failures
Source drift: none
RUN build/w26-bink-review/real-ktf4mi97
private Bink: decoded 1 frame from origin 7; unknown metadata rejected; decoder closed once; caller handle preserved: PASS
Source drift: none
RUN build/w26-bink-review/review-wf_5nemo
bink binding review: PASS (metadata gates independent; borrowed inode/origin; prefix; rollback; explicit backend; replacement handle preserved)
Source drift: none
RUN build/w26-bink-review/live-icqb8beu
verify-9tz0vu3t source drift: none
real-ktf4mi97 source drift: none
RUN build/w26-bink-review/controls-2xxa7fd7
omit-frame-gate: expected rejection assertion fired (SIGABRT); PASS
omit-mode-gate: expected rejection assertion fired (SIGABRT); PASS
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Owner replay passed all 12 synthetic plus 3 real lanes, frozen and live.
Independent test passed GCC/Clang/Clang ASan+UBSan frozen and live (6 lanes).
Private mutated guards each trigger the expected failed-open assertion; core
dumps disabled. Final source hash comparison against all three frozen snapshots
still reports no drift. Diff whitespace check exits zero without output.

## PROPOSALS / NEXT

Report specifies an opt-in Bink-only decoder metadata query with independent
exact-count/header-mode validity bits, strict rejection of unknown values and
a concrete validation checklist. Existing evidence does not establish raw header
offsets/masks or FFmpeg nb_frames provenance; those must be proved before the
metadata implementation or successful real-media guest admission. No guessing
fps*duration, no decoded-so-far count, no pretend playback.

New audio binding draft was read after it appeared. No direct Bink callback/
registry ownership conflict observed in its source/dependency; own outbox gives
adapter-order and teardown constraints, with audio composition testing left to
that owner. w25-bink-packing remains independent owner of pixel-contract work.
World/aggregate owner retains aggregate acceptance and all boot/canonical work.
