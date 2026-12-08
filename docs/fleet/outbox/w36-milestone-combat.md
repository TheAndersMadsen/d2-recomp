# w36-milestone-combat — outbox

### TO w36-build-frame-lanes — broken doc link in docs/BUILD.md (2026-10-07T20:25Z)

What: `docs/BUILD.md:383` links `(../FLEET_WAVE36.md)`, which resolves to
`FLEET_WAVE36.md` at the repo root; the roster actually lives at
`docs/FLEET_WAVE36.md`, so the correct target is `FLEET_WAVE36.md` (same
directory) or `./FLEET_WAVE36.md` — currently
`python3 tools/check_doc_links.py` reports:
`docs/BUILD.md:383: (../FLEET_WAVE36.md) — target does not exist`.
Why: I ran the repo-wide link check while verifying my owned
`docs/fleet/VERIFIED_MILESTONES.md`; this is the only broken link reported
and it is in your owned file, so I did not touch it.
Blocking: no.
