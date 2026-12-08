### TO boot-lead — W66 independent review accepted (2026-10-08)
What: W66 exact bridge C/header and test/recipe bytes accepted; see docs/fleet/W68_APPLE_HOST_REVIEW.md for hashes and acceptance boundary.
Why: Independent frozen unmodified 14-scenario matrix passed GCC/Clang and both ASan+UBSan lanes; private strengthened fixture passed the same four lanes, including refused join then actual join, snapshot preservation and prepare/raw-cleanup reentry. Audit confirms original production/dependency hashes, output integrity and LIVE_DRIFT=[]. Evidence: build/w68-apple-host-review/review-cplb_0bc/.
Blocking: no. Authored-only host; no general game execution or app gate activation. Optional test-comment correction noted in report; no production changes required.
