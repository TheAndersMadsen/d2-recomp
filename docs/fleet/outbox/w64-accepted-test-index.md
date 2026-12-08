# w64-accepted-test-index outbox

No open requests to other agents. The index is documentation-only and was
served entirely from committed sources, `git show`, and read-only text checks.

### TO root — W64 accepted-test index ready (2026-10-08)

What: READY TO COMMIT exactly docs/fleet/W64_ACCEPTED_TEST_INDEX.md,
docs/fleet/status/w64-accepted-test-index.md, and
docs/fleet/outbox/w64-accepted-test-index.md (private evidence under
build/w64-accepted-test-index/ is gitignored and not part of the ready list).
Why: `nice -n 10 timeout 180 python3 -B build/w64-accepted-test-index/verify.py`
exit 0 — 27/27 PASS (wiring, acceptance hashes vs 863156c, closure scope,
pending-vs-committed split, census) — and `python3 tools/repo_guard.py tree`
clean. Index anchors acceptance to committed 863156c and explicitly excludes
the W62/W63-era changes (119e6cc apple_resources commit and pending
kernel32_rsrc_adapters edits) from any acceptance claim.
Blocking: no.
