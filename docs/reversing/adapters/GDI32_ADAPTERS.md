# GDI32 dispatcher adapters

`d2r_register_gdi32()` (`runtime/src/gdi32_adapters.c`,
`runtime/include/d2r/gdi32_adapters.h`) registers a guest-ABI adapter for each
of the 23 GDI32 imports observed in 1.14b `Game.exe`, using
`d2r_register_shim()`. The bodies are the headless GDI model already in
`user32shim.c` ([USER32.md](../USER32.md)); this module only decodes the x86
`__stdcall` argument dwords the dispatcher passes (`args[i]` is guest
`[ESP+4+4i]`) and forwards them. It adds no rendering and no host window.

**What is and is not claimed.** All 23 names are registered and each is
called through a synthetic PE import table in the focused test. That is
registration plus the behavior listed below, nothing more. No real
`Game.exe` code, CRT start-up or menu has run through these adapters; GDI32 is
one of several DLLs the boot slice needs, and USER32/KERNEL32 adapters are
separate work. `GetDC`/`ReleaseDC` are USER32 imports and are not registered
here.

## Registration contract

1. `d2r_dispatch_init(mem, ...)` first. `d2r_register_gdi32()` returns `-1`
   and registers nothing if the dispatcher has no arena.
2. Call it while guest threads are quiescent, before guest execution
   (`dispatch.h`: registration is not synchronized with guest calls). A second
   call replaces the same registrations.
3. It also calls `d2r_user32_set_memory()` with the dispatcher arena. Raw
   `StretchBlt` needs that arena for DIB pixel copies and screen-present
   publication.
4. Install `g_d2r_import_contracts` (`d2r_dispatch_set_contracts`) as usual.
   Each adapter is registered as stdcall with `nargs = stack_bytes / 4`
   taken from `metadata/win32-import-contracts.json`; the dispatcher then
   traps on any disagreement and pops exactly `stack_bytes`.

`d2r_gdi32_adapter_count()` / `d2r_gdi32_adapter_at()` expose the table so a
checker can compare it with the catalogue and the boot import list.

## ABI decoding

| Import | Dwords | Decoding notes |
| --- | --- | --- |
| `CreateBitmap` | 5 | width/height signed; planes, bpp, bits pointer ignored by the model |
| `CreateCompatibleBitmap` | 3 | cx, cy signed (negative fails) |
| `CreateCompatibleDC` | 1 | `0` makes a memory DC; unknown non-zero handle fails |
| `CreateDCA` | 4 | four guest pointers, not read |
| `CreateDIBSection` | 6 | `ppvBits` is a **guest address of a dword**; the pixel address is stored there and the dword is cleared on every failure where it is writable |
| `CreateFontA` | 14 | 56 stack bytes; metrics and face name are not modeled |
| `CreatePalette` / `SetPaletteEntries` | 1 / 4 | `LOGPALETTE`: version WORD `0x0300` at +0, count WORD at +2, four-byte entries; count clamps before the guest read |
| `DeleteDC`, `DeleteObject` | 1 | BOOL in EAX; selected objects and stock objects are not deleted |
| `GdiFlush`, `GdiSetBatchLimit` | 0 / 1 | flush is immediate TRUE; limit returns the previous value, `0` stores `1` |
| `GetCharWidthA` | 4 | `lpBuffer` is `LPINT`: **32-bit INT elements**, 8 px each, range at most 4096 |
| `GetPixel` | 3 | model returns black |
| `GetStockObject` | 1 | index is `int`; out of range returns 0 |
| `RealizePalette` | 1 | returns 0 (no system palette) |
| `SelectObject` / `SelectPalette` | 2 / 3 | returns the previous object; `bForceBkgd` is ignored |
| `SetBkColor`, `SetTextColor`, `SetBkMode` | 2 | return the previous value; unknown DC gives `CLR_INVALID` or 0 |
| `SetDIBColorTable` | 4 | `RGBQUAD` B,G,R,reserved; updates the DIB selected in the DC |
| `StretchBlt` | 11 | 44 bytes; positive-scale `SRCCOPY` only, other ROPs or non-positive sizes return FALSE |

The return value lands in EAX. No adapter sets `GetLastError`.

## Behavior exercised by the test

