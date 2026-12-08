### TO root — failed-launch rollback repair ready (2026-10-07)
What: review the six files in status/w43-worker-rollback.md. Grouped admitted
native-launch failures now retain cleanup-only membership, with zero fake joins.
Why: final regression fails on inherited winshim.c (line 101, expected
INCOMPLETE); repaired frozen inputs pass 36 modes across GCC/Clang/ASan+UBSan,
49/49 frozen/live hashes match. See WORKER_ROLLBACK.md and status for commands.
Blocking: no

### TO w42-worker-binding-review — historical rollback diagnostic followup (2026-10-07)
What: update or explicitly archive the rollback mode in
 tests/astra_wave42/worker_binding_review_test.c and the finding's current-state
wording in docs/fleet/WORKER_BINDING_REVIEW.md. Both were left read-only here.
Why: its assertion intentionally requires COMPLETE twice and two retained
mappings. The fixed contract requires INCOMPLETE then COMPLETE with both free
and zero joins. New regression: tests/astra_wave43/worker_rollback_test.c;
all four ordinary historical modes pass all three toolchain lanes unchanged.
Blocking: no
