### TO root — audio close loses retry state; composed retention verified (2026-10-08)
What: assign checked retirement in runtime/src/dsound_adapters.c + header and
checked binding close in platform/host/game_audio_binding.c + header. Preserve
binding and pending arena mappings on incomplete cleanup. No production edits
made by this read-only review lane.
Why: new real-component integration fixture reproduces fixed-page unmap failure:
close clears binding, page remains mapped, public retry makes zero further
unmap attempts, same-arena reinit refuses. GCC/Clang/ASan+UBSan agree. Actual
worker rollback INCOMPLETE and media FAILED/resource PENDING retain composed
owner/dependencies. See docs/fleet/W45_RUNTIME_REVIEW.md and frozen run
build/w45-runtime_review/freeze-lyrzm2p2/. Proposed fix/acceptance included.
Blocking: no (review deliverables complete; audio retry remains a production gap).
