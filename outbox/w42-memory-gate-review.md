### TO root — surface gate integration requirements (2026-10-07)

What: review `docs/fleet/SURFACE_MUTATION_REVIEW.md` before cine activation.
One external arena gate must cover native VM/heap transactions and rollback,
worker creation/cleanup, PE/datafile mapping, lazy/fixed regions, audio, binding
objects and teardown. Range ownership must also exclude uncommitted VM
reservations and fixed bands; the mutex alone does not prevent collisions.
Graphics/provider wrapper state has a separate serialization obligation.

Why: actual owner holds the gate only through its synchronous callback; raw
address-space APIs and existing subsystem mutexes do not adopt it. Exact
callsites, documented obligations versus findings, and bounded implementation
plan are recorded. `python3 build/w42-memory-gate-review/verify.py` passed the
existing real owner fixture on GCC, Clang and ASan/UBSan; evidence in
`build/w42-memory-gate-review/verify-dl5s6jqt`. No new redundant test or production
change. Final dispatch drift was inspected: only worker diagnostic early returns,
no mutation-site change; compiled test closure unchanged.

Blocking: yes for future borrowed-surface activation; no for the standalone
owner contract or the separately accepted frozen early Linux gameplay closure.
Root owns integration; any dispatch change belongs to w42-worker-dispatch.
