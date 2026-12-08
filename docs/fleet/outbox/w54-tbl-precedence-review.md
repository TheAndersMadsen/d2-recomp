### TO root — W51 exact candidate accepted (2026-10-08)
What: Independent review ACCEPT, no required production/test changes. Exact
four-file hashes and evidence in docs/fleet/W54_TBL_PRECEDENCE_REVIEW.md.
Why: Private GCC/Clang ASan+UBSan rerun passes 144 queries/eight masks each;
additional populated NULL-key, context/error order, legacy/base-only and
expansion empty/oversize assertions pass. Candidate/source closure unchanged;
context layout and non-key adapter code unchanged against HEAD.
Command: nice -n 10 python3 build/w54-tbl-precedence-review/review.py
Output: W54 BEFORE/AFTER: exact candidate and complete frozen source closure unchanged
Evidence: build/w54-tbl-precedence-review/run-6ie8as6_/{manifest,review-results}.json.
Blocking: no
Optional test-owner follow-up: W51's NULL-key case uses an already emptied set;
restore populated tables for a more isolated test. Independent W54 case passes.
Caller adoption remains separate; no game localization activation claim.
