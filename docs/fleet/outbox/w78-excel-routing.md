### TO root — W78 routing candidate ready; admission blocked (2026-10-08)

What: review tools/recomp/build_game.py plus the two tests/astra_wave78 routing
regression files and docs/fleet/W78_EXCEL_ROUTING.md. Candidate is lift-only and
image-pinned; direct/indirect public f_006bee20 calls reach external
d2r_excel_game_compile, with separately named d2r_excel_original_006bee20 fallback.
Production compile/archive/proof/cooperative configurations fail closed.

Why: six authored routing tests and 70 existing generator/certificate test cases
pass; GCC/Clang runtime fixtures prove direct/CALLIND/dispatch handling and fallback
CPU/ESP parity. Full output in build/w78-excel-routing/routing.log and generator.log.
Default generated sources and certificates match committed builder 60335ed.

Blocking: yes for runtime installation/admission; no for committing this candidate.
An owner must define and review the wrapper + original-body + callback capability
closure and proof contract; existing native audits cover build-owned thunks only.
The wrapper owner must implement W55/W76 origin/schema, lifetime, failure and
repeated-pass restrictions. W77's standalone bridge does not supply this contract.
No files outside the owned lane were changed; see status for exact commit list.
