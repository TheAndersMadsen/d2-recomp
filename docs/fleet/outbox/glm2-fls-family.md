# outbox — glm2-fls-family (wave 44)

FILES:
- tests/glm_wave2/fls_family_test.py (new — 14 census/decode fixtures,
  stdlib, skip-clean)
- docs/fleet/FLS_FAMILY.md (new — conclusive negative + cookie decode +
  H3 verdict + handback)
- docs/fleet/status/glm2-fls-family.md (new)
- docs/fleet/outbox/glm2-fls-family.md (new)
- build/glm2-fls-family/ (gitignored: thunk_dump.c harness + gcc/clang
  binaries)

VERIFY:
- python3 tests/glm_wave2/fls_family_test.py →
  "Ran 14 tests ... OK (skipped=1)" (the 1 skip is the abstract base);
  with D2R_FLS_GAME_14B/14D pointed at /nonexistent →
  "Ran 14 tests ... OK (skipped=15)", exit 0, explicit SKIP messages.
- Census evidence line (shipped-loader harness):
  `./build/glm2-fls-family/thunk_dump priv/game/1.14b/PC/Game.exe` →
  "SUMMARY fls_named=0 tls_named=4 total=334" and
  "COOKIE 0xfff008e0 = KERNEL32.dll!TlsGetValue (thunk_index=142
  iat_slot=0x006cd330)"; 1.14d → "SUMMARY fls_named=0 tls_named=4
  total=371" (Fls* absent in both; KERNEL32's TLS surface is exactly
  TlsAlloc/TlsFree/TlsGetValue/TlsSetValue).
- make poc test runtime → exit 0 (tail below).
- python3 tools/repo_guard.py tree → clean.

STATUS: done. Import-layer fidelity owed: NONE (zero Fls*/_fls_* thunks in
1.14b and 1.14d; KERNEL32 carries no ordinals; no CRT DLL import). H3
confirmed (the stall loop's failing probes are the static-CRT
FlsAlloc/FlsGetValue/FlsSetValue/FlsFree/EncodePointer detection block);
cookie 0xfff008e0 = our synthetic thunk of KERNEL32!TlsGetValue (#142,
1.14b image) — a stored function pointer, not an FLS sentinel.

PROPOSALS (none applied; files not owned by this lane):
1. kernel32_process lane: make failing GetProcAddress set
   ERROR_PROC_NOT_FOUND (127) / ERROR_MOD_NOT_FOUND (126) per Win32 and
   keep GetModuleHandleA/GetProcAddress answers mutually consistent — the
   CRT's FLS-fallback binding keys on GetLastError and currently sees a
   module that "exists" but has no exports (prime spin-drive suspect,
   FLS_FAMILY.md §5.1).
2. boot lane: close H3/cookie with FLS_FAMILY.md attached; decode any
   0xfff0xxxx ring value as thunk index (V−0xFFF00000)/16 against the
   booted image.
3. winshim/dispatch owners: do NOT add Fls* adapters — no guest import
   path exists; add none until some module actually imports Fls*.

NEXT: boot lane re-checks a current-tree boot report for the
EncodePointer re-probe loop and the LastError value visible at the failing
GetProcAddress (one frozen-report grep), then decides whether TLS lane P1
+ proposal 1 above flip the 64-run ring to convergence.
