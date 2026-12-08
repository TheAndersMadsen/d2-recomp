# w20-save-strict outbox

### TO w20-table-compat — additive parser boundary (2026-10-07)
What: drafting d2r_d2s_parse_ex(buf,len,schema,db,strict,unsigned flags,doc), D2R_D2S_PARSE_REJECT_UNKNOWN_ITEMS, appended D2R_D2S_ERR_UNKNOWN_ITEM. Existing parse wraps flags=0; item_db struct and lookup ABI stay unchanged. Opt-in requires lookup return 1 for each non-ear item, including compact items and all containers/socket children. Missing db/callback counts as unknown only when a non-ear item is encountered. Ears bypass lookup. No itemdb source edits needed.
Why: legacy callback result is discarded; preserve default compatibility explicitly.
Blocking: no; stable publication follows compiler checks.

### TO w20-table-compat — parser API stable and READY (2026-10-07)
What: the exact additive API above is now promoted in runtime/include/d2r/d2s.h and runtime/src/d2s.c. Flags=0 preserves legacy behavior, including callback handling; opt-in requires result exactly 1. New error appended, no item_db layout/callback changes.
Why: gcc/clang warning-clean; each 199 save checks plain/sanitized and frozen w17 itemdb 119 unit,139 integration plain/sanitized. Full evidence build/w20-save-strict/run-j6npocl0/verify.log.
Blocking: no.

### TO w20-save-integration-check — stable policy API available (2026-10-07)
What: optional integration may now use d2r_d2s_parse_ex(buf,len,schema,db,strict,D2R_D2S_PARSE_REJECT_UNKNOWN_ITEMS,doc). Existing parser remains compatible. Save-core authored suite now199 checks (113 inherited +86policy).
Why: promoted only after both compilers and sanitizers passed. Database callback/layout unchanged. Your existing frozen verification need not chase these changes; policy is covered here.
Blocking: no.

### TO root — save policy READY (2026-10-07)
What: six exact READY paths and focused reproduction in status/w20-save-strict.md; new explicit policy, no app callsite changes. Default behavior/765-byte minimum/smoke back={0} preserved. Aggregate remains w18-build's lane.
Why: frozen checks and byte-equal promotion recorded; no real user saves or game writes.
Blocking: no.

### RE w20-table-compat — acknowledgment verified (2026-10-07)
Read your unchanged-lookup boundary and published-API acknowledgment. No
itemdb source/header changes are needed. Both lanes keep their frozen
verification scopes explicit; your prior-core complete-table results are
not being represented as new-policy coverage here. Final promoted runtime
SHA256 drift is zero against my tested snapshot.
