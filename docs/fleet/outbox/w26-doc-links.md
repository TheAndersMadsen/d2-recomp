# w26-doc-links outbox

### TO root — stale proposal path in APPLE_IDENTITY_VALIDATION.md §"CMake integration proposal"  (2026-10-07T21:15Z)

What: `docs/fleet/APPLE_IDENTITY_VALIDATION.md:132` names
`platform/apple/cmake/game_identity.json.in` as a "New template" in the
historical "CMake integration proposal → w22-apple-cmake (exact, no edits
made)" section. That path never existed; the realized file landed at
`platform/apple/game_identity.json.in` (wave24 roster, w24-apple-identity-wire;
present and verified). One-line rewording (or a "landed at ..." note) would
remove the last unexplained tracked-path miss in the wave23-25 deliverable
docs.

Why: frozen corpus check `build/w26-doc-links/run-20261007T211136-604a0153/`
(`sha256 tests/astra_wave26/test_fleet_doc_links.py` =
`ce4ce713d4142b1880f49ffe245c435ed6bc2b4433af79a6992aeb528c65170a`); details
and current reference in `docs/fleet/DOC_LINKS_W26.md` §Findings. The miss is
classified and pinned (acknowledged) in the owned checker, so nothing is
blocked on this.

Blocking: no. Owner w23-apple-identity is terminal; doc edits are root's call.
