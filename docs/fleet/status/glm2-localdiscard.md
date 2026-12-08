# status — glm2-localdiscard (wave 44)

Lane: KERNEL32 LocalDiscard — the last Local-family member (succession
lane over glm2-rsrc-localalloc-relaunch / glm2-rsrc-exa).

State: LANDED (2026-10-08).

Delivered:
- runtime/src/kernel32_rsrc_adapters.c — d2r_LocalDiscard(HLOCAL):
  explicit body (minwinbase.h defines it as the macro
  LocalReAlloc(h,0,LMEM_MOVEABLE); an explicit body lets fixed handles
  fail per MSDN instead of taking the ReAlloc path). Movable + unlocked
  -> block freed, slot LMEM_DISCARDED, same handle kept valid
  (LocalSize -> 0, LocalLock -> NULL + ERROR_DISCARDED 157, LocalUnlock
  -> 0 + NOT_LOCKED 158, LocalReAlloc re-materializes zeroed). Fixed or
  locked -> NULL + ERROR_INVALID_PARAMETER 87, object untouched
  (MSDN: "if a process attempts to discard a fixed or locked object,
  the function fails" — failure return is NULL). Already-discarded ->
  idempotent success, same handle. NULL or unknown movable tag -> NULL
  + ERROR_INVALID_HANDLE 6. Registered in the adapter table (1 arg,
  4 B stack — table 16 -> 17 rows) with the a_LocalDiscard marshaller.
- runtime/include/d2r/kernel32_rsrc_adapters.h — d2r_LocalDiscard
  declaration + LMEM_DISCARDED state flag documentation (header
  comment already carried the plan; declaration is in the Local family
  block next to LocalReAlloc).
- tests/glm_wave2/kernel32_rsrc_adapters_test.c — test_local_discard:
  fixed-object NULL + 87 + byte-identical untouched block; movable
  discard lifecycle (alloc -> lock/poison -> locked discard rejected ->
  discard -> same handle, Size 0, Lock NULL + 157, Unlock 0 + 158 ->
  re-discard idempotent -> ReAlloc re-materializes ZEROED (fresh bytes,
  not the poison) -> realloc-to-zero discards again -> free without a
  heap free); born-discarded zero-byte movable; error paths (NULL -> 6,
  out-of-range tag -> 6, pointer-shaped fixed -> 87). Dispatch
  marshaling cases for LocalDiscard in the registration test.
- runtime/src/kernel32_rsrc_adapters_test.c — UNCHANGED one-line shim.
- docs/fleet/RSRC_LOCALALLOC.md — appended the LOCALDISCARD section
  (REMAINS updated: LocalDiscard resolved).

VERIFY (2026-10-08, outputs in the lane report + outbox):
- gcc and clang, -std=c11 -O0 -Wall -Wextra -Werror, direct build+run:
  `kernel32_rsrc_adapters: 5745 checks, 0 failed` (both).
- ASan + UBSan (detect_leaks=1, fno-sanitize-recover), both compilers:
  `5745 checks, 0 failed`.
- make runtime: 53 PASS, 0 FAIL, incl. `PASS runtime/
  kernel32_rsrc_adapters` with `5745 checks, 0 failed`.
- python3 tools/repo_guard.py tree: clean (0 violations).

No Blizzard bytes involved: authored fixtures only; determinism kept
(no clocks, no RNG, stable iteration order).
