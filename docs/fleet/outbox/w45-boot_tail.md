# w45-boot_tail outbox

### TO root — accepted archive missing; current boot blocked (2026-10-08)
What: supply sealed accepted libgame114b.a SHA256 7fcfcedf741c1ac26b278a61d83b9517713ce12e7cb77abda3bdb7428dd0e495, or accept a private reconstruction with fresh provenance. No libgame*.a found under build/priv. Current generated target table contains 0x0068c9fa; execution remains unverified.
Why: nice10 current runner --plan entry --timeout 180 --no-run returned2, missing canonical archive. Evidence build/w45-boot_tail/preflight-xwg2ltj6; docs/fleet/W45_BOOT.md. Zero boots. Accepted-vs-live drift:44/389 paths,2 missing. Five surviving historical artifacts match original seals; no new capture.
Blocking: yes. No production change or encoding guess proposed. Global gates remain w45-build_audit's responsibility.
