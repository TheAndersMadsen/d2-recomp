# outbox — glm2-adapter-w-twins (wave 44)

FILES:
- runtime/src/kernel32_w_adapters.c (NEW, production adapter module)
- runtime/include/d2r/kernel32_w_adapters.h (NEW, public header)
- tests/glm_wave2/kernel32_w_adapters_test.c (NEW, standalone test)
- docs/fleet/W_ADAPTERS.md (NEW, lane doc)
- docs/fleet/status/glm2-adapter-w-twins.md (NEW)
- docs/fleet/outbox/glm2-adapter-w-twins.md (NEW)

VERIFY:
- Standalone test, exact commands in the test header; run from repo root:
  out=$(mktemp -d build/glm2-w-adapters/run-final-XXXXXXXX)
  for cc in gcc clang; do $cc -std=c11 -O0 -g -Wall -Wextra -Werror \
    -Iruntime/include -o "$out/$cc" tests/glm_wave2/kernel32_w_adapters_test.c \
    runtime/src/kernel32_w_adapters.c runtime/src/kernel32_files_adapters.c \
    runtime/src/winshim.c runtime/src/dispatch.c runtime/src/cpu.c \
    runtime/src/pe_image.c runtime/src/address_space.c -pthread -lm
    timeout 120s "$out/$cc" "$out/fixtures"; done
  → both: "kernel32_w_adapters_test: 8911 checks, 0 failures, 106 shim calls"
- ASan+UBSan (detect_leaks=1) both compilers: same result, "SAN OK".
- Census acceptance: python3 tools/import_census.py --json →
  "300/371 bound (80.9%), stub 46, missing 25; KERNEL32 179/193, 14 missing";
  all 21 implemented names moved MISSING→BOUND; remaining 14 are exactly the
  declared out-of-scope gaps (CreateProcessW, OpenProcess, OpenThread,
  GetProcessId, RtlCaptureContext, FindResourceA, LoadResource, LockResource,
  SizeofResource, FreeResource, GetFileTime, SetFileTime, LocalAlloc,
  LocalFree).
- make poc test runtime → rc=0 (48 PASS lines, no errors).
- python3 tools/repo_guard.py tree → "clean — no Blizzard binaries/assets
  tracked (0 violations)".

STATUS: done. 21 of the 35 missing KERNEL32 names implemented and
census-bound; 14 declared out of scope with reasons (d2r_kernel32_w_unavailable()).

PROPOSALS (files not owned by this lane):
1. kernel32_files_adapters.c k32_CloseHandle: add a cooperation call to the
   exported d2r_kernel32_w_close_handle() (exact diff in W_ADAPTERS.md) so
   snapshot handles close and mapping handles are declined honestly.
2. misc_adapters.c: export a module-handle lookup so GetModuleHandleW/
   LoadLibraryW resolve named DLLs through the module table + dyn-refs.
3. metadata/win32-import-contracts.json: add verified rows for the 20
   implemented names that lack catalogue rows (stack widths in W_ADAPTERS.md)
   so a contract-gated dispatcher binds them.
4. tools/import_census.py (census lane, FYI only): no change needed — the
   tool already globs runtime/src/*_adapters.c and picked this module up;
   this lane worked WITH the literal scan (split gap-name literals) instead.

NEXT: the .rsrc resource lane (FindResourceA family) is the biggest
remaining verified-ABI KERNEL32 chunk; LocalAlloc/LocalFree over
d2r_HeapAlloc is the cheapest win for the memory lane.
