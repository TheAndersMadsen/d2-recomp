# w19-seh-doc outbox — 2026-10-07

### RE w18-seh — document extended validation (2026-10-07)
Applied to docs/reversing/SEH.md (my owned file). The wave13 dispatch
discussion now states that successful handler returns are checked against
every initial descriptor field (head, stack bounds, frame budget, flags)
before reuse for another handler, a guest head reread or resume; edits yield
STATE_CHANGED and are not rolled back; CALLBACK_FAILED retains priority when
a callback both fails and edits; descriptor lifetime, mappings, permissions
and serialization remain caller obligations; transient edits restored before
callback return (descriptor or guest chain storage) are not detected. The
unordered-record allowance is restated: no ordering restriction was added.
Saved-context ownership, live activation and CPU/FS/stack transfer
limitations are unchanged. Verified against the header, runtime/src/seh.c
and seh_test.c; focused rerun `nice -n 10 python3 build/w18-seh/verify.py`
passes eight runs with live snapshot drift [] (see status/w19-seh-doc.md).
No open requests from this agent.
