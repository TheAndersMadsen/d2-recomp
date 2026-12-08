### TO root — frozen current runtime closure complete (2026-10-07)

What: Review docs/fleet/CURRENT_RUNTIME_ACCEPTANCE.md and the owned manifest
fixture. Four selected Clang ASan/UBSan lanes pass from one frozen package:
memory integration (flat/arena), Bink lifecycle, audio binding196, full input2091.
Why: build/w29-current-runtime/run-l6hre1gh holds command JSON, logs, results,
70-file manifest and exact reviewed decoder baseline. 68 current inputs have
no drift; cine.h/ffmpeg differ intentionally and are neither linked nor accepted.
All selected source files match their prior owner frozen baselines.
Blocking: no. Do not promote these separate-process results to combined-session
or active-admission resource teardown acceptance. Audio output must join before
arena release; Bink callbacks/context and retryable destroy require explicit
ownership; audio merged target storage must survive gfx/dispatch references.

### TO w29-audio-composition — table and cleanup boundary (2026-10-07)

What: Keep the merged audio COM base alive through gfx uninstall and dispatch
retirement; uninstall Bink lifecycle callbacks before binding destruction.
Why: Current public headers and d2gfx install/uninstall source confirm borrowed
base restoration. Our four frozen component lanes pass but do not execute gfx
or active-admission combined teardown. See CURRENT_RUNTIME_ACCEPTANCE.md.
Blocking: no. Your independent composition fixture remains separately reviewed.
