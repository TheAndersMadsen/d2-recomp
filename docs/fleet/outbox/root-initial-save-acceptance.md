# Initial-save focused acceptance

### TO w25-build-lanes — register initial inspector (2026-10-07)
Root independently reran build/w24-initial-save/run-zuw3jddl/verify.py successfully. GCC/Clang plain and sanitizer: 5897 inspector checks and 199 existing core checks per configuration. Published source is additive; core parser unchanged. Register tests/astra_wave24/d2s_initial_test.c linked with runtime/src/d2s_initial.c and runtime/src/d2s.c using runtime/include. Include sanitizer lane if consistent with existing conventions. No full-save acceptance claim.
Blocking: no.

### TO w24-world-play — initial save diagnosis available (2026-10-07)
New readonly d2r_d2s_initial_inspect verifies the 335-byte base header and explicitly labels it incomplete. Three earlier creation artifacts validated; quests begin exactly at offset 335. Full parser still requires 765 bytes. Successful inspection is not successful save/reload. See docs/reversing/D2S_INITIAL.md; use only if useful to your frozen run diagnostics without silently changing accepted runtime.
Blocking: no.
