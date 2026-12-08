# Native graphics to cinematic ownership: concrete boundary audit

2026-10-07, w39-graphics-lock-path. Investigation complete; production integration
is absent. The current D2Gfx driver has a real indexed allocation/publication and
presentation path, but no packed cinematic lock owner or guest lock publisher.
The wave39 bridge supplies owner-to-provider composition, not those missing steps.
All production files were read-only. No private binaries, generated game code,
Ghidra, boot runs, canonical rebuild, installation or aggregate suite was used.

## Current call paths and their limits

`platform/host/boot_probe.c:main`, under `g_d2gfx_native`, calls
`d2r_d2gfx_install(..., D2R_D2GFX_MODES_DEFAULT)` then
`d2r_d2gfx_set_backend(d2r_video_mock(&mv))`. The default patches modes 1 and 5;
mode 4 (Glide) remains its original table. `docs/reversing/VIDEO_SEAM.md`
describes the native selection architecture, but its final “wire boot probe”
open item is stale relative to this source. This opt-in path must not be confused
with accepted gameplay adoption: `GAMEPLAY_LOOP_W38.md` explicitly uses a frozen
accepted w22 closure and excludes mutable runtime/cinematic adoption. No new
claim about that frozen boot is made here.

In `runtime/src/d2gfx_driver.c` the actual order is:

1. `d2r_d2gfx_install` maps the driver region at `0x7f800000` (or accepts an
   already fully mapped region), writes 54 native entries, merges dispatch
   targets and patches selected mode entries at `0x72c0d0`.
2. D2Gfx selects the active table at `0x7c0d48`. Slot 1 `s_init` records the
   guest settings/helpers. Slot 3 `s_create_surface` calls `make_fb` then
   `publish_fb`. The latter calls helper zero with base `0x7f810000`, byte
   pitch equal to width, height and zero. This is software-renderer target
   publication, not a Glide lock record.
3. `make_fb` chooses 640x480, 800x600 or 1344x700 indexed bytes in the already
   mapped driver region. `D2R_D2GFX_FB_MAX` is 1 MiB. The 640x480 packed32
   image alone would require 1,228,800 bytes: this indexed allocation cannot
   simply be relabelled packed32. There is no owner generation or active lock.
4. Slot 8 `s_present` calls `present_frame`: indexed guest bytes -> palette
   conversion -> host `g.shadow32` -> backend `create_surface`, `set_palette`,
   `upload_indices`, `present`. The shadow is a reallocatable host pointer,
   not guest storage. A backend surface handle is also not a guest address.
5. Slot 9 `s_set_resolution` unpublishes, reuses the same address and publishes
   new geometry. Slot 4 `s_destroy_surface` clears publication, without
   unmapping. Slot 2 `s_release` only clears `in_scene`.
   `d2r_d2gfx_uninstall` restores tables and frees merged targets; it leaves
   framebuffer pages mapped. Mapped bytes therefore do not prove liveness.
6. Slots 13–18 (`s_cutscenes_supported`, `s_play_cutscene`, `s_query_state`,
   `s_smack_open`, `s_smack_frame`, `s_smack_close`) are constant/no-op stubs.
   Slot 10 `s_read_pixels_rgb` copies packed three-byte RGB to a caller buffer;
   it is neither a lock nor packed32 storage acquisition.

`runtime/include/d2r/video_driver.h` exposes presentation callbacks, with no
arena/context/token/capacity acquisition. Its `d2r_rgba_pack` implements the value
`0xAABBGGRR`. The nearby little-endian byte-order comment says B,G,R,A, which
contradicts that expression (R,G,B,A bytes); do not use that comment as a format
authority. The fixture checks numeric color values, not GPU format parity.
`CINE_PIXEL_ABI.md` establishes effective Bink flags 2 as B,G,R,0, and 0x10002
as R,G,B,0. A future presentation step must explicitly select channel conversion
and opaque output alpha; passing Bink bytes straight through the palette-shadow
contract has no established parity.

## The reviewed cinematic caller is a different seam

