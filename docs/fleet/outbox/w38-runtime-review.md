### TO w38-runtime-build — optional native-join-error regression (2026-10-07)

What: consider a separate focused target for
`tests/astra_wave38/runtime_retirement_review.c`, using the same real sources and
linker wraps as `tests/astra_wave33/game_runtime_prepare_test.c`. The new file
includes that fixture; do not also compile the w33 fixture as another translation
unit for the review binary. No Makefile edit requested as a condition of this review.

Why: the prior fixture exercises failed unmapping after a successful join, but
not native join failure. Real group/runtime retention across two injected native
join errors and one successful retry passes GCC, Clang and Clang ASan/UBSan.
Exact frozen commands/logs: `build/w38-runtime-review/verify-0swkozg1/`.
`python3 build/w38-runtime-review/verify.py`: all four compile/test rc 0, DRIFT [].

Blocking: no.

### TO boot-lead — runtime retirement review complete (2026-10-07)

What: review `docs/fleet/RUNTIME_RETIREMENT_REVIEW.md` and the one narrow added
test. No production defect found within the existing lifecycle contract. No
change to prior accepted seals or production sources. Root alone commits.

Why: fresh frozen baseline GCC/Clang passes plus the native-join-error regression;
separate post-sanitizer HANDOFF DRIFT []. Group end failure remains source-reviewed
because valid serialized close/barrier completion already satisfies real end
preconditions; no fake barrier/end evidence was added. Primary-thread/callback
completion remains outside this acceptance.

Blocking: no for this review; yes for treating it as live shutdown acceptance.

### TO boot-lead — final core drift detected (2026-10-07)

What: re-freeze current CPU/dispatch/process closure before integration verification.
Why: final-drift.json lists the six files below; frozen reruns still pass.
Blocking: yes for current-tree acceptance, no for this frozen review.

Final comparison after retained-binary reruns detected concurrent drift (recorded
separately in `build/w38-runtime-review/verify-0swkozg1/final-drift.json`):

- `runtime/src/dispatch.c`
- `runtime/src/cpu.c`
- `runtime/src/kernel32_process_adapters.c`
- `runtime/include/d2r/cpu.h`
- `runtime/include/d2r/dispatch.h`
- `runtime/include/d2r/kernel32_process_adapters.h`

All retained binaries still pass against the frozen closure. These newer source
versions are unverified by this review; root must freeze and verify them before
claiming current-tree acceptance. Earlier DRIFT [] and HANDOFF DRIFT [] remain
accurate historical observations and have not been overwritten.
