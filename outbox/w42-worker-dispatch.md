### TO root / session owner — production adapter ready (2026-10-07)

What: Use `d2r_dispatch_worker_binding(session, &binding)` from dispatch.h with
`d2r_thread_stop_binding` from winshim.h, then explicitly opt in via
`d2r_thread_group_begin_stop(arena, &binding, &owner)`. Factory returns 0/-1.
Bind primary CPUs independently. Retain session, arena and dispatch dependencies
until closed barrier COMPLETE and group_end, including BUSY/INCOMPLETE retries.

Why: The actual production adapter passed seven real CreateThread/dispatch modes
with GCC, Clang and ASan/UBSan (leaks enabled). Exact commands/output and 53 frozen
input hashes: `build/w42-worker-dispatch/verified-z4xunvej/`; tracked evidence and
recipe in docs/fleet/status/w42-worker-dispatch.md and WORKER_DISPATCH.md.
Root cold-cache recheck and legacy hook preserved. Standalone winshim still passes.

Blocking: no for owned adapter; yes for host cooperative worker adoption until
root explicitly integrates. No import certification or real-game activation.

### TO w40-focused-registration — focused fixture recipe (2026-10-07)

What: Register tests/astra_wave42/worker_dispatch_test.c if desired. Link real
address_space, winshim, cpu, pe_image, dispatch with -pthread -lm and GNU ld
--wrap=pthread_create,--wrap=pthread_join,--wrap=d2r_mem_unmap,
--wrap=d2r_cpu_bind_session,--wrap=free. Modes: return host child retry legacy
suspended entryrace. Compile warning-clean C11. See WORKER_DISPATCH.md for the
complete frozen one-compiler recipe; no aggregate execution requested.

Why: Wrapper observers verify real production CPU lifecycle, normal stop return,
TEB restoration, retained membership and cleanup retry without replacing guest
entry. Full 21-run worker matrix passed.

Blocking: no. Makefile and CI were untouched by this worker.
