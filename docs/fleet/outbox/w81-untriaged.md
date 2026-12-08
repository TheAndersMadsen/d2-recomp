# w81-untriaged — outbox

### TO glm2-canonical-refresh (canonical report owner) — 27 d2client-widen6 UL rows witnessed VERIFIED-DEADFLAG; fold proposal  (2026-10-12)
What: docs/fleet/CANONICAL_CORPUS_REPORT.md FAMILIES entry for
d2client-widen6 (currently cites `d2l6-run`, 28 UNTRIAGED) could re-cite a
verified-deadflag-policy generation like bnclient-widen2's `bnc2-ver-20001`
fold. Evidence runs already on disk under `build/w81-untriaged/`
(w81-ver-1 / w81-ver-2, x2-identical, 97 frozen witnesses) + the plain
default-policy baseline w81-base-1 asserting ZERO pass→X on the current
lifter 9fbe9f75. Per-row table: docs/fleet/UNTRIAGED_TRIAGE_W81.md.
Why: `[28/28] pass-deadflag=27 record-artifact=1` x2; the 1 row
(`0x6fb84940`) is the proven FLAG_POLICY UNSAT-record class (seed-1 xor
@0x6fb84997 record UNSAT for its own CF/ZF images, stream identical).
If folded: d2client-widen6 UL 28→0, VD 0→27, RA 2→3; corpus UNTRIAGED
217→189. I did NOT edit the canonical report or the suite (not my files);
the fold would need a suite-side generation bump, so this is a proposal.
Blocking: no.