`tests/claude_wave4/gdi32_adapter_test.c` builds a synthetic PE importing the
23 names, a hand-written lifted trampoline (push args right to left, push the
return address, `CALLIND` through the IAT slot), and the real dispatcher,
`user32shim.c` and arena. Every call checks ESP is identical before and after,
and the contract table it installs is transcribed independently of the
adapter table. Cases:

- stock objects, DC colors/background mode, batch limit, `CreateDCA`/`DeleteDC`;
- compatible-DC object restore: select font/bitmap into a memory DC, previous
  stock handles returned, selected objects undeletable, bitmap in one memory DC
  only, restore and delete, delete after the DC is gone;
- palettes: version/count validation, clamp before the guest read (the buffer
  ends exactly at the mapping end), `SelectPalette` round trip;
- `GetCharWidthA`: 32-bit stride, no overrun, rejection of reversed ranges,
  oversized ranges and buffers crossing the mapping end;
- 8 bpp top-down DIB with an initial table; `SetDIBColorTable` partial update,
  clamp at index 250 (10 requested, 6 stored, read ends at the mapping end),
  rejection of start ≥ 256, zero/NULL/unmapped input and non-DIB DCs, 256-entry
  clamp; present metadata (`dib`, `bits_addr`, size, stride, `top_down`, palette
  bytes, `palette_version`, `present_seq`/`present_count`);
- `StretchBlt` 8 bpp top-down → 32 bpp bottom-up with offsets, and a 2x scaled
  clipped blit into a top-down DIB, comparing exact `0x00RRGGBB` pixels;
  rejected ROP / zero / mirrored / unknown DC;
- DIB strides for 8/16/24/32 bpp and 12 header failures (cleared `ppvBits`),
  unmapped output pointer, unmapped header, truncated 8 bpp palette;
- every import name called at least once; dispatcher `shim_calls` equals the
  calls made, `unresolved == 0`, and no guest-memory or CPU traps.

Mutation spot checks (swapping `StretchBlt` source offsets, `GetPixel`
`nargs`, `SetDIBColorTable` argument order, `GetCharWidthA` buffer index) each
made the test fail.

## Limits

- The `StretchBlt` raw model prints a one-time stderr note when the destination
  is a screen DC rather than a 32 bpp DIB (the present-info path); the test
  triggers it on purpose.
- Palette introspection can initialize an empty present record only at
  sequence zero. After a present, palette updates refresh the current DIB;
  a different or offscreen DIB needs a screen/window blit to replace it.
- `CreateDIBSection` rejects `DIB_PAL_COLORS`, file sections, offsets, extended
  headers and non-`BI_RGB`; pixel memory is never reclaimed (USER32.md).
- These adapters do not make any claim about real game GDI usage patterns
  (1.14b drawing path, palette realization or window composition); that needs
  the CRT-to-menu run.

## Verify

```sh
SRC="tests/claude_wave4/gdi32_adapter_test.c runtime/src/gdi32_adapters.c runtime/src/user32shim.c runtime/src/dispatch.c runtime/src/cpu.c runtime/src/pe_image.c runtime/src/address_space.c"
mkdir -p build/claude-wave4/gdi32
cc -std=c11 -O2 -g -Wall -Wextra -Werror -Iruntime/include -pthread $SRC -o build/claude-wave4/gdi32/gdi32_adapter_test
./build/claude-wave4/gdi32/gdi32_adapter_test
cc -std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -Iruntime/include -pthread $SRC -o build/claude-wave4/gdi32/gdi32_adapter_sanitize
ASAN_OPTIONS=detect_leaks=1:abort_on_error=1 UBSAN_OPTIONS=halt_on_error=1 ./build/claude-wave4/gdi32/gdi32_adapter_sanitize
# catalogue cross-check
./build/claude-wave4/gdi32/gdi32_adapter_test --dump | sort > build/claude-wave4/gdi32/adapters.txt
python3 -I -c "import json;[print(c['symbol'],c['stack_bytes']) for c in json.load(open('metadata/win32-import-contracts.json'))['contracts'] if c['dll']=='gdi32.dll']" | sort | diff - build/claude-wave4/gdi32/adapters.txt
```

`-Wpedantic` is not used: `d2r/cpu.h` declares `__int128`.
