# status — w47-header-check

Task: verify the changed public headers d2pal, dt1, dsound_adapters,
game_audio_binding standalone (C11/C++17, gcc+clang, g++/clang++) and link
the C++17 callers against real implementation objects; focused tests only,
production read-only.

State: DONE (bounded deliverable complete, two green runs, no drift).

Last verified results (commands + key output):

    $ python3 tests/glm_wave47/public_header_test.py
    d2pal                PASS  externC=True  C11/gcc=PASS C11/clang=PASS C++17/g++=PASS C++17/clang++=PASS C++ link/g++=PASS(run) C++ link/clang++=PASS(run)
    dt1                  PASS  externC=True  (same 6 checks PASS)
    dsound_adapters      PASS  externC=True  (same 6 checks PASS)
    game_audio_binding   PASS  externC=True  (same 6 checks PASS)
    frozen source drift: none
    overall: PASS

24/24 checks PASS, two runs (run-1791445146-399684-s1tdhq0h,
run-1791445172-400013-vctsc3dh under build/w47-header-check/). No compile or
API-compat gap found. excel_compile.h watched (not in this include graph):
frozen 8c17f67db6f41088…, no drift; no green claimed for it. Cross-check for
w47-audio-registration: my frozen dsound_adapters.h/game_audio_binding.h
hashes MATCH their newest frozen inputs.json
(build/w47-audio-registration/run-1791445300966802074/), so this green
covers exactly the audio-closure bytes their lane froze. Verdicts apply
to the frozen hashes in docs/fleet/W47_HEADER_CHECK.md — d2pal.h/dt1.h are
dirty-tree files, re-run before quoting if they change again.

READY TO COMMIT:
- tests/glm_wave47/public_header_test.py  (new)
- docs/fleet/W47_HEADER_CHECK.md          (new)
Verify command for the orchestrator:
    python3 tests/glm_wave47/public_header_test.py   # exit 0, overall: PASS
Own build evidence (not for commit): build/w47-header-check/run-*/

