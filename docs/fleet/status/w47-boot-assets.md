# w47-boot-assets

STATUS: done; one bounded180s boot, stopped after concrete main-menu deliverable.
Sole boot lane this wave; no further runs active or planned.

Verified: unchanged recovered probe + real install gives800x600 v1.14b menu,
3929 GDI presents,360194234 imports,unresolved0; rc4 timeout in idle input loop.
Previous exit explained by required archive-open failures and initializer path.
Original190 files,12 asset sources,13 installed files unchanged;68 probe inputs
match original report;708-file recovery seal passes. Extra logical storage<2GiB.
No canonical promotion; no Single Player/world/save claim.

READY TO COMMIT:
- docs/fleet/W47_BOOT_ASSETS.md
- docs/fleet/status/w47-boot-assets.md
- docs/fleet/outbox/w47-boot-assets.md

Re-run focused read-only checks:
`python3 -B build/w47-boot-assets/verify.py`
`python3 -B build/w45-archive-recovery/verify.py --require-ready`

Private evidence/recipe/capture: build/w47-boot-assets/ (never stage game pixels,
MPQs, raw analysis or probe outputs). Recipe is one-shot and not a verification
command; do not rerun it against run1. Exact next stop:180s timeout awaiting input;
next task is bounded Single Player interaction in fresh sandbox.
