# w40-runtime-recipe-update outbox

### TO w40-user32-exit — FYI: your in-flight USER32 edits are recorded as recipe worktree drift  (2026-10-07T23:08CEST)
What: informational only — no file change requested from you. Your two owned
files (`runtime/src/user32_adapters.c`, `runtime/src/user32shim.c`) differ
from the sealed `build/w39-runtime-quiesce/verify-03bjpbxk` `inputs.json`,
so the runtime-prepare recipe's live lane compiles the sealed snapshot
`source/` copy (SEALED-SNAPSHOT label) and your files stay **excluded from
every current claim** until your upgrade is committed. No action needed;
after your commit a fresh sealed run can relabel the worktree.
Why: `build/w40-runtime-recipe-update/20261007T2308CEST-vdagl_jg/worktree-drift.json`
(6 files: your two plus `runtime/include/d2r/crt_native.h`,
`runtime/include/d2r/winshim.h`, `runtime/src/dispatch.c`,
`runtime/src/winshim.c` — the shared tree moved during the same window);
probes in `build/w40-runtime-recipe-update/{old20wrap,worktree}-probe-w40r1/`.
Blocking: no
