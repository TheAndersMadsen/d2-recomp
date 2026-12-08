# outbox — glm2-localdiscard (wave 44)

FILES:
- runtime/src/kernel32_rsrc_adapters.c (d2r_LocalDiscard body +
  a_LocalDiscard marshaller + 17th table row "LocalDiscard", 1 arg)
- runtime/include/d2r/kernel32_rsrc_adapters.h (d2r_LocalDiscard in
  the Local family; LMEM_DISCARDED flag documented)
- tests/glm_wave2/kernel32_rsrc_adapters_test.c (test_local_discard:
  fixed/locked rejection, discard lifecycle, idempotent re-discard,
  born-discarded, error paths; dispatch marshaling cases)
- runtime/src/kernel32_rsrc_adapters_test.c (UNCHANGED one-line shim)
- docs/fleet/RSRC_LOCALALLOC.md (appended LOCALDISCARD section,
  REMAINS updated)
- docs/fleet/status/glm2-localdiscard.md (NEW)
- docs/fleet/outbox/glm2-localdiscard.md (this file)

VERIFY (all run 2026-10-08, output pasted in the lane report):
- gcc/clang -std=c11 -O0 -Wall -Wextra -Werror direct build+run:
  `kernel32_rsrc_adapters: 5745 checks, 0 failed` (both compilers)
- ASan+UBSan (detect_leaks=1, fno-sanitize-recover=all), both
  compilers: `5745 checks, 0 failed`
- make runtime: 53 PASS lines, 0 FAIL lines; tail shows
  `PASS runtime/kernel32_rsrc_adapters` with
  `kernel32_rsrc_adapters: 5745 checks, 0 failed`
- python3 tools/repo_guard.py tree: `repo_guard: clean — no Blizzard
  binaries/assets tracked (0 violations)`

STATUS: done. MSDN cross-check: the LocalDiscard page (winbase.h,
classic Win32 Programmer's Reference — the modern learn.microsoft.com
page 404s) states the lock count must be zero, failure returns NULL,
"a process attempts to discard a fixed or locked object, the function
fails", and the handle remains valid after discard; the landed
semantics match exactly (movable+unlocked -> same handle + DISCARDED
state; fixed/locked -> NULL + 87 untouched; invalid -> NULL + 6).

PROPOSALS (files this lane does not own):
1. metadata/win32-import-contracts.json: add LocalDiscard to the
   beyond-census rows from the rsrc lane (1 arg, 4 B stack) so the
   contract-gated dispatcher stops trapping the thunk.
2. winshim.h alias block + kernel32_w_adapters.c k_gaps prune:
   unchanged from RSRC_LOCALALLOC.md proposals 1-2 (LocalDiscard is
   not in k_gaps; the prune list stays FindResourceA, LoadResource,
   LockResource, SizeofResource, FreeResource, LocalAlloc, LocalFree).
3. game_runtime boot wiring: unchanged (RSRC_LOCALALLOC.md proposal 3).

NEXT: catalogue rows (proposal 1) are the only thing between the 17
registered adapters and guest-callability; LocalDiscard rides along
with the Local row batch the rsrc lane already requested.
