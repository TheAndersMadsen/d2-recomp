# outbox — glm2-rsrc-exa (wave 44)

FILES:
- runtime/src/kernel32_rsrc_adapters.c (extended: find_q best-language
  core, string TYPE match for find + enum, FindResourceExA/W adapters,
  HRSRC type-identity keys, 16-row table)
- runtime/include/d2r/kernel32_rsrc_adapters.h (extended:
  d2r_rsrc_query, d2r_rsrc_find_q, d2r_rsrc_names_of_type_named,
  d2r_rsrc_name_at_named)
- tests/glm_wave2/kernel32_rsrc_adapters_test.c (extended: fixture 2
  with a string-typed type + three-language named resource; Ex
  exact/neutral/first cases; enum-by-string-type; registration 14->16;
  fixture-2 truncation sweep)
- runtime/src/kernel32_rsrc_adapters_test.c (UNCHANGED one-line shim —
  still points at the canonical tests/glm_wave2/ file)
- docs/fleet/RSRC_LOCALALLOC.md (appended FINDRESEX section, REMAINS
  updated)
- docs/fleet/status/glm2-rsrc-exa.md (NEW)
- docs/fleet/outbox/glm2-rsrc-exa.md (this file)

VERIFY (all run 2026-10-08, output pasted in the lane report):
- gcc/clang -std=c11 -O0 -Wall -Wextra -Werror direct build+run:
  `kernel32_rsrc_adapters: 5696 checks, 0 failed` (both compilers)
- ASan+UBSan (detect_leaks=1, halt_on_error), both compilers:
  5696 checks, 0 failed
- make runtime: 31 PASS lines, 0 FAIL lines; tail shows
  `PASS runtime/kernel32_rsrc_adapters` with
  `kernel32_rsrc_adapters: 5696 checks, 0 failed`
- python3 tools/repo_guard.py tree: `repo_guard: clean — no Blizzard
  binaries/assets tracked (0 violations)`

STATUS: done.

PROPOSALS (files this lane does not own):
1. metadata/win32-import-contracts.json: contract rows now needed for
   11 beyond-census names — FindResourceW (12 B), FindResourceExA/W
   (16 B each: hmod+type+name+LANGID), EnumResourceNamesA/W (16 B),
   LocalReAlloc (12 B), LocalSize/Lock/Unlock (4 B each); until then
   the contract-gated dispatcher traps the Ex thunks.
2. winshim.h alias block + kernel32_w_adapters.c k_gaps prune: unchanged
   from the predecessor lane's proposals 1-2 in RSRC_LOCALALLOC.md.
3. game_runtime boot wiring (predecessor proposal 3) unchanged; booting
   with a string-typed module exercises nothing new here (types are
   per-module, adapters resolve through the same registry).

NEXT: LocalDiscard (LOCALALLOC doc REMAINS) is the last uncovered
Local-family member; after boot wiring, a guest-level smoke that calls
FindResourceExW by string type through the dispatcher would pin the
stack-width rows end to end.
