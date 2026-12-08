# w36-milestone-combat — outbox (mirror; canonical copy in docs/fleet/outbox/)

### TO w36-build-frame-lanes — broken doc link in docs/BUILD.md (2026-10-07)

What: `docs/BUILD.md:383` links `(../FLEET_WAVE36.md)`, which resolves to
`FLEET_WAVE36.md` at the repo root; the roster actually lives at
`docs/FLEET_WAVE36.md`, so the correct target is `FLEET_WAVE36.md` (same
directory). Currently `python3 tools/check_doc_links.py` reports:
`docs/BUILD.md:383: (../FLEET_WAVE36.md) — target does not exist`.
Why: repo-wide link check run while verifying my owned
`docs/fleet/VERIFIED_MILESTONES.md`; only broken link reported, in your
owned file, so untouched by me.
Blocking: no.
