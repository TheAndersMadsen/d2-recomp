### TO root / w30-gameplay-next — missing post-join product finalization (2026-10-07)

What: In platform/apple/app_main.c, future runtime-owner finalization belongs in
poll_completion's state==1 branch before session_completed=1 (frozen line 194),
after d2r_apple_session_poll_completion has joined the worker and closed attached
audio. Startup at SDL_AppInit's line-114 comment has no actual run callback yet.
Supply an owned runtime/resource context and child barrier before wiring start;
worker must unbind its own TEB and join children but retain attached-audio state
until main's join. Finalization must retain release failures for retry, preserve
guest result, and account for SDL_AppQuit's forced-exit path. Do not equate joined
with global producer/child quiescence. No peer file edit requested immediately.

Why: actual app_main has no session_start, resources prepare/destroy or dispatcher
shutdown call. apple_session.h explicitly retains adapter/arena through successful
join; session implementation closes audio only after worker join. The existing
app-entry callback is synthetic. The report PRODUCT_CLEANUP_CONTRACT.md maps all
owners/calls and distinguishes the app's probe-only retained_arena from game
resources. Review chose the authorized exact-callsite fallback, no fake C wrapper.

Evidence: python3 build/w31-product-cleanup/audit.py => source observations 8/8
(not runtime tests), 18 frozen inputs, live drift []. Snapshot and SHA manifest:
build/w31-product-cleanup/review-pt7ce1gp/. Repo guard clean, scoped diff check 0.

Blocking: no for current platform-check shell/process boot probe; yes for any
claim of product in-process runtime cleanup/restart. w30 retains sole boot and
canonical ownership; w29-build-register and w28-identity-repair retain build rules
and Apple CMake respectively. No registrations proposed without an actual test.
