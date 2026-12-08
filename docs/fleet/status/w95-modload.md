# w95-modload — status (2026-12-08)

**State:** COMPLETE (ready for root fold)
**Build dir:** `build/bnet/w95-modload/`

## Summary
Implemented runtime loading of a translated second PE32 image behind
`KERNEL32!LoadLibraryA` / `GetModuleHandleA` / `GetModuleFileNameA` /
`GetProcAddress` / `FreeLibrary` (ADR-004, `docs/ARCHITECTURE.md` §2a).

- **Full-file SHA-256 gate:** `tm_load_library` reads the guest-named file via
  winshim's sandboxed `CreateFileA`, hashes the entire file with `d2r_sha256`,
  and matches solely by 32-byte digest against bound definitions (no name or
  size shortcut). Unmatched files map nothing, never run `DllMain`, set
  `ERROR_MOD_NOT_FOUND`, and emit a diagnostic beginning
  `"a module was requested that this build does not carry"`.
- **Mapping & preflight:** Maps at preferred `ImageBase` (`d2r_pe_load(..., 0)`
  in non-executable arena memory), rejects TLS directories, registers in the
  dispatcher's live-image list (`d2r_dispatch_add_live_image`), verifies the
  entry point has a translated target, and requires every import thunk to match
  both the module's own contract table and a registered shim before any guest
  code runs.
- **Entry point & teardown:** Runs `DllMain(base, DLL_PROCESS_ATTACH, NULL)`
  nested on the calling guest thread via `d2r_call_guest_ex`; rolls back
  completely without running `DETACH` if `DllMain` returns 0. `FreeLibrary`
  refcounts properly, runs `DLL_PROCESS_DETACH` on refcount 0, removes the
  live image from dispatch, and destroys the mapping.
- **Single-table merge:** `d2r_translated_module_merge_tables` merges game and
  bound module target/contract tables once at host startup; when nothing is
  bound, returns the game's pointers unchanged and clears the `misc_adapters`
  hook table to `NULL`.

## Verification
- `tests/w95/translated_module_test.c` (synthetic PE32 DLL fixture, 123 checks
  covering all 5 required cases + merge conflict checks):
  - GCC 16 (`-std=c11 -O2 -Wall -Wextra -Werror`): **123 passed, 0 failed**
  - Clang 23 (`-std=c11 -O2 -Wall -Wextra -Werror`): **123 passed, 0 failed**
  - Clang 23 ASan+UBSan (`detect_leaks=1:halt_on_error=1`): **123 passed, 0 failed**
- `make -j3 BUILD_DIR=build/bnet/w95-modload/make runtime test-dispatch-contracts test-dispatch-integration runtime-extra-dispatch-lifecycle`: **exit 0, all PASS**
- `tests/claude_wave4/misc_adapter_test.c` (GCC 16 `-Wall -Wextra -Werror`): **ok (21 adapters registered, 157 dispatcher shim calls)**
- `python3 tools/repo_guard.py tree`: clean (checked before handoff).
