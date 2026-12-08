# w95-modload — translated second-image loader behind LoadLibraryA (2026-12-08)

Worktree `t3code/0a611284`, build directory `build/bnet/w95-modload/`.
No git writes, no networking, no Blizzard bytes in tracked files.

## FILES

Created:
- `runtime/include/d2r/translated_module.h` — host binding API, table merger
  (`d2r_translated_module_merge_tables`), notice hook/stats, and the
  `d2r_translated_module_hooks` seam for `misc_adapters.c`.
- `runtime/src/translated_module.c` — full-file SHA-256 gated loader, import
  preflight against module contracts + shims, nested `DllMain` execution via
  `d2r_call_guest_ex`, refcounting, `GetModuleHandleA`/`GetModuleFileNameA`/
  `GetProcAddress`/`FreeLibrary` hooks, arena cleanup owner.
- `tests/w95/translated_module_test.c` — synthetic PE32 DLL fixture tests (no
  Blizzard bytes) covering all 5 required scenarios + table-merge conflict
  validation (123 checks).
- `docs/reversing/TRANSLATED_MODULE.md` — full contract, single-table decision,
  and root host-wiring guide.
- `docs/fleet/status/w95-modload.md`, `docs/fleet/outbox/w95-modload.md` (this).

Modified (within strict file ownership):
- `runtime/include/d2r/dispatch.h` — added `d2r_dispatch_add_live_image` /
  `d2r_dispatch_remove_live_image`.
- `runtime/src/dispatch.c` — lock-guarded `g_live[8]` list checked by
  `bind_thunk` and `d2r_dispatch_describe` only when `g_nlive > 0`; startup
  `g_images` path unchanged when no translated module is loaded.
- `runtime/src/misc_adapters.c` — added `d2r_misc_set_module_hooks` and
  consulted the atomic hook table in `k32_GetModuleHandleA`,
  `k32_GetModuleFileNameA`, `load_library`, `k32_FreeLibrary`, and
  `k32_GetProcAddress`. Left `ensure_baseline_locked()` untouched (`advapi32.dll`
  is already handled via `d2r_misc_add_image` and pinned by `misc_adapter_test`).

## DESIGN NOTES

- **Guest-thread entry-point mechanism:** Used `d2r_call_guest_ex(c, entry, args, 3, &eax)`
  (the same nested callback boundary used by `EnumWindows`, `WndProc`, and
  thread procedures), running on the calling guest thread with `g_mu` released.
- **Single-table decision:** Kept one sorted `d2r_target` table and one
  `d2r_import_contract` table in the dispatcher, merged once at host init via
  `d2r_translated_module_merge_tables`. Cost: `O(N_game + N_mod)` once at
  startup; zero per-call overhead on the hot dispatch path, and pointer-for-pointer
  identical to today when no module is bound.
- **Full-file SHA-256 gate:** `tm_load_library` reads and hashes the entire file
  before matching against bound digests — no filename or size shortcut. Even a
  renamed copy of the exact translated bytes loads; a 1-bit flip fails with
  `ERROR_MOD_NOT_FOUND`, maps nothing, never runs `DllMain`, and emits a notice
  beginning `"a module was requested that this build does not carry"`.

## VERIFICATION

1. `tests/w95/translated_module_test.c` (123 checks):
   - GCC 16 (`-std=c11 -O2 -Wall -Wextra -Werror`): **123 passed, 0 failed**
   - Clang 23 (`-std=c11 -O2 -Wall -Wextra -Werror`): **123 passed, 0 failed**
   - Clang 23 ASan+UBSan (`-fsanitize=address,undefined -fno-sanitize-recover=all`,
     `ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1`):
     **123 passed, 0 failed**
2. `make -j3 BUILD_DIR=build/bnet/w95-modload/make runtime test-dispatch-contracts test-dispatch-integration runtime-extra-dispatch-lifecycle`:
   **exit 0, all PASS** (0 warnings).
3. `tests/claude_wave4/misc_adapter_test.c` (GCC 16 `-std=c11 -O2 -Wall -Wextra -Werror`,
   without linking `translated_module.c`):
   **misc_adapter_test: ok (21 adapters registered, 157 dispatcher shim calls)**.
4. `python3 tools/repo_guard.py tree`: **clean (0 violations)**.

## PROPOSALS (for root at fold — untouched per ownership rules)

### 1. `Makefile` lane + sanitizer twin (mirroring `test-network-policy`)
```makefile
## Wave-95 translated second-image loader (ADR-004, docs/reversing/TRANSLATED_MODULE.md).
.PHONY: test-translated-module test-translated-module-sanitize
TRANSLATED_MODULE_TEST_SRC := tests/w95/translated_module_test.c \
                              runtime/src/translated_module.c \
                              runtime/src/misc_adapters.c \
                              runtime/src/kernel32_rsrc_adapters.c \
                              runtime/src/dispatch.c \
                              runtime/src/cpu.c \
                              runtime/src/address_space.c \
                              runtime/src/pe_image.c \
                              runtime/src/winshim.c \
                              runtime/src/user32shim.c \
                              runtime/src/sha256.c
$(BUILD_DIR)/translated_module_test: $(TRANSLATED_MODULE_TEST_SRC) runtime/include/d2r/translated_module.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -Werror -fno-strict-aliasing -Iruntime/include \
		-o $@ $(TRANSLATED_MODULE_TEST_SRC) -pthread -lm

test-translated-module: $(BUILD_DIR)/translated_module_test
	$(BUILD_DIR)/translated_module_test $(BUILD_DIR)/translated-module-sandbox

test-translated-module-sanitize: | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(SANITIZE_FLAGS) -Werror -fno-strict-aliasing \
		-fno-omit-frame-pointer -Iruntime/include \
		-o $(BUILD_DIR)/translated_module_test_san $(TRANSLATED_MODULE_TEST_SRC) -pthread -lm
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
		$(BUILD_DIR)/translated_module_test_san $(BUILD_DIR)/translated-module-sandbox-san
```
Also add `runtime/src/translated_module.c` and `runtime/src/sha256.c` to
`GAME_RUNTIME_CORE_SRC` (or the host runtime source list) and add
`test-translated-module` / `test-translated-module-sanitize` to the aggregate
test targets.

### 2. `tools/check_all.sh`
Register `'test-translated-module': 'runtime/src/translated_module.c'` alongside
`'test-network-policy'` (around line 251).

### 3. Host wiring (`platform/host/game_runtime.c` / `platform/apple/apple_game_launch.c` / `platform/apple/CMakeLists.txt`)
Link `libcheckrev.a` from `w95-modlift` (`--image-name checkrev`), bind
`CheckRevision.dll` with its exact 64-hex SHA-256 via
`d2r_translated_module_bind`, merge tables via
`d2r_translated_module_merge_tables` before `d2r_dispatch_init` /
`d2r_dispatch_set_contracts`, and call `d2r_translated_module_unbind()` after
`d2r_dispatch_shutdown()`. Full snippet in `docs/reversing/TRANSLATED_MODULE.md` §5.
