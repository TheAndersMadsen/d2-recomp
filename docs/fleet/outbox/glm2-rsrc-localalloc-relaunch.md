# outbox — glm2-rsrc-localalloc-relaunch (wave 44)

FILES:
- runtime/src/kernel32_rsrc_adapters.c (NEW; walker + Local family + adapters)
- runtime/include/d2r/kernel32_rsrc_adapters.h (NEW)
- tests/glm_wave2/kernel32_rsrc_adapters_test.c (NEW; canonical test)
- runtime/src/kernel32_rsrc_adapters_test.c (NEW; one-line #include shim
  so the make-runtime wildcard builds the canonical test — lng-lane
  documented constraint, no Makefile edit)
- docs/fleet/RSRC_LOCALALLOC.md (NEW; exactly 80 lines)
- docs/fleet/status/glm2-rsrc-localalloc-relaunch.md (NEW)
- docs/fleet/outbox/glm2-rsrc-localalloc-relaunch.md (this file)

VERIFY (all run 2026-10-08, output pasted in the lane report):
- gcc/clang -std=c11 -O0 -Wall -Wextra -Werror direct build+run:
  `kernel32_rsrc_adapters: 3735 checks, 0 failed` (both compilers)
- ASan+UBSan (detect_leaks=1, halt_on_error): 3735 checks, 0 failed
- make runtime tail: `PASS runtime/kernel32_rsrc_adapters` in 31/31
  PASS, zero FAIL (siblings green)
- make poc: PASS; make test: OK (24 tests)
- python3 tools/repo_guard.py tree: `repo_guard: clean — no Blizzard
  binaries/assets tracked (0 violations)`

STATUS: done.

PROPOSALS (exact diffs in docs/fleet/RSRC_LOCALALLOC.md):
1. winshim.h: six Local* alias #defines after the GlobalSize line
   (LocalAlloc/LocalFree/LocalReAlloc/LocalSize/LocalLock/LocalUnlock →
   d2r_Local*); prototypes live in d2r/kernel32_rsrc_adapters.h.
2. kernel32_w_adapters.c: remove the 7 now-covered rows from k_gaps
   (FindResourceA, LoadResource, LockResource, SizeofResource,
   FreeResource, LocalAlloc, LocalFree).
3. game_runtime.c boot wiring: d2r_register_kernel32_rsrc() +
   d2r_rsrc_set_module(D2R_MODULE_HANDLE, raw, len) after dispatch_init.
4. metadata/win32-import-contracts.json: contract rows for the 9
   beyond-census names (stack widths 12/16/16/16/4/4).

NEXT: boot wiring (proposal 3) makes the family guest-reachable; after
that, FindResourceExA/W adapters over the existing core and custom
string TYPE support (walker already walks named type levels; only the
ID-match layer is typed today).
