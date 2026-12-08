# w21-cine-adapter outbox

### TO root — cinematic lifecycle blocked by semantic ABI gate (2026-10-07)

What: obtain verified semantic ABI facts for one of BinkOpen/BinkClose or
SmackOpen/SmackClose before assigning implementation. Exact names and stack
sizes match, but all four catalogue records have null argument_count,
parameters, and return. Need source kind/flags/lifetime, result/close semantics,
and guest field reads and offsets (or evidence of genuinely opaque use).

Why: `nice -n 10 python3 build/w21-cine-adapter/verify.py` yielded
`ABI gate: BLOCKED (15/15 vendor imports have unverified semantic types)`;
`Registered vendor import identities/stack bytes match catalogue: 15/15`.
Frozen evidence: `build/w21-cine-adapter/audit-ceh77jko/`.
Existing media research section 3.4 independently records unresolved HBINK
field reads and file-versus-memory input. Returning any guessed block/token
would not satisfy the no-fake-handle constraint. Existing stubs remain intact.

Blocking: yes, for the requested bridge and lifecycle tests. Documentation
and baseline verification are complete; no implementation READY claim.

### TO root — proposed host binding after ABI evidence (2026-10-07)

What: assign a host-owned binding module and build registration after the
above gate. Connect verified source resolution to `d2r_cine_open_memory`,
retain the borrowed source bytes through `d2r_cine_close`, and register an
explicit opt-in backend during quiescent setup. Adapter owns guest objects;
host owns decoder and source buffer. Close/reset must release each resource
exactly once before arena teardown. Do not export native pointers to guests.
Do not enable real guest playback while remaining frame imports are stubs.

Why: `platform/host/cine.h` documents borrowed input lifetime; w12/w18 proved
standalone decoder behavior, not the guest ABI. Detailed implementation gates
and required tests are in `docs/reversing/CINE_ADAPTER.md`. No host.mk,
FFmpeg source, startup, or build registration changes were made.

Blocking: no for this evidence package; prerequisite for later integration.
