# status — glm2-rsrc-localalloc-relaunch (wave 44)

Lane: KERNEL32 resource + local-memory adapter module. Fresh relaunch
after the first instance vanished pre-output; the upgrade was to reuse
the landed lng.c .rsrc walker semantics.

State: LANDED (2026-10-08).

Delivered:
- runtime/src/kernel32_rsrc_adapters.c — d2r_rsrc_* walker (lng.c-
  derived, attributed; find-any-lang + case-folded ANSI name match +
  name enumeration deltas), d2r_Local* family over the process heap
  (fixed identity handles, movable table handles with lock counts and
  LMEM_MODIFY conversion), FindResourceA/W + LoadResource + LockResource
  + SizeofResource + FreeResource + EnumResourceNamesA/W adapters, 14-row
  registration table, d2r_rsrc_set_module/d2r_rsrc_reset.
- runtime/include/d2r/kernel32_rsrc_adapters.h — API + LMEM/ERROR/
  handle-base constants.
- tests/glm_wave2/kernel32_rsrc_adapters_test.c — canonical test;
  runtime/src/kernel32_rsrc_adapters_test.c is a one-line #include shim
  so the make-runtime wildcard builds it (lng-lane-documented
  constraint; no Makefile edit).
- docs/fleet/RSRC_LOCALALLOC.md (80 lines) — API, attribution, test
  matrix, proposals incl. exact winshim.h alias diff.

Verify (2026-10-08):
- gcc and clang -std=c11 -O0 -Wall -Wextra -Werror direct builds:
  3735 checks, 0 failed each.
- ASan+UBSan (detect_leaks, halt_on_error): 3735 checks, 0 failed.
- make runtime: 31/31 PASS incl. PASS runtime/kernel32_rsrc_adapters.
- make poc: PASS; make test: OK (24 tests).
- python3 tools/repo_guard.py tree: clean (0 violations).

Notes:
- lng.c untouched (read-only respected); shared semantics pinned by an
  in-test d2r_lng_open cross-check of the same fixture.
- LMEM flag fidelity: Win32 LMEM_VALID_FLAGS 0x0F72 excludes
  LMEM_MOVEABLE (0x0004); alloc validation mask is 0x0F76, ReAlloc adds
  LMEM_MODIFY (0x0080) — documented in RSRC_LOCALALLOC.md.
- kernel32_w_adapters.c k_gaps rows for this lane's imports are now
  covered; updating that table is a PROPOSAL to the w-lane owner.
