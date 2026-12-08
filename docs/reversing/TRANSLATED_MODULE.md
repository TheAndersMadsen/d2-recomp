# Translated Second-Image Module Loader (`d2r/translated_module.h`)

This document specifies the runtime contract for loading a translated second
PE32 image (such as Blizzard's `CheckRevision.dll`, ADR-004 in
`docs/ARCHITECTURE.md` §2a) behind `KERNEL32!LoadLibraryA`,
`GetModuleHandleA`, `GetModuleFileNameA`, `GetProcAddress`, and `FreeLibrary`.

## 1. Security & Architecture Invariants (What Is Never Done)

1. **Only translated C runs.** The downloaded DLL file is read into a buffer,
   hashed, and mapped into the non-executable guest arena (`d2r_pe_load`) for
   its data sections, export directory, and synthetic IAT slots only. The arena
   never passes `PROT_EXEC` to the host (`runtime/src/address_space.c`), and no
   bytes from the DLL file are ever executed or added to any dispatch table.
2. **Full-file SHA-256 gate (no name or size shortcut).** Every candidate file
   that `LoadLibraryA` opens is read in full (bounded to 64 MiB) and hashed with
   `d2r_sha256`. A module loads **only** if its 32-byte SHA-256 digest exactly
   matches a bound `d2r_translated_module_def`. There is no name-based shortcut,
   no size-based shortcut, and no switch that allows an unbound file to load.
3. **Fail-closed on mismatch.** If the file's digest matches no bound build,
   nothing is mapped, `DllMain` never runs, `SetLastError(ERROR_MOD_NOT_FOUND)`
   is set, and a diagnostic beginning
   `"a module was requested that this build does not carry: ..."` is recorded
   and delivered to the host notice hook (or `stderr` when no hook is set).
4. **No rebasing, no TLS callbacks.** Translated C code is lifted for the
   image's preferred `ImageBase`; `d2r_pe_load(..., base=0)` maps at the
   preferred base and fails if that range is occupied. Images with a PE TLS
   directory are rejected (`ERROR_BAD_EXE_FORMAT`).
5. **No host dynamic loader.** `dlopen`/`LoadLibrary` on the host OS is never
   called.

## 2. Host Setup Contract (Quiescent, Before Guest Execution)

Before `d2r_dispatch_init` and `d2r_dispatch_set_contracts`:

1. **Bind translated builds** via `d2r_translated_module_bind(defs, count, err, sizeof err)`:
   - Each `d2r_translated_module_def` carries:
     - `name`: plain base name (e.g. `"CheckRevision.dll"`), used for
       diagnostics and `GetModuleHandleA` lookup;
     - `sha256_hex`: 64 hex digits of the exact DLL bytes that were translated;
     - `targets` / `target_count`: sorted `{addr -> fn}` table emitted by
       `tools/recomp/build_game.py`;
     - `contracts` / `contract_count`: import ABI contract table emitted by
       `tools/recomp/build_game.py`.
   - Binding validates every table (strictly increasing target addresses with
     non-NULL bodies, well-formed contracts, no duplicate names or digests) and
     installs the `d2r_translated_module_hooks` seam in `misc_adapters.c`.
   - When `count == 0` (or `d2r_translated_module_unbind()` is called), the hook
     table is cleared to `NULL` so `misc_adapters.c` executes its exact prior
     code path.
2. **Merge the dispatcher's single tables** via
   `d2r_translated_module_merge_tables(game_targets, game_target_count, game_contracts, game_contract_count, &merged, err, sizeof err)`:
   - **Single-table decision:** The dispatcher keeps one sorted `d2r_target`
     table and one `d2r_import_contract` table.
   - When nothing is bound, `d2r_translated_module_merge_tables` returns the
     game's own pointers unchanged (zero allocation, byte-identical game path).
   - When one or more modules are bound, it allocates one merged sorted target
     table (failing if any two tables claim the same address) and one merged
     contract table (game contracts first, then any module contracts not already
     present; failing if a shared import disagrees on calling convention or
     `stack_bytes`).
   - **Cost:** One-time `O(N_game + N_mod)` merge at host startup; zero
     per-call overhead in the hot dispatch path (same single binary search,
     ~1 extra comparison if the merged table doubles in size — for
     `CheckRevision.dll`, negligible).
3. **Initialize dispatcher** with `merged.targets` / `merged.target_count` and
   `merged.contracts` / `merged.contract_count`.
4. **Optional notice hook:** `d2r_translated_module_set_notice_hook(fn, user)`
   to surface refused-load diagnostics in host UI/logs.
5. **Teardown:** After `d2r_dispatch_shutdown()`, call
   `d2r_translated_module_unbind()` to free merged tables and clear hooks.

## 3. Runtime Lifecycle (`LoadLibraryA` / `GetProcAddress` / `FreeLibrary`)

