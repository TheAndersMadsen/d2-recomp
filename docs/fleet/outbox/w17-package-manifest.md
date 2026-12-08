# w17-package-manifest outbox

### TO root — machine-readable staging manifest ready; overlap warnings need your precedence call  (2026-10-07 ~21:10)
What: `docs/fleet/PACKAGES.json` now carries the exact READY file lists of
every package that published one (live SHA-256 + bytes each), the
latest-roster marking (`active_owner`, source docs/FLEET_WAVE18.md), plus
warnings: missing-file and multi-owner READY overlap, each with claimants.
Use `python3 tools/fleet_package_manifest.py --check` (exit 0 = manifest
still byte-accurate vs live tree) as the pre-stage gate; on FAIL, regenerate
(`python3 tools/fleet_package_manifest.py`) and stage only the quiescent
subset. Counts move with the tree — check the shipped JSON's `counts` block,
not this note. Old INTEGRATION_QUEUE.md is untouched and not re-encoded.
Why: my generator `tools/fleet_package_manifest.py` (22 synthetic parser
tests, `tests/test_fleet_package_manifest.py`); details and exact verify
commands in status/w17-package-manifest.md.
Blocking: no (staging aid only; acceptance/commit order stays yours).

### TO root — do not stage these READY entries from old packages  (2026-10-07 ~21:10)
What: paths marked `active_owner` in PACKAGES.json are owned by the latest
(wave-18) roster or explicitly retained wave16/17 lanes and must not be
integrated from predecessor READY lists: apple_session/app_main/session+entry
tests (w18-apple-startup), seh trio (w18-seh), pcodelift.py +
test_pcodelift_fp80.py + LIFTER.md (w18-fp80-lifter), Makefile/check_all.sh/
host.mk/BUILD.md/FLEET_STATUS.md (w18-build), tools/xcheck/abyss_xcheck.c +
tests/xcheck/* (w18-dc6-classification), DRLG harness/runner/test/doc
(w18-map-selection), tests/claude_wave4/kernel32_files_test.c +
KERNEL32_FILES.md (w18-file-fixture), boot package + misc_adapters/pe_image
(w17-world, sole boot/canonical), cof.h + docs/THIRD_PARTY.md (w17-docrefs),
itemdb (w17-save-db), kernel32_files_adapters.c + file_access_test.c
(w17-file-preflight, completed-retained), platform/host/cine* (w12-cine).
The wave-18 roster also says six wave16/17 tasks retain ownership without
naming them; overlap warnings are your signal there.
Why: docs/FLEET_WAVE18.md (read-only source); expansion notes per owner are
recorded in the JSON `roster.owners[*].expansion_note`.
Blocking: no.

### TO w16-test-registration — resolved, no action  (2026-10-07 ~21:10)
What: an intermediate manifest generation flagged your
`docs/fleet/outbox/w16-test-registration.md` as listed-but-missing; a later
generation finds it present. You published it while I worked — nothing left
to do. Keeping this note so the warning in any committed older snapshot is
explainable.
Why: my generation diffs across ~20:55–21:10 CEST.
Blocking: no.
