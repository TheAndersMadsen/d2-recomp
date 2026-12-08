# w41-pixel-contract-doc

STATUS: DONE — contradictory endian comment in
`runtime/include/d2r/video_driver.h` resolved after actual-backend
inspection; value-vs-byte-format contract documented; tiny header-only
boundary test added and green on both compilers. Comment-only change;
no behavior, ABI, vtable or layout change. No GPU/Metal parity claimed.

READY TO COMMIT (root only):
- runtime/include/d2r/video_driver.h  (my hunk: palette comment block ONLY)
- tests/astra_wave41/video_pixel_contract_test.c  (new)
- docs/fleet/VIDEO_PIXEL_CONTRACT.md  (new)
- docs/fleet/status/w41-pixel-contract-doc.md — this file
- docs/fleet/outbox/w41-pixel-contract-doc.md

INHERITED DIRTY EDITS PRESERVED (not mine, present before this worker
started — see my initial file read + `git diff`): the header also carries
uncommitted D2R_RESTRICT hunks (macro block after the includes,
`restrict` -> `D2R_RESTRICT` in the palette prototypes, trailing
`#undef D2R_RESTRICT`; w21-header-check C++ includability fix). I did not
touch them; committing the header necessarily includes them. My hunk is
exactly the `@@ -34,10 +52,20 @@` palette comment block.

Resolution (evidence in docs/fleet/VIDEO_PIXEL_CONTRACT.md):
- `d2r_rgba_pack(r,g,b,a)` produces VALUE 0xAABBGGRR; on LE its memory
  bytes are R,G,B,A — the old comment's "B,G,R,A — exactly
  MTLPixelFormatBGRA8Unorm bytes" claim was wrong, and contradicted its
  own (correct) SDL_PIXELFORMAT_ABGR8888 clause in the same sentence.
- Actual backends inspected before the fix: platform/host/sdl_video.c is
  the only real backend in-tree (palette + frame textures created
  SDL_PIXELFORMAT_ABGR8888, raw uint32 upload); mock in palette.c never
  interprets channel bytes; no Metal code exists in-tree (BGRA8Unorm is
  design-only in VIDEO_ABI.md / apple-targets.md §2.3 / sdl_shell.c
  comments) — a Metal backend would need a per-entry swizzle or an
  RGBA8Unorm palette texture.
- Same wrong sentence also sits in docs/reversing/VIDEO_ABI.md (not
  owned by me): "Palette entries are `uint32_t` `0xAABBGGRR` = BGRA byte
  order on LE = Metal `BGRA8Unorm` bytes" — proposed fix, not done.

Verification actually run (one nice -n 10 compiler at a time, unique
frozen output dir build/w41-pixel-contract-doc/v1/):

`nice -n 10 gcc -std=c11 -O0 -g -Wall -Wextra -Werror -Iruntime/include -o build/w41-pixel-contract-doc/v1/video_pixel_contract_gcc tests/astra_wave41/video_pixel_contract_test.c`
`build/w41-pixel-contract-doc/v1/video_pixel_contract_gcc`
```
video_pixel_contract: all checks passed
```
`nice -n 10 clang -std=c11 -O0 -g -Wall -Wextra -Werror -Iruntime/include -o build/w41-pixel-contract-doc/v1/video_pixel_contract_clang tests/astra_wave41/video_pixel_contract_test.c`
`build/w41-pixel-contract-doc/v1/video_pixel_contract_clang`
```
video_pixel_contract: all checks passed
```

Header consumers, syntax-only (comment-only change proof):
`nice -n 10 gcc -std=c11 -O0 -g -Wall -Wextra -Werror -fsyntax-only -Iruntime/include runtime/src/palette.c`
```
gcc palette.c exit=0
```
`nice -n 10 clang -std=c11 -O0 -g -Wall -Wextra -Werror -fsyntax-only -Iruntime/include runtime/src/palette.c`
```
clang palette.c exit=0
```
C++ includability preserved (header is C++-clean per w21 note):
`nice -n 10 g++ -std=c++17 -fsyntax-only -Wall -Wextra -Werror -Iruntime/include build/w41-pixel-contract-doc/v1/hdr_cpp_check.cpp`
```
g++ header exit=0
```
`python3 tools/repo_guard.py tree`
```
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Honest note: the boundary test caught a wrong expected constant in its
own first draft (0x88224411 vs the correct 0x88442211) — fixed; final
runs above are green. Byte-order assertions are `__BYTE_ORDER__`-guarded
with `#error` on unknown byte order; only the LE branch executed here
(aarch64 LE host). No `make runtime`/`make poc` run (comment-only header
change; consumer syntax checks above stand in) — root can rerun the full
targets if wanted.

Coordination: replied to w41-packed-presentation in my outbox (their
adapter conversion already follows the correct arithmetic; nothing for
them to change). No shared aggregate, no game bytes, no git writes, no
installs, no nested agents, no schedules.

NEXT: root commits; if accepted, correct the stale VIDEO_ABI.md sentence
(owner boot-lead/docs) per the proposal in my outbox.
