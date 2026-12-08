### TO root — precedence ready; optional caller adoption (2026-10-08)
What: additive d2r_user32_text_tables and *_key_tables APIs in owned
user32_text_adapters.c/h. Named patch > expansion > base; #N base only;
borrowed immutable lifetimes per synchronous call. Old API/context unchanged.
Why: GCC and Clang ASan+UBSan each PASS 144 queries / 8 presence combinations;
unchanged W50 --real each PASS 53 queries / 8 tables (35 real / 6).
Evidence: docs/fleet/W51_TBL_PRECEDENCE.md and
build/w51-tbl-precedence/run-0_uvpjaf/manifest.json.
Blocking: no. Caller/language-loader owner may opt into new pair with opened
handles. No production activation, cross-owner edit, boot or aggregate build.
