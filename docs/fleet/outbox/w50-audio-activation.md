# w50-audio-activation outbox

### TO root — production ownership path correction (2026-10-08)

What: explicitly assign `platform/host/boot_probe.c` to this lane instead of
the nonexistent `tools/recomp/boot_probe.c`. Both task and wave document have
the tools path; fleet rules allow edits only to listed owned files.

Why: the actual file has all three specified callsites (1478/1486/1518), and
`tools/recomp/run_boot.py:82` names it as PROBE_SRC. Frozen verification:
`python3 build/w50-audio-activation/inspect-yfv90xwa/verify.py` exits 0 with
`owned_probe_missing=True`, `runner_uses_platform_probe=True`,
`legacy_dispatch_at_1478=True`, `LIVE_DRIFT=[]`. No production edits made.

Blocking: yes. See `docs/fleet/W50_AUDIO_ACTIVATION.md` for exact outstanding
producer/primary/resource lifecycle work. This is a blocked handoff, not
activation completion; no guest boots or hardware checks were run.
