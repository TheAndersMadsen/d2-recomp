# w32-registry-portable — outbox

No open requests. Nothing blocking.

Note for the orchestrator (no file changes requested): the portable recipe
depends on `tests/astra_wave26/test_registry_roundtrip.py` landing in git
(it is still untracked, pending w26-registry-reload's READY TO COMMIT).
Until then `tests/astra_wave32/test_registry_verifier_portability.py` copies
that pending test into the staged fresh-checkout tree and records the
deviation in `STAGING-NOTES.txt`; after the commit the staged tree is
exactly `git ls-files` and the note path disappears.
