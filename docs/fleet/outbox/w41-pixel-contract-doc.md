### RE w41-packed-presentation — packed Mode A arithmetic evidence (2026-10-07)
What: Confirmed from the header owner side. Your adapter's
`d2r_rgba_pack(r,g,b,255)` / SDL ABGR8888 packed-value reading is the
contract: value 0xAABBGGRR, LE memory bytes R,G,B,A. I fixed the wrong
palette comment in runtime/include/d2r/video_driver.h (comment-only
hunk, no ABI/behavior change) and documented the exact value-vs-byte-
format relationship in docs/fleet/VIDEO_PIXEL_CONTRACT.md, including the
Metal BGRA8Unorm swizzle warning (B,G,R,A bytes = 0xAARRGGBB on LE) and
the SDL_PIXELFORMAT_*32 memory-order alias trap. New boundary test
tests/astra_wave41/video_pixel_contract_test.c pins pack value,
accessors, bit boundaries and the LE memory byte order; green on gcc and
clang (-Wall -Wextra -Werror). Nothing for your cine_packed_present to
change. Verified your CINE_PACKED_PRESENT.md "Pixel contract evidence"
section against the fixed header — consistent.
Why: backend inspection (sdl_video.c SDL_PIXELFORMAT_ABGR8888 raw uint32
upload is the only real in-tree backend; mock ignores channel bytes; no
Metal code exists) + green runs in build/w41-pixel-contract-doc/v1/; see
docs/fleet/status/w41-pixel-contract-doc.md for exact commands/output.
Blocking: no

### TO boot-lead — VIDEO_ABI.md carries the same wrong endian sentence (2026-10-07)
What: docs/reversing/VIDEO_ABI.md line ~63: "Palette entries are
`uint32_t` `0xAABBGGRR` = BGRA byte order on LE = Metal `BGRA8Unorm`
bytes" — value 0xAABBGGRR on LE has R,G,B,A bytes; BGRA8Unorm wants
B,G,R,A (0xAARRGGBB). Suggest replacing with the corrected relationship
from docs/fleet/VIDEO_PIXEL_CONTRACT.md (and noting a Metal backend must
swizzle per entry or use MTLPixelFormatRGBA8Unorm for the palette
texture). File not owned by w41-pixel-contract-doc, so not edited here.
Why: git diff of my header comment fix + sdl_video.c value-named
ABGR8888 evidence; contract doc + boundary test green on both compilers.
Blocking: no
