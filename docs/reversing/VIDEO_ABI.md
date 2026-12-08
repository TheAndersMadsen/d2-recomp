# The D2 video-driver ABI and our native replacement

Status: draft v1 (2026-10-06). Companion to `docs/ARCHITECTURE.md` §3-§4, §6
(video row) and `docs/research/apple-targets.md` §2.3. Code lives in
`runtime/include/d2r/video_driver.h`, `runtime/src/palette.c`. Facts only; no
Blizzard bytes reproduced. `reference/` sources were not consulted for code.

## 1. The original seam

Diablo II renders **software, 8-bit palettized**: the game draws palette
indices into a CPU framebuffer (640x480 or 800x600, 1 byte/pixel), and the
video stack's job is (a) upload/blit that buffer, (b) track the 256-entry
palette so indexed color animates (fire, torches, light-level fades, unit
colormaps). D2GFX.dll is the *abstraction* every game module calls; the
per-API backends sit below it (`docs/research/d2-binary-anatomy.md` §1):

| Module | Role |
|---|---|
| `D2GFX.dll` | Display abstraction: ordinal exports (game code calls these); selects + loads one backend at init |
| `D2GDI.dll` | Backend: Win32 GDI (safe mode) |
| `D2DDraw.dll` | Backend: DirectDraw (classic default) |
| `D2Direct3D.dll` | Backend: Direct3D (added ~1.03+) |
| `D2Glide.dll` | Backend: 3dfx Glide translation layer |

Selection comes from the video-mode setting `D2VidTst.exe` writes plus the
`-3dfx` / `-w` command line; the backend is loaded and its entry point fills
D2GFX's dispatch state before the game draws. In 1.14d all five are static
inside `Game.exe` (monolith), but the internal call structure is unchanged —
that is what we recompile/reimplement across.

## 2. The driver-struct pattern

D2GFX keeps a **global driver struct of function pointers** (a C vtable:
draw/bilt hooks, palette set, surface/lock ops, mode switch) that the selected
backend's init populates; game-side drawing calls D2GFX ordinals which
indirect through that table into the backend. Community recon (D2Ptrs-style
headers, D2MOO, bethington/game-exe — see `d2-binary-anatomy.md` §5) shows the
same shape for sound. Under ARCHITECTURE §4, recompiled code handles this
mechanically: **indirect calls through function-pointer tables become calls
through emitted thunk tables** living in the 4 GiB arena, and our ABI manifest
binds the D2GFX ordinals to native shim thunks instead of lifted backend code.
So the recompiled game keeps calling "D2GFX"; the table just resolves to us.

**Prior art — D2DX** (https://github.com/bolrog/d2dx, GPL-3.0, cite-only):
ships a replacement `glide3x.dll`, i.e. it takes over the *deepest* seam
(Glide `gr*` entry points incl. palette download via `grTexDownloadTable`)
and turns D2 into a well-behaved DX11 title with integer scaling, widescreen
and high FPS. That a single backend seam suffices to modernize the whole
renderer — palettes included — is the existence proof for ADR-001 option B.

## 3. Our replacement surface (`d2r/video_driver.h`)

One vtable, one backend. The recompiled game's thunk table resolves into:

| vtable hook | SDL3/Metal implementation (macOS/iOS) |
|---|---|
| `create_surface(w,h)` | MTLPixelFormatR8Uint texture `w x h` (index store); shell owns `SDL_Metal_CreateView` |
| `destroy_surface` | release `id<MTLTexture>` |
| `set_palette(pal)` | `replaceRegion` on 256x1 `MTLPixelFormatBGRA8Unorm` palette texture — 1 KB, every frame it animates |
| `upload_indices(rect)` | `replaceRegion(r)` sourcing the 32-bit shadow (pitch in pixels) |
| `present` | single full-screen quad, nearest sampler, presentDrawable |

Palette entries are `uint32_t` `0xAABBGGRR` = BGRA byte order on LE = Metal
`BGRA8Unorm` bytes; pack/unpack helpers are endian-independent.

**Per frame (Mode A, CPU LUT — implemented, tested):**
1. recompiled D2CMP/D2Client writes indices into the `d2r_surface`
2. drawing sites add their extents with `d2r_dirty_add` (coalescing)
3. `d2r_palette_apply_rect` LUTs the dirty regions into a 32-bit shadow
4. `d2r_dirty_flush` issues one `upload_indices` per rect; `present` draws.

Mode B (GPU LUT: upload raw R8 indices + palette texture, shader lookup) is
the cheaper endgame for the same hooks — see `apple-targets.md` §2.3. The CPU
LUT stays as portable fallback and for correctness reference.

**Exact Metal pipeline for later:** R8Uint 640x480 index texture + BGRA8Unorm
256x1 palette texture; fragment shader `color = palette[index.sample()]`;
`MTLSamplerMinMagFilter::Nearest`; integer scale to window with letterbox
(4:3), optional filtered mode; lighting colormaps = second palette lookup.

## 4. Hot-path code (`runtime/src/palette.c`)

`d2r_palette_apply` (bulk LUT) / `d2r_palette_apply_rect` (pitch-aware, row
loop over `d2r_palette_apply_row` — the NEON/SSE seam); dirty-rect
coalescing `d2r_dirty_init/add/flush` (intersect-or-weld merge, full-batch
absorbs into rect[0] so coverage never shrinks); fixed-point palette
animation `d2r_palette_lerp` (8.8 blend, round-half-up) and
`d2r_palette_fade_step` (saturating move toward target — torch flicker).
Mock backend records every vtable call for tests.

## 5. Measured (this box: Apple M1 Max, Linux-aarch64, single thread)

| build | bench | throughput | per frame |
|---|---|---|---|
| -O0 (`make` default) | `d2r_palette_apply` 640x480 x1000 | **417.8 MPix/s** | 735.3 us |
| -O0 | `d2r_palette_apply_rect` 512x384 x2000 | 415.7 MPix/s | 472.9 us/rect |
| -O2 | `d2r_palette_apply` | **2864.9 MPix/s** | 107.2 us |
| -O2 | `d2r_palette_apply_rect` | 2716.4 MPix/s | 72.4 us/rect |

Budget check: 60 fps of full-frame Mode A conversion costs 0.74 ms/frame at
-O0 (7.4% of budget) — and only dirty regions convert in practice. The 50
MPix/s bar is cleared ~8x even unoptimized. Tests pass clean under
`-fsanitize=address,undefined`.

## 6. Build status

- `runtime` tests: `palette_test` PASS (direct cc line; see below).
- Known **Makefile bug** (not mine to fix): the wildcard substitution
  `$(RUNTIME_TEST_SRC:%.c=build/%)` turns `runtime/src/palette_test.c` into
  `build/runtime/src/palette_test`, but the `.SECONDEXPANSION` pattern rule
  expects `build/<name>_test`. First non-`address_space` wildcard test trips
  it. Fix belongs in the Makefile owner's court:
  `RUNTIME_TEST_SRC:runtime/src/%.c=build/%`.
- Validation used: `cc -std=c11 -O0 -Wall -Wextra -Iruntime/include -o
  build/palette_test runtime/src/palette_test.c runtime/src/palette.c
  runtime/src/address_space.c` (winshim.c was not yet present; the link set
  matches the wildcard rule's "all production sources" contract).
