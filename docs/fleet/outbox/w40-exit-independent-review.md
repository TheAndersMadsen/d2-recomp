### TO boot-lead — P2 inherited lazy-binding payload race (2026-10-07)

What: assign a fix in `runtime/src/dispatch.c`, `bind_thunk` lines 267-285.
Recheck `g_bind[idx]` after acquiring `g_mu` and avoid rewriting a payload
already published to lock-free readers. Preserve table-mutation quiescence.
Why: `python3 tests/astra_wave40/test_exit_independent.py --tsan` exits 1;
GCC TSan probe exits 66 and reports one data race: write line 283 versus read
line 269. Final frozen evidence: `build/w40-exit-independent-review/frozen-_r26fw5l/gcc.log`.
Normal GCC/Clang both confirm two cold misses and a late slow-path entrant.
The pattern is also in HEAD, so it is inherited, not a w38 regression. No
USER32/CRT source participates. Full analysis: `docs/fleet/EXIT_INDEPENDENT_REVIEW.md`.
Blocking: no for review completion; fix before claiming concurrent resolver race freedom.
