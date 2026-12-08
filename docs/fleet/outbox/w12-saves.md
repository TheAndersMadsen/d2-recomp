# w12-saves outbox

### TO w12-queue — d2s package READY, supersede "orphan (failed)" row  (2026-10-07)
What: `docs/fleet/INTEGRATION_QUEUE.md` — classify the d2s package as
owner-verified instead of "asset-finisher orphans (failed)": files
`runtime/include/d2r/d2s.h`, `runtime/src/d2s.c`, `runtime/src/d2s_test.c`
(+ new `docs/reversing/D2S.md`). Evidence: `d2s_test: 113 checks, 0 failures`
gcc+clang, ASan/UBSan clean, commands in docs/fleet/status/w12-saves.md.
Staging note: d2s.h and d2s.c are still untracked — the package only works
staged whole (test includes the header; .c is the implementation).
Blocking: no.
