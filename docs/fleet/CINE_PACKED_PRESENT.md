# Packed cinematic presentation adapter

Opt-in host adapter in `platform/host/cine_packed_present.{c,h}`. No existing
renderer, video header, registration, indexed framebuffer, or Glide route is
changed. The tests use authored pixels; this is not gameplay or live playback.

## Contract and composition

1. Create with an explicitly verified `D2R_CINE_PRESENT_MODE_A` backend. The
   existing vtable has no mode/capability query; the caller declaration is a
   trusted precondition. Unknown modes (including Mode B) and missing hooks
   fail. Hooks and context are copied, so later static-vtable reuse does not
   redirect this adapter; backend context must remain alive.
2. Resize explicitly to host-established owner width/height, outside any pin.
   Valid dimensions are bounded by the 64 MiB copy limit. Invalid dimensions
   preserve state; a valid resize destroys old storage before allocation and
   backend creation. Creation failure leaves an empty, retryable adapter.
   Both inspected backends use positive handles and zero for creation failure;
   negative handles are also rejected. Destructive resize supports the existing
   single-surface mock and avoids assuming simultaneous surface support.
3. Supply `d2r_cine_graphics_services(graphics)` while its published lock is
   current. Draw uses the real scoped service; owner checks arena, context,
   thread, lock generation, base, pitch, packed mode, orientation, and bounds.
   The adapter independently validates geometry, pitch, capacity, readable
   storage and address overflow before reading. No guest lock word supplies
   geometry. A callback copy failure is checked separately from admission,
   because the current bridge intentionally discards callback return values.
4. Explicitly select BGR0 or RGB0 according to the producer's established copy
   mode. Byte loads become `d2r_rgba_pack(r,g,b,255)` values; the fourth input
   byte is ignored. Only visible pixels are read, source bytes/padding are
   untouched, and the host upload is tightly packed. Every visible source
   pixel must already be initialized; this adapter has no dirty-rectangle or
   letterbox compositor and does not infer the decoded movie rectangle.
5. The owner pin covers only validation and conversion into preallocated host
   memory. After scoped return, invoke packed Mode A upload and present with
   that memory. No backend calls or allocation happen under the pin. Backend
   upload must consume bytes synchronously. Backend void hooks cannot report
   display failure: draw success means the hooks ran, not confirmed display.
6. Serialize adapter calls externally on the renderer-owning thread. Draw also
   needs the graphics lock's owning pthread; it does not transfer pixels across
   a guest/main-thread boundary. Backend callbacks cannot reenter the adapter.
   Destroy the adapter before its backend context, with calls quiescent. It
   owns neither graphics nor the arena. Graphics services/context must remain
   alive through draw; a real owner can reject an already-destroyed arena.

## Pixel contract evidence

At initial inspection `runtime/include/d2r/video_driver.h` contradicted its
own value formula: `0xAABBGGRR` has little-endian bytes R,G,B,A, whereas its
comment said B,G,R,A / Metal BGRA. The implementation follows the actual
`d2r_rgba_pack` arithmetic and `sdl_video.c`'s SDL_PIXELFORMAT_ABGR8888 packed
value format, not that comment. Header ownership belongs to the separate
w41-pixel-contract-doc worker. No Metal or GPU Mode B parity is claimed.

## Verification

Frozen source/header closure: `build/w41-packed-presentation/run-0u5x5cwa/`;
SHA-256 manifest stored there. One `nice -n 10` compiler at a time. SDL3
`pkg-config --modversion sdl3` returned `3.4.16`. Exact compiler/test commands
and actual output below; compiler commands ran in that frozen directory.
The ignored convenience runner invocation was:

```sh
python3 build/w41-packed-presentation/verify.py > build/w41-packed-presentation/verify.log 2>&1
```

For a fresh source-only rerun, use the compiler commands below from the repo
root, changing only each `-o` and executable path to a newly created private
`build/w41-packed-presentation/run-*/` directory. For a frozen rerun copy the
listed C files and `runtime/include/**/*.h`, `platform/host/**/*.h` there,
preserving relative paths, and run from that directory. Obtain local SDL flags
with `pkg-config --cflags --libs sdl3`; this host returned `-lSDL3`.

