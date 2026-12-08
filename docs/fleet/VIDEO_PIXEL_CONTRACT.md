# d2r pixel contract — packed palette value vs memory byte format

Owner: w41-pixel-contract-doc (wave 41, 2026-10-07). Canonical source:
`runtime/include/d2r/video_driver.h` (palette comment block) and the
`d2r_rgba_pack` / `d2r_rgba_{r,g,b,a}` static inline helpers defined there.
This doc records the exact value-vs-byte-format relationship and the
correction of the contradictory endian comment. Comment-only change; no
behavior, ABI or layout change anywhere.

## The contract

Palette entries (`d2r_palette.c[256]`) and the 32-bit Mode A shadow are
**values**, endian-independent:

```
c = 0xAABBGGRR
  r = (c      ) & 0xFF    (bits  0-7)
  g = (c >>  8) & 0xFF    (bits  8-15)
  b = (c >> 16) & 0xFF    (bits 16-23)
  a = (c >> 24) & 0xFF    (bits 24-31)
```

`d2r_rgba_pack(r, g, b, a)` builds that value; the four accessors read it
back. No code may assume anything beyond this value mapping.

## Value vs memory bytes vs API format names

On a **little-endian** host, one `uint32_t` value `0xAABBGGRR` sits in
memory as bytes `R,G,B,A` (least significant byte at the lowest address):

| representation                                    | byte sequence | 32-bit value on LE |
|---------------------------------------------------|---------------|--------------------|
| this contract (`d2r_rgba_pack`)                    | R,G,B,A       | `0xAABBGGRR`       |
| SDL3 `SDL_PIXELFORMAT_ABGR8888` (packed VALUE name)| R,G,B,A       | `0xAABBGGRR`       |
| SDL3 `SDL_PIXELFORMAT_*32` aliases (MEMORY order)  | — do not use here; `ABGR32` resolves to `RGBA8888` on LE and is a different layout | |
| `MTLPixelFormatBGRA8Unorm`                         | B,G,R,A       | `0xAARRGGBB`       |

Two consequences, both about naming only:

1. SDL3's `SDL_PIXELFORMAT_ABGR8888` is the **same layout** as this
   contract: SDL3 names 8888 packed formats by packed value, and
   `ABGR8888` names value `0xAABBGGRR`. Same docs/platform/HOST.md §
   "Texture format" statement.
2. `MTLPixelFormatBGRA8Unorm` is the **opposite byte order** (its bytes
   are B,G,R,A, packed value `0xAARRGGBB` on LE). A backend that targets
   it must convert or swizzle per entry (or declare the palette texture
   as `MTLPixelFormatRGBA8Unorm`, which matches R,G,B,A bytes); copying
   a `d2r_palette`/shadow array raw would trade red and blue. No GPU/Metal
   parity is claimed or verified by this doc — Metal exists only as design
   notes (`docs/reversing/VIDEO_ABI.md`, `docs/research/apple-targets.md`
   §2.3, comments in `platform/shell/sdl_shell.c`); there is no Metal
   backend code in-tree.

## In-tree consumers (inspected 2026-10-07, before the comment fix)

- `platform/host/sdl_video.c` — the only real backend in-tree. Creates
  frame textures and the 256x1 palette texture with
  `SDL_PIXELFORMAT_ABGR8888` (`sdl_create_surface`, `sdl_set_palette`)
  and uploads the raw `uint32_t` arrays (`SDL_UpdateTexture`); on the LE
  host those bytes are R,G,B,A, matching the value contract exactly. Its
  file comment already stated the value-naming fact correctly.
- `runtime/src/palette.c` — `d2r_palette_apply_row/rect` move the values
  unmodified through the LUT; the mock backend counts calls and never
  interprets channel bytes.
- `runtime/src/d2gfx_driver.c` (`s_set_palette`), `platform/host/gdi_host_bridge.c`,
  `runtime/src/d2pal.c` — build entries via `d2r_rgba_pack(r,g,b,0xFF)`;
  `platform/host/host_main.c`, `platform/apple/display_check.c` likewise
  consume/produce the same value layout.
- Consumers of the raw packed value for output (e.g. PPM writes) unpack
  via `d2r_rgba_{r,g,b,a}` and serialize per byte themselves.

## Correction record

`runtime/include/d2r/video_driver.h`'s palette comment previously read:

> On the little-endian Apple targets that is the memory byte order
> B,G,R,A — exactly MTLPixelFormatBGRA8Unorm bytes, and the same value
> SDL3 calls SDL_PIXELFORMAT_ABGR8888 on LE hosts.

The two claims contradict each other: value `0xAABBGGRR` on LE has memory
bytes R,G,B,A (which is `SDL_PIXELFORMAT_ABGR8888`), not B,G,R,A
(`BGRA8Unorm`). The correct part (SDL naming) was kept, the wrong byte-
order claim replaced with the table above plus the Metal swizzle warning.
First flagged by w39 (`docs/fleet/outbox/w39-graphics-lock-path.md`,
"Pixel contract comment needs separate correction") and independently by
w41-packed-presentation (`docs/fleet/CINE_PACKED_PRESENT.md` § "Pixel
contract evidence", whose adapter conversion `BGR0/RGB0 -> d2r_rgba_pack`
follows the arithmetic, not the old comment). Change scope: that one
comment block; no symbol, layout, vtable or behavior change.

Note: `docs/reversing/VIDEO_ABI.md` still carries the same wrong sentence
("Palette entries are `uint32_t` `0xAABBGGRR` = BGRA byte order on LE =
Metal `BGRA8Unorm` bytes"); correcting it is proposed, not done here (not
owned by this worker).

## Boundary test

`tests/astra_wave41/video_pixel_contract_test.c` (header-only, no GPU)
pins, with four distinct channel values plus extremes:

- pack value: `d2r_rgba_pack(0x11,0x22,0x44,0x88) == 0x88224411`;
- all four accessors on packed values and extremes;
- bit-position boundaries (each channel shifted into its own byte);
- the **memory byte order** of one entry via `memcpy` (R,G,B,A on LE;
  A,B,G,R on BE; `#error` on unknown byte order) — the assertion the
  corrected comment must satisfy, previously untested anywhere.

Verify (also recorded in `docs/fleet/status/w41-pixel-contract-doc.md`):

```sh
nice -n 10 gcc   -std=c11 -O0 -g -Wall -Wextra -Werror -Iruntime/include \
  -o build/w41-pixel-contract-doc/v1/video_pixel_contract_gcc \
  tests/astra_wave41/video_pixel_contract_test.c
build/w41-pixel-contract-doc/v1/video_pixel_contract_gcc
nice -n 10 clang -std=c11 -O0 -g -Wall -Wextra -Werror -Iruntime/include \
  -o build/w41-pixel-contract-doc/v1/video_pixel_contract_clang \
  tests/astra_wave41/video_pixel_contract_test.c
build/w41-pixel-contract-doc/v1/video_pixel_contract_clang
```
