# w45-archive-recovery — terminal handoff

STATUS: done — fresh private1.14b archive, static/index/link validation and strict
source-only preflight pass. Zero guest boots;1.14d untouched; no shared writes.
Archive SHA256 527cdcff8e48c0b418caecffaded0c0280448ea655c04dcc8771d46a1dd2559c (not historical acceptance).
Evidence: build/w45-archive-recovery/rebuild-114b-4y319t59;708 sealed files, ~660MiB below2GiB cap.
79/79 historical source-hash matches;78 members;13702 indexed lifted symbols;
target0068c9fa present;83 frozen dependency paths;322/334 imports bound.
8 original shared runtime/header files drifted; frozen snapshot remained stable.
Default runner required four explicit runtime extras. First failure log retained;
first scratch report overwritten by retry, documented in main report.

READY TO COMMIT (documentation only):
- docs/fleet/W45_ARCHIVE_RECOVERY.md
- docs/fleet/status/w45-archive-recovery.md
- docs/fleet/outbox/w45-archive-recovery.md

VERIFY:
`python3 -B build/w45-archive-recovery/verify.py --require-ready`
PASS708 sealed files;79/79 sources;78 members;13702 symbols;target0068c9fa;
whole-archive link;preflight rc0;strict pass;0 boots.
`python3 tools/repo_guard.py tree` => clean,0 violations.
`bash -n build/w45-archive-recovery/successor.sh` => rc0.
No global aggregate: reserved for w45-build_audit.

NEXT (not executed): `bash build/w45-archive-recovery/successor.sh`.
Uses sealed snapshot, unique output and180s entry bound, four runtime extras.
