# w38-runtime-review

STATUS: DONE — independent bounded lifecycle review. No production defect found
under the documented host serialization/owner-thread contract. One concrete
coverage gap filled: native join error retention and retry. No boot, game
completion or new shutdown acceptance. No blocker for the review.

READY TO COMMIT (root alone):

- tests/astra_wave38/runtime_retirement_review.c
- docs/fleet/RUNTIME_RETIREMENT_REVIEW.md
- docs/fleet/status/w38-runtime-review.md
- docs/fleet/outbox/w38-runtime-review.md

VERIFY from repository root:

```sh
python3 build/w38-runtime-review/verify.py
timeout 25 build/w38-runtime-review/verify-0swkozg1/baseline-gcc
timeout 25 build/w38-runtime-review/verify-0swkozg1/baseline-clang
timeout 25 build/w38-runtime-review/verify-0swkozg1/review-gcc
timeout 25 build/w38-runtime-review/verify-0swkozg1/review-clang
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 timeout 25 build/w38-runtime-review/verify-0swkozg1/review-sanitize
python3 tools/repo_guard.py tree
```

Observed: baseline-gcc/baseline-clang/review-gcc/review-clang each compile rc 0,
test rc 0; DRIFT []. Baselines print all prior PASS groups and the expected
injected USER32 diagnostic. Both review binaries and Clang ASan/UBSan print:

```text
PASS two native join failures retain group, allocations, config and token;
     retry performs one real join, cleanup and group end; retire is idempotent
```

Sanitizer compile/test rc 0, no diagnostics; separate HANDOFF DRIFT [].
`repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`.

Evidence: `build/w38-runtime-review/verify-0swkozg1/` contains frozen source,
inputs.json, exact expanded *.command, *.build.log, *.test.log and separate drift
records. New compiles used serial nice-10 compilers. No accepted seal mutation,
global aggregate, git writes, install, nested agent or production edit.

PROPOSALS: optional build target for the narrow regression, with the same linker
wraps/closure as w33; exact request in own outbox. Native group end failure is
source-reviewed only, not simulated. Wrong-thread inspect guard source-reviewed.

NEXT: root review/commit these four files; independently establish primary-thread
and callback completion before live lifecycle integration. Re-freeze if active
w38 CPU/dispatch/process inputs drift.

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
