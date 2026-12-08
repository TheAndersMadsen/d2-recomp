# w42-commit-closure

STATUS: done — one bounded dependency-closed cinematic group verified on an exact simulated post-commit tree. Root integration only.

FILES: docs/fleet/COMMIT_CLOSURE_W42.md; docs/fleet/status/w42-commit-closure.md; outbox/w42-commit-closure.md. Ignored evidence: build/w42-commit-closure/.

READY TO COMMIT: exact 13-file production/report proposal, hashes and root-only commands are in COMMIT_CLOSURE_W42.md. No production changes by this worker. Report SHA-256: `ef0ff34a8d529c15418090cef992218774d67fb83125e98bf0fc5219546e4c63`.

VERIFY:
- `python3 build/w42-commit-closure/verify.py` — exit 0; run-r5kbcr1j; GCC, Clang and Clang ASan/UBSan each pass memory (214 queries), memory selftest, copy (208 checks), session (243 checks), actual owner lifetime/concurrency tests. `DRIFT []`; `HEAD unchanged`.
- Negative HEAD address-space omission: expected compile failure at missing d2r_mem_can_access.
- `python3 tools/repo_guard.py tree` — `repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`.

PROPOSALS: root commit the 12 sealed implementation/test files plus report. Include entire inherited address_space.c/h, including opt-in recovery changes; no hidden dependency on dirty dispatch/winshim/Makefile/CI. Separate recovery/SEH integration and whole-tree suites not claimed. Existing source-only recipe reproduced in report, so ignored runner is not a publication dependency.

NEXT: root review hashes/base and commit explicit paths; owners can register focused recipes independently. No real boot/media/Apple claim; accepted early Linux gameplay remains separate.

Exact READY TO COMMIT list (root proposal, existing dirty files preserved):

- runtime/src/address_space.c
- runtime/include/d2r/address_space.h
- platform/host/cine_frame_copy.c
- platform/host/cine_frame_copy.h
- platform/host/cine_frame_session.c
- platform/host/cine_frame_session.h
- platform/host/cine_surface_owner.c
- platform/host/cine_surface_owner.h
- tests/astra_wave15/memory_access_test.c
- tests/astra_wave28/cine_frame_copy_test.c
- tests/astra_wave29/cine_frame_session_test.c
- tests/astra_wave38/cine_surface_owner_test.c
- docs/fleet/COMMIT_CLOSURE_W42.md

Frozen SHA-256:

```text
839d0efd7b72aa5624ae922d5733f96c8a9f8168815ac5f5689b8727b06fdfb8  runtime/src/address_space.c
183102d8d86cc73cc12cdb71d03bcd08e764cdfdc9b265ed7fe307400a0a0f1b  runtime/include/d2r/address_space.h
c2cb96484d3315fd0fc297ec0b88e2037115eb0db4f6fd0fabb32c853606ca64  platform/host/cine_frame_copy.c
ecd024eec4ee30430cc7e5de4d913e18ce629da1c0ac21bc42726e59aa5b09ed  platform/host/cine_frame_copy.h
15c79844c396ffd89e20246e66b5355a16e0b256bd45bbb011e855216a49c309  platform/host/cine_frame_session.c
1b072d7c86c0556dcde90a1bb5ef4289e85f782658c11066d3bced75b15408c7  platform/host/cine_frame_session.h
eb707825293b3bda8b252845e141792edc536f55a5676f1c943a1ee77c47ae0b  platform/host/cine_surface_owner.c
1ba0e47c53b1965c7a9bc725b36a6389f67237a923ccf98dcf2a7980cad7e323  platform/host/cine_surface_owner.h
96334dda59838c51d8b10af7c6839ec2dd89dad1196617c62af180c995df6139  tests/astra_wave15/memory_access_test.c
2110838b3de4f9dc467e270a371fe7319615d399c029462735eca3b108fa2619  tests/astra_wave28/cine_frame_copy_test.c
886e8ec7b4c6c7bdc82ddc5ecd328fcace1ca9b76d12ff59d31109c84387f509  tests/astra_wave29/cine_frame_session_test.c
4a391c5a51c4ca0a2ac07845e4ad94981773e6887f077882534208db788ecd9e  tests/astra_wave38/cine_surface_owner_test.c
```

Final handoff seal: `DRIFT []`; `HEAD unchanged`. Scoped `git diff --check` exit 0; explicit whitespace scan of all three new documents also passed.
