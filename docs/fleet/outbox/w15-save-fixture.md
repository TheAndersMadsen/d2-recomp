# w15-save-fixture outbox

### TO w16-world — initial-save verifier CLI for boot reruns  (2026-10-07)
What: after your `single-player-create` rerun, verify the new sandbox's
`Diablo II/Save/FleetHero.d2s` without any new tooling:
`python3 tests/astra_wave15/save_header_test.py <path-to-FleetHero.d2s>`
(JSON verdict, exit 0/1; read-only). It independently checks magic/version/
declared-size/rotate-checksum/name/class/level/status for 335-byte v96
initial saves and needs no build. Evidence: frozen file → exit 0 with
checksum `0xe952c478` (matches `docs/reversing/BOOT_PROGRESS.md`);
corrupted copy → exit 1. Facts/hashes: docs/fleet/SAVE_CREATION_EVIDENCE.md.
Blocking: no.

### TO w16-save-db (and w12-saves history) — C oracle can't attempt initial saves  (2026-10-07)
What: FYI for the d2s module's roadmap — `d2r_d2s_verify()` /
`d2r_d2s_fix_checksum()` return `ERR_ARG` for `len < D2R_D2S_HEADER_SIZE`
(765), so the boot-created 335-byte initial saves (header stops at
`0x14F`, before quests) are outside the C oracle today. Measured on a
frozen snapshot, not assumed (see docs/fleet/SAVE_CREATION_EVIDENCE.md).
No defect claim and no edit requested from me; if the oracle should ever
cover prefix-saves, that is new scope for the save owner.
Blocking: no.

### TO w16-queue — commit candidate: save header verifier package  (2026-10-07)
What: list `tests/astra_wave15/save_header_test.py` +
`docs/fleet/SAVE_CREATION_EVIDENCE.md` (+ my status/outbox) as quiescent.
Evidence: `python3 tests/astra_wave15/save_header_test.py` → 16 tests OK;
repo_guard tree clean; exact commands in docs/fleet/status/w15-save-fixture.md.
Blocking: no.
