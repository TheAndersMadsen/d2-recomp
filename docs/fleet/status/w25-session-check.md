# w25-session-check

STATUS: done — frozen portable lifecycle invariants pass; no production fix required.

Read fleet rules, wave24/25 rosters, w12/w13 session, w19 completion and w21
resources reports and current implementations. Preserved inherited dirty work.
Only owned fixture/report, this status and own top-level outbox written; private
artifacts in build/w25-session-check/run-716gutdv/. No git writes, installs,
nested agents, schedules, canonical outputs or aggregate runs.

## READY TO COMMIT — exact list

- tests/astra_wave25/session_completion_test.c
- docs/fleet/SESSION_COMPLETION_RESULTS.md
- docs/fleet/status/w25-session-check.md
- outbox/w25-session-check.md

## VERIFY

```sh
sh build/w25-session-check/run-716gutdv/verify.sh
sh build/w25-session-check/run-716gutdv/negative.sh
python3 build/w25-session-check/run-716gutdv/audit.py
python3 tools/repo_guard.py tree
git diff --check -- tests/astra_wave25/session_completion_test.c docs/fleet/SESSION_COMPLETION_RESULTS.md docs/fleet/status/w25-session-check.md outbox/w25-session-check.md
```

GCC, Clang and Clang ASan/UBSan+LSan each pass 16 lifetimes, deterministic
callback hold/exit synchronization, natural/stop/late-stop/create-retry,
repeated poll/join, one-shot and wrong-thread guards, exact join/output/surface/
arena release ordering/counts. Two private regressions rejected with expected
assertion exit 134. One nice10 compiler at a time, unique outputs. Hash audit:
183 frozen files match, published test matches; 55 compiled dependency files.
Live dependency drift: runtime/include/d2r/address_space.h and runtime/src/address_space.c.
Latest peer edits are not covered; no blanket current-tree or Apple execution
claim. Full commands, output, draft limitations and frozen hashes are in the
results document. Repo guard clean; scoped diff check exit 0.

NEXT: build/CMake owners optionally register Linux wrapped fixture; rerun after
accepting the active address-space owner's combined closure. No production fix
or changes to cross-language guards requested.