```text
FROZEN /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-packed-presentation/run-0u5x5cwa
+ nice -n 10 gcc -std=c11 -Wall -Wextra -Werror -g -pthread -Iruntime/include -Iplatform/host -Wl,--wrap=d2r_mem_host_ptr platform/host/cine_packed_present.c platform/host/cine_graphics_lock.c platform/host/cine_surface_owner.c platform/host/cine_surface_provider_bridge.c runtime/src/address_space.c runtime/src/palette.c tests/astra_wave41/cine_packed_present_test.c -o gcc-test
+ /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-packed-presentation/run-0u5x5cwa/gcc-test
PASS real mock: pixels BGR0/RGB0 opaque, guards, pin, rejection, resize, teardown
+ nice -n 10 clang -std=c11 -Wall -Wextra -Werror -g -pthread -Iruntime/include -Iplatform/host -Wl,--wrap=d2r_mem_host_ptr platform/host/cine_packed_present.c platform/host/cine_graphics_lock.c platform/host/cine_surface_owner.c platform/host/cine_surface_provider_bridge.c runtime/src/address_space.c runtime/src/palette.c tests/astra_wave41/cine_packed_present_test.c -o clang-test
+ /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-packed-presentation/run-0u5x5cwa/clang-test
PASS real mock: pixels BGR0/RGB0 opaque, guards, pin, rejection, resize, teardown
+ nice -n 10 clang -std=c11 -Wall -Wextra -Werror -g -pthread -Iruntime/include -Iplatform/host -Wl,--wrap=d2r_mem_host_ptr -fsanitize=address,undefined -fno-omit-frame-pointer platform/host/cine_packed_present.c platform/host/cine_graphics_lock.c platform/host/cine_surface_owner.c platform/host/cine_surface_provider_bridge.c runtime/src/address_space.c runtime/src/palette.c tests/astra_wave41/cine_packed_present_test.c -o san-test
+ /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-packed-presentation/run-0u5x5cwa/san-test
PASS real mock: pixels BGR0/RGB0 opaque, guards, pin, rejection, resize, teardown
+ nice -n 10 gcc -std=c11 -Wall -Wextra -Werror -g -pthread -Iruntime/include -Iplatform/host -Wl,--wrap=d2r_mem_host_ptr -DTEST_SDL -ffunction-sections -fdata-sections platform/host/cine_packed_present.c platform/host/cine_graphics_lock.c platform/host/cine_surface_owner.c platform/host/cine_surface_provider_bridge.c runtime/src/address_space.c runtime/src/palette.c tests/astra_wave41/cine_packed_present_test.c platform/host/sdl_video.c platform/host/sdl_input.c -Wl,--gc-sections -lSDL3 -o sdl-test
+ env SDL_VIDEODRIVER=dummy SDL_RENDER_DRIVER=software /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-packed-presentation/run-0u5x5cwa/sdl-test /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-packed-presentation/run-0u5x5cwa/pixels.ppm
d2r_host: render backend 'software' (video driver 'dummy')
PASS SDL dummy: exact 3x2 RGB readback plus adapter lifecycle checks
DRIFT []
```

The real mock hooks are wrapped only for pin assertions and exact pixel
inspection, then delegated to `runtime/src/palette.c`. Test coverage includes
both channel orders with distinct values and forced opaque alpha; full 4096
source bytes unchanged including row/page guards; wrong thread, unlocked and
stale source rejection; wrong address/pitch, unsupported format and malformed
capacity/geometry rejection; invalid resize preservation; backend creation
failure and retry; real graphics resize; release and arena teardown. The upload
wrapper releases the actual guest source allocation before checking host pixels,
proving the copied data survives unmapping after the pin. The SDL variant reads
back and compares all six RGB pixels from a 3x2 dummy/software-rendered frame;
it also runs the lifecycle checks. Sanitizer run had no diagnostics.

Additional commands/results:

```text
python3 tools/repo_guard.py tree
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
git diff --check -- platform/host/cine_packed_present.c platform/host/cine_packed_present.h tests/astra_wave41/cine_packed_present_test.c
(no output; exit 0)
```

Shared `make poc test runtime` was not run: this worker is explicitly prohibited
from shared aggregate work. Root owns integration and commits. No private game
bytes, derived code, installs, git writes, nested agents, or live activation.
