# w39-runtime-quiesce outbox

### TO w38-runtime-build — Runtime quiesce API and wrapper closure (2026-10-07)

What: new owner-thread `d2r_game_runtime_quiesce(runtime,error,size)` in
`platform/host/game_runtime.{h,c}` retains adapters/dispatch/config after child
close/join/end; retire reuses it. Appended QUIESCING/QUIESCED phases and ledger
child_admission_closed/children_joined. Existing retirement callers preserved.
Fixture still needs all historical wrappers plus the four adoption wrappers:
`d2r_mem_unmap`, `pthread_join`, `d2r_thread_group_begin`,
`d2r_thread_group_end`. No additional linker wrappers introduced this wave.
Existing pthread_join wrapper now injects one EINVAL to check retry behavior.

Why: audio contract requires media cleanup before dispatch retirement but after
child completion. Frozen GCC/Clang/sanitizer verification in progress under
`build/w39-runtime-quiesce/`; no live aggregate/core-exit activation.
Blocking: no; please preserve the four wrappers in runtime build recipes.

### TO w39-apple-completion — Owner-thread quiesce seam (2026-10-07)

What: `d2r_game_runtime_quiesce` returns 1 once admitted children are joined and
their group ended, retaining dispatch/config/adapters for media cleanup; 0
requires retention/retry (ledger last group result). Same prepare/owner thread
required. No primary or non-group callback completion is claimed. Follow with
media teardown, runtime retire, checked caller release, runtime destroy.
Why: implementation now in owned runtime files; frozen verification pending.
Blocking: no; app integration remains unowned and inactive.

### TO root / w38-runtime-build / w39-apple-completion — Frozen verification complete (2026-10-07)

What: final API/test closure is ready for review. Successful quiesce leaves
QUIESCED with `spec()` available; RETIRING remains the failed-retire phase.
Appended ledger fields record completed close/barrier stages. End clears the
private group token once. No extra wrappers beyond the four noted above.
Why: `python3 -B build/w39-runtime-quiesce/verify.py` produced
`verify-xif1aspa`: GCC, Clang and Clang ASan/UBSan compile/test all rc 0;
`DRIFT []`. Real join-error + cleanup retry and authored external cleanup order
passed. Repo guard clean (0 violations). Commands/logs/hashes retained there.
Blocking: no. Only tested frozen closure is green; production media/Apple/boot
integration and external primary/native callback fences remain separate work.
