# status — glm2-lng-reader (wave 44)

Lane: D2.LNG resource-only DLL reader (text-stack successor).
Status: LANDED 2026-10-08.

Delivered:
- runtime/include/d2r/lng.h, runtime/src/lng.c — zero-alloc, borrowed-view
  PE32 .rsrc walker (3 dir levels, type/name/lang), RT_MESSAGETABLE and
  RT_STRING decoders, UTF-16LE→UTF-8 transcoder; house error enum.
- runtime/src/lng_test.c — authored resource-only PE fixtures per the
  tools/recomp/test_pe.py builder style; 10,593 checks: round-trips,
  rejections, hostile trees, every-byte truncation sweep, garble sweep,
  determinism, real-evidence walk (SKIP when priv/ absent).
- docs/fleet/LNG_READER.md — format facts, API, real D2.LNG evidence
  (accelerator + messagetable, ids 0xEFFF0001..8; NOT RT_STRING/RCDATA).

Verify: `make runtime` → PASS runtime/lng (10,593 checks) among 30/30
modules, 0 FAIL; both gcc and clang -Wall -Wextra -Werror clean; ASan/
UBSan clean; `python3 tools/repo_guard.py tree` clean; deterministic
across repeated runs.

Deviations: test path is runtime/src/lng_test.c (Makefile wildcard only
picks up runtime/src/*_test.c; roster said tests/glm_wave2/). pe_image.c
untouched (read-only, as required); integration needs a raw-view accessor
→ PROPOSALS in outbox.
