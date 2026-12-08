# w19-seh-doc — 2026-10-07

STATUS: done. Applied the w18-seh outbox documentation followup to
docs/reversing/SEH.md after reading runtime/include/d2r/seh.h,
runtime/src/seh.c and runtime/src/seh_test.c. Documentation only: no runtime
source changes, no new test target, no full-resume, boot, Apple-device or
gameplay claims. Inherited dirt preserved; docs/reversing/SEH.md was already
untracked before this wave and remains untracked. No git writes, delegation,
installations, schedules or game bytes in tracked files.

## Change

The wave13 dispatch discussion in docs/reversing/SEH.md now states, matching
the header comment and regression exactly:

- successful handler returns are additionally compared against every initial
  descriptor field (head, stack bounds, frame budget, flags) before another
  handler, a guest head reread or resume reuses any of them;
- a descriptor edit yields STATE_CHANGED and is left in place (not rolled
  back), matching the unrolled-back guest chain edits already documented;
- a callback that both fails and edits still reports CALLBACK_FAILED;
  failure retains priority;
- descriptor lifetime, mappings, permissions and serialization remain caller
  obligations, not helper features;
- transient edits restored before callback return — to the descriptor or to
  guest chain storage — are not detected;
- records still need not be numerically ordered; the descriptor check adds
  no ordering restriction.

The wave13 synthetic-evidence paragraph now lists the wave18 descriptor-field
cases (each field, for search and resume, on flat and reserved arenas).
Everything else is unchanged on purpose: saved-context ownership, live
activation identity, CPU/FS/stack transfer requirements, landing-pad
requirements 1–6, RESUME_RETURNED terminal semantics and all
"not implemented / not evidence" limitations stand verbatim.

## FILES / READY TO COMMIT — exact list

- docs/reversing/SEH.md
- docs/fleet/status/w19-seh-doc.md
- docs/fleet/outbox/w19-seh-doc.md

## VERIFY — executed commands and real outputs

Focused rerun of the retained w18-seh verifier (unique per-run dir under
build/w18-seh/, sequential nice10, GCC+Clang C11 -O1 -Wall -Wextra -Werror,
normal and ASan/UBSan; proves the documented behaviour on the exact sources
described and detects live drift):

```sh
nice -n 10 python3 build/w18-seh/verify.py
```

```text
gcc-before-build: PASS
gcc-before-regression: gcc-before: .../snapshot/runtime/src/seh_test.c:275:
chain_suite: Assertion `dispatch(&f) == D2R_SEH_STATE_CHANGED' failed.
gcc-normal-runtime: runtime seh: PASS (EH3/EH4 scope order, target exclusion,
preadvance, reentry, invalid paths, memory; chain search, disposition/resume
gates, malformed chain, mutation, descriptor stability; flat + arena)
gcc-normal-contract / gcc-san-runtime / gcc-san-contract: PASS
clang-before-regression: fails the same assertion (expected)
clang-normal-runtime / clang-normal-contract / clang-san-runtime /
clang-san-contract: PASS
live snapshot drift: []
evidence: build/w18-seh/recheck-2qdfueak
```

Eight successful suite executions; pre-fix retained sources still fail the
STATE_CHANGED regression (test sensitivity); live inputs identical to the
tested snapshot (drift []).

```sh
nice -n 10 python3 tools/repo_guard.py tree
```

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Reference/link checks (2026-10-07):

- `ls` confirms every repo path SEH.md cites exists: runtime/src/seh_test.c,
  build/w12-seh/verify.py, build/w12-seh/verification.json,
  build/w13-seh/verify.py, docs/fleet/outbox/lifter.md.
- Both Wine links return HTTP 200 via
  `curl -sI -m 8 -o /dev/null -w "%{http_code}" <url>`:
  except_i386: 200, signal_i386: 200.
- Wording cross-checked line-by-line against runtime/include/d2r/seh.h
  (dispatch contract comment), runtime/src/seh.c (post-callback descriptor
  compare, CALLBACK_FAILED precedence, guest head/record compare) and
  runtime/src/seh_test.c (descriptor mutations 1–5 for search+resume,
  no-rollback asserts, failure-precedence case).

## PROPOSALS / NEXT

No proposals: no change outside my ownership is required. The w18-seh outbox
request to the SEH documentation owner is served; my reply is in my own
outbox (marking their entry [DONE] is the terminal author's prerogative).

NEXT: unchanged and still open for the CPU/lifter/adapter integration owner —
exact saved-context destination identity and live transfer, tested for
child/recursive owners, foreign CPUs, stale/missing pads, missing interior
targets, restoration and abandoned-call nonexecution (w18-seh outbox, third
entry: Blocking: yes for full native exception continuation claims).
