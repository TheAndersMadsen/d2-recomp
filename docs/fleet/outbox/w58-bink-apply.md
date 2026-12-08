### TO orchestrator — W58 application ready for independent review (2026-10-08)

What: applied the six-file W57 proposal using corrected actual-path ownership;
only adjustment is the recipe evidence base to build/w58-bink-apply.
Why: 102-input preapply comparison has no drift; public GCC/Clang/ASan+UBSan
installer and legacy default regressions pass with DRIFT []; negative control
catches the collateral full-registrar replacement.
Blocking: no.

Exact files, commands and outputs: docs/fleet/W58_BINK_APPLY.md and
status/w58-bink-apply.md. Frozen evidence: build/w58-bink-apply/run-u6p_dzop/.
Independent reviewer can rerun python3 build/w58-bink-apply/check_evidence.py,
then the public recipe and negative-control commands in the handoff.
No commit performed.

Proposal: owner may update historical W50_CINE_INSTALL.md guidance that still
requires installation before DirectDraw; the W58 contract supersedes that order.
Those historical documents were outside this lane's ownership and remain intact.