Prior accepted facts in `docs/reversing/CINE_FRAME_ABI.md` and
`CINE_SURFACE_RESOLUTION.md` identify helper `0x0050de50`: call the dynamic
`grLfbLock` pointer at `0x00876b94` with `(1,0,5,0,0,record)`, consume record
+4/+8 for BinkCopyToBuffer at `0x0050deef`, then call `grLfbUnlock` at
`0x00876b90` with `(1,0)`. The record is 20 bytes. +12/+16 meanings and formal
Glide enum names remain unestablished by that evidence. Movie height is not
allocation height. These are cited facts, not a new binary audit.

A source search `rg -n 'grLfbLock|grLfbUnlock' runtime platform` returned no
matches. `runtime/src/misc_adapters.c` (`load_library`, `k32_LoadLibraryA`,
`k32_GetProcAddress`) and its public header implement an import-derived module
model; unimported glide3x is not automatically loadable. Registering a shim
alone does not establish module presence or a callable dynamic procedure.
Thus replacing native D2Gfx slot 13, or installing the w37 provider alone, does
not route this reviewed Glide caller to an owner. Nor does patching mode 4
magically implement its cutscene entry points.

## Available owner and bridge: exact future copy chain

`platform/host/cine_surface_owner.c` owns an explicit allocation in previously
free guest pages. Its recorded spec supplies actual logical capacity, geometry,
pitch, packed32/top-down/mode-zero storage. `d2r_cine_surface_owner_lock`
produces host-only allocation/lock generations bound to context and pthread.
`d2r_cine_surface_owner_with_locked_destination` holds the shared arena mutex
through callback return, validating token, arena, exact base/pitch and RW over
recorded capacity. Release/protect/close invalidate the token. This API cannot
adopt the native driver's already mapped indexed framebuffer.

The concurrently authored bridge was read and frozen separately; it is not
linked or verified by this worker's test. In
`platform/host/cine_surface_provider_bridge.h/.c`,
`d2r_cine_surface_provider_bridge_services` returns services borrowing owner,
owner_context, current_lock and clock state. `with_surface` reads the current
host token and invokes `d2r_cine_surface_owner_with_locked_destination`;
`use_destination` forwards the borrowed descriptor. It returns admission status,
not the nested copy result. In `cine_playback_provider.c`, `provider_copy` ->
`copy_surface` -> `d2r_cine_binding_copy` retains that result and checks exactly
one scoped call. No descriptor or token is reconstructed from guest pointer bits.
The bridge header explicitly excludes allocation, locking, guest publication and
import activation. Its explanatory document was not yet present at inspection.

## Smallest implementation slice and required order (proposals, not implemented)

Start with an opt-in native graphics context beside the driver, proposed new
`platform/host/cine_graphics_lock.c/.h`, with authored source-only tests. Keep
`d2gfx_driver.c`'s indexed rendering unchanged until a real cinematic entry
route is implemented. Proposed functions are `d2r_cine_graphics_create`,
`d2r_cine_graphics_lock_publish`, `d2r_cine_graphics_unlock` and
`d2r_cine_graphics_close`; these names do not exist today.

1. Create the context with the application's live arena and shared mapping gate;
   create a surface owner using that context identity. Allocate a dedicated,
   conflict-checked free guest range from an explicit host graphics spec. Record
   exact successful allocation capacity; do not pick an address from a pointer
   snapshot or size it from movie arguments. No fixed new VA is proposed without
   the application's allocator reservation decision.
2. Lock on the graphics guest thread. Stage the owner token locally. Within
   `with_locked_destination`, validate the entire 20-byte guest record for RW
   before the first write and reject overlap with owned pixel storage. Publish
   only established ABI fields (+4 base and +8 pitch); do not assign invented
   +12/+16 format values. Record-size and additional ABI field behavior must be
   explicitly resolved before advertising Glide compatibility. On publication
   failure attempt owner unlock, clear host state, and return failure. Publish
   the current bridge token only after successful scoped publication; externally
   serialize publisher and provider use. Administrative invalidation immediately
   afterward is safe because the next scoped owner use revalidates the token.
3. Construct bridge services with the stable address of current host token;
   create the playback provider with a separate object range. Only an explicit
   application setup, with guest callers quiescent, installs its complete
   callback table via `d2r_audio_set_bink_playback`. Copy then follows the exact
   bridge chain above. Decode, timing and display work remain outside its pin.
4. Native unlock calls `d2r_cine_surface_owner_unlock`, clears current token,
   and reports actual failure. A separate synchronized read/presentation step
   is still required; the owner exposes a writable locked scope, not an
   unlocked read lease. Do not call the existing indexed `present_frame` on
   this packed buffer. Establish channel conversion, alpha and display timing
   before wiring a packed upload to `d2r_video_backend`.
