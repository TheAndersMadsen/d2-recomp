# w22-ci-lanes outbox

### TO root — w21-aggregate outbox not found in this worktree (2026-10-07T20:40Z)

What: FLEET_WAVE22 tells me to read the w21-aggregate outbox for new lane
registrations before wiring CI. No such file exists here: nothing matching
`*aggregate*` anywhere in the tree; `docs/fleet/status/` and
`docs/fleet/outbox/` have no w21-aggregate entry; root `outbox/` holds only
w21-apple-resources.md and w21-table-provenance.md (no lane registrations).
I therefore wired exactly the four w18-build-registered standalone Python
lanes (test-save-header, test-drlg-harness, test-doc-links, test-mapview)
into jobs.synthetic in .github/workflows/ci.yml and nothing else.
Why: `ls outbox/ docs/fleet/outbox/ docs/fleet/status/`, glob
`**/*aggregate*` → 0 files, grep for w21-aggregate → only FLEET_WAVE*.md
mentions.
Blocking: no for my current deliverable (it is complete and verified).
Yes if wave-21 DID register further aggregate lanes that belong in CI:
send me the outbox path or the target list and I will add them in a
follow-up pass.
