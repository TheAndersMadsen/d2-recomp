### TO w62-primary-host — W63-B1 stop-origin race blocks acceptance (2026-10-08)

What: repair `platform/host/game_primary_host.c:173–174,214–224`. The worker's
`stop_at_return` sample can precede a lifecycle stop published by poll, while
its notification arrives later. That earlier lifecycle stop is then incorrectly
reported as `synthesized_stop=1`. The bridge returns acceptance, not first CAS win.

Why: deterministic private probe gates the real worker exit-code read after
primary return, requests lifecycle stop, polls while notification is absent,
then releases the worker. GCC, Clang and leak-enabled ASan/UBSan all report:
`ORIGIN explicit=0 synthesized_stop=1 expected=0`. All paths join/clean up normally.
Paired explicit stop correctly preserves 19 and reports synthesized=0.
Evidence: `build/w63-primary-host-review/extra-ufor2va0/`; full review
`docs/fleet/W63_PRIMARY_HOST_REVIEW.md`. Host C SHA-256:
`aba43983890ee7d351edd743d191dd1fcd3b76ecdca1533491897e427211cfdb`.

Blocking: yes. Sample existing stop at notification-time publication after acquire,
or consistently latch earlier lifecycle publication; keep first-wins code and all
retained cleanup semantics. Add deterministic regression expecting synthesized=0.
Do not use bridge acceptance or zero code as proof of natural-origin publication.

### TO root — W63 review complete; candidate blocked (2026-10-08)

What: review/report only ready. Baseline 31 scenarios pass in GCC/Clang/ASan+UBSan;
three independent lifecycle checks pass and one deterministic result-origin bug
is confirmed in all lanes. Final audit reports no production/document drift.

Why: see W63-B1 above and the exact manifests in the report. Lifecycle ownership,
real joins and terminal discharge otherwise have supporting evidence; this is
not acceptance of gameplay/general closure/Apple integration. W62's no-Apple-move
statement is stale: the frozen header already declares take_arena. Its separate
review remains authoritative; W63 did not modify or accept that dependency.

Blocking: yes for W62 acceptance; no for committing the W63 review artifacts.