5. Resize/reset/context replacement must invalidate and release the owner before
   reuse. Full teardown: quiesce guest/native callbacks -> uninstall playback ->
   destroy provider (retain on failure) -> close/destroy owner (retain on failure)
   -> destroy bridge/context -> graphics/backend/arena teardown under the shared
   lifetime discipline. Primary-thread completion alone is insufficient.

This first slice can prove real allocation, lock-record publication, rollback,
current-token composition and invalidation using authored inputs. It cannot
prove that the game reaches it. A subsequent separately owned change must add
explicit dynamic module/export support in `runtime/src/misc_adapters.c/.h` and
native guest-call adapters for the reviewed lock/unlock route, using the actual
callee ABI. Audit the wider Glide context/open/present calls before enabling
that route; two lock shims alone do not emulate Glide. Alternatively a native
D2Gfx cutscene implementation needs its own caller/ABI investigation, since
current slots are stubs; it is not a demonstrated shortcut.

`platform/host/game_runtime.c`, the application arena owner (including
`platform/apple/apple_arena.c`), and all runtime mapping/protection/teardown
actors must adopt the same arena gate before live use. The owner does not make
raw address-space mutation safe automatically. `boot_probe.c` and
`platform/apple/app_main.c` remain later explicit activation sites, not part of
this smallest source-only slice. No automatic media activation is proposed.

## Frozen verification and reproduction

`tests/astra_wave39/graphics_lock_contract_test.c` reuses the existing authored
`runtime/src/d2gfx_driver_test.c` dispatch/stack/helper-capture fixture. Its
renamed main is compiled but not called. It exercises the actual installed
native table, indexed publication, unchanged Glide mode entry, cinematic stub
returns and untouched record bytes, numeric palette presentation, same-address
resize, close rejection of present, and mapped storage after close/uninstall.
The fake helper only records publication; no fabricated movie surface or decoder
is substituted. This is boundary evidence, not a missing-lock rejection test.

Run from repository root (helper retained only in ignored owned build space):

```
python3 build/w39-graphics-lock-path/verify.py
```

Accepted frozen closure: `build/w39-graphics-lock-path/verify-amyw_9_c`.
Actual output:

```
frozen: build/w39-graphics-lock-path/verify-amyw_9_c
gcc:   describe(slot 8) = f_7f801080
graphics boundary: 187/187 checks passed
scope: native indexed publication / cinematic stubs / palette present / stale mapped storage; no Glide lock or playback proof

clang:   describe(slot 8) = f_7f801080
graphics boundary: 187/187 checks passed
scope: native indexed publication / cinematic stubs / palette present / stale mapped storage; no Glide lock or playback proof

input drift: []
```

`manifest.json`, `src/`, `commands.json`, compile logs and run logs preserve exact
inputs and commands. Each compiler ran sequentially under nice 10, C11,
`-Wall -Wextra -Werror -O1 -g`, `-pthread -lm`; tests had 30-second timeouts.
For reproduction without the helper, copy runtime/include plus these source files
into a unique owned build directory, preserving paths: runtime/src/{cpu,pe_image,
dispatch,palette,raster,d2gfx_driver_test,d2gfx_driver,address_space}.c and the
wave39 test. For each compiler sequentially run:

```
nice -n 10 gcc -std=c11 -Wall -Wextra -Werror -O1 -g -I"$src/runtime/include" \
  "$src/tests/astra_wave39/graphics_lock_contract_test.c" \
  "$src/runtime/src/d2gfx_driver.c" "$src/runtime/src/address_space.c" \
  -pthread -lm -o "$out/test-gcc"
timeout 30s nice -n 10 "$out/test-gcc"
```

Repeat with clang and a distinct output binary. The frozen original commands
use absolute paths, recorded in commands.json. Separate source/document evidence
(22 files including the active bridge) is frozen under
`build/w39-graphics-lock-path/evidence-9a2_wf4l`, with its own hash manifest.
The bridge was not in the compiler closure. `python3 tools/repo_guard.py tree`
returned `repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`.
No sanitizer or global build result is claimed. Green applies only to this
frozen, source-only boundary test; live playback remains unimplemented.
