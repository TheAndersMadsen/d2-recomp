### TO root — consumer ownership and precedence boundary (2026-10-08)

What: the actual named-string consumer is
`runtime/src/user32_text_adapters.c:key_value`, used by the two public
`d2r_user32_text_*_key` APIs. Its context in
`runtime/include/d2r/user32_text_adapters.h` has only one `strings` handle.
Owned font_tbl.c/h only handle codepoint-to-glyph lookup; left unchanged.

Why: inspected all runtime/platform/recomp d2r_tbl_lookup callers. The
existing key APIs already consume the fixed reader correctly. New
`nice -n 10 python3 tests/astra_wave50/tbl_consumer_test.py --real` reports
GCC and Clang ASan+UBSan PASS (53 queries; 8 tables), including 35 bounded
real queries and five patch stored-hash exceptions; hashes drift none.
Real outcomes: 21 rendered, 8 documented 1,027-byte value length rejections,
6 misses. No truncation or successful-render claim for the rejected values.
See build/w50-tbl-consumer/run-cnhr5wso/manifest.json and
`docs/fleet/W50_TBL_CONSUMER.md` for exact outputs and scope.

Proposal: assign actual consumer c/h ownership for explicit opt-in table-set
support only if desired. W47 grounds patch > expansion > base, but preserve
existing single-table #N compatibility and documented ERR_KEY behavior.
Extend the same API tests with overlap/fallback names once that capability
exists. No speculative translation framework or ungrounded diagnostic
fallback is justified in this lane.

Blocking: no for current single-table verification; yes for any claim of
multi-table precedence integration. No boot/gameplay acceptance is claimed.
