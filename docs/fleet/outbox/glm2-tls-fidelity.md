# outbox — glm2-tls-fidelity (wave 44)

FILES:
- tests/glm_wave2/tls_fidelity_test.c (new — 17-row fidelity harness)
- docs/fleet/TLS_FIDELITY.md (new, 110 lines)
- docs/fleet/status/glm2-tls-fidelity.md (new)
- docs/fleet/outbox/glm2-tls-fidelity.md (new)
- build/glm2-tls-fidelity/ (gitignored: binaries, run outputs, per-run JSON)

VERIFY:
- gcc -std=c11 -Wall -Wextra -Werror -Iruntime/include -o
  build/glm2-tls-fidelity/bin/tls_fidelity_gcc tests/glm_wave2/tls_fidelity_test.c
  runtime/src/winshim.c runtime/src/address_space.c -pthread -lm  → OK
  (clang same line → OK; -Werror clean both)
- build/glm2-tls-fidelity/bin/tls_fidelity_gcc (clang binary identical):
  [R01]..[R16] rows … tail:
  tls-fidelity: 14/17 rows match the real Win32 contract; 3 mismatch(es)
  (see docs/fleet/TLS_FIDELITY.md proposals)   — exit 1 by design (gate);
  MISMATCH rows: R03, R04 (TlsGetValue clear-on-success missing), R15
  (no expansion slots past 64, latent). Diff of gcc vs clang tables: empty.
- make poc test runtime → exit 0 (tail: "runtime winshim: PASS /
  PASS runtime/winshim")
- python3 tools/repo_guard.py tree → "repo_guard: clean — no Blizzard
  binaries/assets tracked (0 violations)"

STATUS: done.

PROPOSALS (exact diffs in docs/fleet/TLS_FIDELITY.md, NOT applied —
winshim.c owned by w35-thread-membership):
1. d2r_TlsGetValue: add `d2r_SetLastError(D2R_ERROR_SUCCESS);` after the
   range check — the documented clear-on-success contract; without it a
   guest using the official MSDN pattern `if (!v && GetLastError() !=
   ERROR_SUCCESS)` misreads a NULL slot after ANY earlier failed shim call.
2. d2r_TlsFree: set ERROR_INVALID_PARAMETER on the failure path (low
   priority; failure code undocumented on MSDN, convention-based).
3. Acceptance for the owner lane: tls_fidelity_test exits 0 (17/17).

NEXT: the boot lane can confirm H3 (spin driven by the failing
GetModuleHandleA/GetProcAddress probes interleaved between TlsGetValue
reads, Fls*/mscoree class) by checking whether the Fls* GetProcAddress
probes succeed in a live tree that binds them; decoding the guest-side
meaning of the 0xfff008e0 cookie (CRT/Storm) would close the loop.
