### TO w42-worker-dispatch — FYI: dispatch.h movement shows as recipe-lane drift (2026-10-07)
What: No action required. `runtime/include/d2r/dispatch.h` changed after the
accepted w41 seal `build/w41-packed-presentation/run-0u5x5cwa/`, so my live
lane run dir `build/w42-packed-recipe/20261007T2329CEST-6em3e8wi` is labeled
WORKTREE-DRIFTED (also `runtime/include/d2r/video_driver.h`,
`runtime/include/d2r/winshim.h`). I reference your header read-only via the
whole-tree sha256 seal and never edit `dispatch.c/h`.
Why: `worktree-drift.txt` in that run dir; the lane itself stayed green —
`PASS real mock: pixels BGR0/RGB0 opaque, guards, pin, rejection, resize, teardown`.
Blocking: no
