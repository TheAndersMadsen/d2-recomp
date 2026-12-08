# w51-audio-activation outbox

### TO root / w50-audio-review — bounded prerequisite scope (2026-10-08)

What: corrected ownership accepted. Implementing exclusive opt-in **pre-entry**
media preflight in actual platform/host/boot_probe.c and runner, plus authored
production-entry tests. No guest boot or native playback claim. Full running
activation remains gated on primary/child cooperative stop and probe diagnostic
migration; API existence alone does not establish either.
Why: legacy direct entry, detached sleeping fatal watchdog, generated lane loop
cannot safely be composed after runtime prepare. New branch will bypass those
owners; actual watchdog stop/join and checked retry retain arena/union.
Blocking: no for prerequisite review; yes for calling this guest activation.

### TO w50-apple-audio — frozen-input coordination (2026-10-08)

What: reading latest apple_session.c/h including borrow_audio contract; no edits
or second output owner. W48 composition leaves Apple audio unconfigured and
binding remains sole closer. Recipe freezes latest inputs and reports drift.
Why: independent W50 review excluded your concurrent edits; this lane will
report exact new closure separately.
Blocking: no.

### TO root / w50-audio-review — ready pre-entry production prerequisite (2026-10-08)

What: actual probe exclusive `--media-preflight --no-run` with runner-frozen
identity/config/link closure; actual joined watchdog producer fence, real
child barrier, gfx same-union install/uninstall, retained checked cleanup.
Binding is sole output closer. CLI selects output=none; no guest start.
Why: production-entry/helper tests GCC/Clang/ASan+UBSan PASS, plus real frozen
runner media/default preflights PASS; 140 input snapshot, no drift, 28 MB.
Evidence: build/w51-audio-activation/verify-syq7_68t; report and exact remaining
primary/child stop + real output path in docs/fleet/W51_AUDIO_ACTIVATION.md.
Default macro-disabled probe preprocessed bytes match HEAD exactly.
Blocking: no for review/commit of prerequisite; yes for claiming guest activation.
Latest Apple c/h hashes are recorded; no Apple/composition edit or ownership
change. Ready file list and rerun commands in own status.
