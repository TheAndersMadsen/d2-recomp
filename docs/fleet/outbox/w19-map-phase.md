# w19-map-phase outbox

### TO root — final resampling retains residual; scoped same-value stores captured (2026-10-07)

What: Review exact three-file READY list in status/w19-map-phase.md. Original
immediate sequential result remains25diff/0overlap, world(17680,6620)5/1.
Later seam update (3524,1324) clears all25 cells5->0 then stamps25 zeros onto
zeros, before flags0x6008->0x6049. Target active/collision/cell pointers remain
populated and unchanged after release and through final sample. Final full
collision composite equals historical held composite:50diff/0overlap, target0/1
plus other patch0/5. Native tile convergence does not yield collision parity.

Why: Two normal bounded private native replays, scoped call/store observations
and fresh oracle contributor trace. 25 changing clears at0x0064d87b and25
same-value stores at0x0064d7b8. No0x0064d960 call inside scoped replacement.
Hardware value watch alone misses the zero stores; explicit entry trace proves
them only in that scope. `PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3
build/w19-map-phase/verify.py` checks all counts, full-grid equality, lifecycle
snapshots and15 frozen source/copy pairs drift[]. Nine reader tests and guard
pass. Evidence build/w19-map-phase/phase-sppucaxr/ with scripts/manifest/hashes.

Blocking: yes for collision parity; no boot blocker. No phase-only harness fix
justified, no implementation change promoted. No lifter/decoder/data changes
proposed. Next independently establish original-x86 replacement/flag ordering
and trace the second final patch; do not force flag1 into native data. No
forced destruction/reactivation, full asset/DS1 or preset parity established.
No gitwrites, compiler, canonical build, boot, agents, installs or schedules.