- **`LoadLibraryA(path)` / `LoadLibraryExA(path, 0, 0|8)`**:
  1. Present system modules (`kernel32.dll`, `ntdll.dll`, statically imported
     DLLs) and the process image (`Game.exe`) are handled first by
     `misc_adapters.c`, unchanged.
  2. Otherwise, if a translated module hook is installed, `tm_load_library`:
     - Opens the file through winshim's sandboxed `CreateFileA` resolver (bare
       names search beside `Game.exe`, then as given).
     - Reads the whole file (up to 64 MiB), computes `d2r_sha256`, and matches
       the 32-byte digest against bound definitions.
     - If already loaded in this arena (or re-entered on the attaching thread),
       increments `refs` and returns the image base.
     - Maps the image at its preferred base (`d2r_pe_load(..., 0, &img)`),
       rejects any TLS directory, registers `img` in the dispatcher's live-image
       list (`d2r_dispatch_add_live_image`), verifies the entry point has a
       translated target (`d2r_find_target(entry)`), and verifies **every**
       import thunk is backed by the module's own contract table and a matching
       registered shim (`imports_bound`).
     - On any failure above, removes the live image, destroys the PE mapping
       (`d2r_pe_destroy`), records a diagnostic naming the failing import or
       reason, and returns `0` with the appropriate Win32 last error
       (`ERROR_MOD_NOT_FOUND`, `ERROR_PROC_NOT_FOUND`, `ERROR_BAD_EXE_FORMAT`).
     - Runs the image entry point (`DllMainCRTStartup(base, DLL_PROCESS_ATTACH, NULL)`)
       **nested on the calling guest thread** via `d2r_call_guest_ex(c, entry, args, 3, &eax)`
       — the same guest-callback boundary used by `EnumWindows`, `WndProc`, and
       thread procedures. No lane mutex is held while guest code runs.
     - If `DllMain` does not return `D2R_GUEST_RETURNED` or returns `EAX == 0`,
       `DLL_PROCESS_DETACH` is **not** run; the image is removed from dispatch
       and destroyed, `ERROR_DLL_INIT_FAILED` (1114) is set, and `0` is returned.
     - On success, records the guest path (so `GetModuleFileNameA(base, ...)`
       resolves to it), attaches an arena cleanup owner, sets `refs = 1`, and
       returns `base`.
- **`GetModuleHandleA(name)`**: Returns `base` for any live translated module
  matching the normalized loaded filename or bound module name.
- **`GetModuleFileNameA(hModule, buf, size)`**: Returns the guest path the
  module was loaded by, applying standard Win32 truncation semantics.
- **`GetProcAddress(hModule, name_or_ordinal)`**: Resolves via
  `d2r_pe_export_by_name` or `d2r_pe_export_by_ordinal` on the mapped image
  (rejecting forwarders) and returns the export VA. Indirect calls through that
  VA enter the dispatcher's merged target table and execute the translated C
  function; any address in the image range without a target traps normally.
- **`FreeLibrary(hLibModule)`**: Decrements `refs`. When `refs` reaches `0`,
  runs `DllMain(base, DLL_PROCESS_DETACH, NULL)` via `d2r_call_guest_ex` (only
  if attach succeeded and `entry != 0`), removes the image from the dispatcher's
  live-image list (`d2r_dispatch_remove_live_image`), destroys the PE mapping
  (`d2r_pe_destroy`), and clears the slot. A subsequent `FreeLibrary` on the
  same handle fails with `ERROR_MOD_NOT_FOUND`.

## 4. Dispatcher Additive API (`dispatch.h` / `dispatch.c`)

`d2r_dispatch_add_live_image` / `d2r_dispatch_remove_live_image` maintain a
separate lock-guarded list (`g_live[8]`) for images loaded while guest threads
are running, leaving the frozen startup list (`g_images[8]`) untouched.
- `bind_thunk` checks `g_images` first and only checks `g_live` when `g_nlive > 0`.
- `d2r_dispatch_remove_live_image` removes the pointer without dereferencing
  `img` (safe during arena teardown) and without resetting `g_bind` (since
  synthetic thunk addresses are monotonically allocated per process).
- When no translated module is bound (`g_nlive == 0`), the game's dispatch path
  is unchanged.

## 5. Host Wiring Checklist for Root at Fold

When folding lane `w95-modlift` (`libcheckrev.a` built with
`--image-name checkrev`) and `w95-modload` into the host shells
(`platform/host/game_runtime.c`, `platform/apple/apple_game_launch.c`,
`platform/apple/CMakeLists.txt`, `Makefile`, `tools/check_all.sh`):

1. **Link** `runtime/src/translated_module.c` and `runtime/src/sha256.c` into
   the runtime library / host targets, alongside `libcheckrev.a` (the prefixed
   static archive from `w95-modlift`).
2. **Declare the prefixed symbols** emitted by `build_game.py --image-name checkrev`
   (matching `ImageSymbols` in `tools/recomp/pcodelift.py`):
   ```c
   extern const d2r_target          g_d2r_checkrev_targets[];
   extern const uint32_t            g_d2r_checkrev_target_count;
   extern const d2r_import_contract g_d2r_checkrev_import_contracts[];
   extern const uint32_t            g_d2r_checkrev_import_contract_count;
   ```
3. **Bind before `d2r_dispatch_init`:**
   ```c
   const d2r_translated_module_def mod = {
       .name           = "CheckRevision.dll",
       .sha256_hex     = "<64-char sha256 of the exact translated CheckRevision.dll>",
       .targets        = g_d2r_checkrev_targets,
       .target_count   = g_d2r_checkrev_target_count,
       .contracts      = g_d2r_checkrev_import_contracts,
       .contract_count = g_d2r_checkrev_import_contract_count,
   };
   char tm_err[256];
   if (d2r_translated_module_bind(&mod, 1u, tm_err, sizeof tm_err) != 0) { /* fail */ }
   d2r_translated_module_tables merged;
   if (d2r_translated_module_merge_tables(
           g_d2r_targets, g_d2r_target_count,
           g_d2r_import_contracts, g_d2r_import_contract_count,
           &merged, tm_err, sizeof tm_err) != 0) { /* fail */ }
   d2r_dispatch_init(mem, merged.targets, merged.target_count);
   d2r_dispatch_set_contracts(merged.contracts, merged.contract_count);
   ```
4. **Teardown:** call `d2r_translated_module_unbind()` after
   `d2r_dispatch_shutdown()`.
5. **Wire `Makefile` and `tools/check_all.sh`** for `test-translated-module`
   and `test-translated-module-sanitize` (exact snippets in
   `docs/fleet/outbox/w95-modload.md`).
