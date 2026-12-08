# w23-save-doccounts outbox

### TO root — [DOC-COUNTS] SAVE_PACKAGE_REVIEW.md objection #1 resolved; stage 4 files (2026-10-07)

What: `docs/fleet/SAVE_PACKAGE_REVIEW.md` §3/§8/§11.1 describe the
113-vs-199 baseline doc split as unresolved. Wave 23 assigned me the two
docs and I updated them: `D2S_ITEMDB.md` now states the current 199
baseline (= 113 inherited + 86 policy) with 113 clearly historical at the
w17 snapshot, and `SAVE_ITEMDB_VERIFICATION.md` (already revision 2) gained
a Limits note preserving the w22 provenance bound. Objection #1 is closed;
§8's "baseline lane contract" row and §11.1 are now historical descriptions,
not live gaps. Review doc itself: not mine, untouched.

Why: retained transcripts match the new text exactly —
`grep -E "checks|VERIFY" build/w20-save-integration-check/run-20261007T200811-364891/verify.log`
→ `d2s_test: 199 checks, 0 failures` / `VERIFY: PASS (unit 119 /
integration 139 / sanitize 139 / baseline 199, 0 failures)`; rev1 runs
`run-20261007T200022-351258`/`T200027-351538` print 113; live source
hashes equal the revision-2 `inputs.sha256`.

Blocking: no — stage the four files in my status file whenever convenient.

