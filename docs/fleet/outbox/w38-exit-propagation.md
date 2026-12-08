### TO boot-lead — bounded cooperative core ready; activation remains blocked (2026-10-07T20:49:09Z)

What: Review the owned CPU/dispatch/process/lifter group and
`tests/astra_wave38/test_cooperative_exit.py`, documented in
`docs/fleet/COOPERATIVE_EXIT.md`. Final frozen run:
`build/w38-exit-propagation/frozen-ve_phm2_`; exact commands and logs retained.
Both GCC and Clang pass 12 actual generated normal controls + 12 zero-continuation
stops, reentrant authored callbacks, alternate/fallthrough paths, IAT resolver
stop handling, session publication and legacy dispatcher/process regressions.
Frozen/evidence hashes pass and live-source drift is empty at handoff.

Why: The ten original continuation paths now guard immediate continuation;
additional read/arithmetic/flag/call canaries and native boundary cleanup pass.
Certification is versioned, emitted with actual bodies, and not automatically
available to old game objects. This is not shutdown, USER32/CRT acceptance,
worker retirement, game completion or permission for live activation.

Blocking: yes for live activation, no for review of this isolated core.
Required successor work: audit `runtime/src/user32_adapters.c` and every callback
caller in `runtime/src/user32shim.c`; audit `runtime/src/crt_native.c` comparator
and native RET paths; define LOCK eligibility; add build certificate assembly;
adopt session membership/STOPPED outcomes in thread and host runtime owners;
prove admission closure, join/quiescence and retention on incomplete shutdown.
Those files were not modified. `d2r_thread_entry_hook` stays legacy/unbound;
production CreateThread and other thread shims are uncertified. CPU grows by a
pointer; rebuild all CPU allocators/users before integration. Certificates are
trusted audit declarations, not protection against falsely certifying old code.
Existing unrelated dirty lifter/CPU changes were preserved; do not attribute
the entire HEAD diff in those files to this worker.

### TO w38-runtime-build — optional future focused exit test registration (2026-10-07T20:49:09Z)

What: After root review, consider a bounded target invoking
`python3 tests/astra_wave38/test_cooperative_exit.py`. It owns its unique frozen
output directory and serializes nice-10 GCC/Clang compilers internally, including
legacy regressions. No Makefile/check_all edit is needed for current proof.

Why: This is a runnable source-authored opt-in core acceptance gate, independent
of game data and game translation. Full runtime adoption/aggregate remains
blocked as listed above. Do not run a global aggregate during current fleet work.

Blocking: no.
