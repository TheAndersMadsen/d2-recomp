# d2r_view native-archive acceptance

Scope: `d2r_view --mpq-dir` reads assets from real `.mpq` archives through the
committed native reader (`runtime/src/mpq.c`, commit d7b04c0) instead of an
extracted directory. This document records what that path was checked
against. Usage, tile/anchor/palette rules and the directory-mode checks stay
in [../platform/ASSET_VIEW.md](../platform/ASSET_VIEW.md). The viewer
composes the LoD backdrop and animated logo only: no buttons, no navigation,
no game execution, and nothing here claims the original game draws the scene
this way.

## What changed in the viewer

| Item | Before | Now |
| --- | --- | --- |
| Archive error from a lookup | Every failure printed "not found" | Non-`NOT_FOUND` errors stop the search, print `NAME: <mpq error>`, and the caller says "unreadable (archive error above)" |
| Mount failure text | Always "archive i/o error" | The real code from `d2r_mpq_stack_push` (e.g. "no MPQ header found") |
| Over-long names | Copied with `snprintf` (could truncate to a different file) | Rejected when >= 512 bytes with "rejected: name too long (max 511 bytes)"; candidate buffers hold the 12-byte prefix |
| Unreadable directory file | Silent NULL ("not found") | Reported as `cannot read PATH` |
| Archive priority | Fixed viewer order, matched case-sensitively (`Patch_D2.mpq`, `D2Data.mpq`, `D2Char.mpq`, `D2Exp.mpq` all fell to rank 15, so the order was whatever `readdir` returned) | Same order, matched with locale-independent ASCII case folding on the file name, compared in place (no truncating copy); `--mpq-priority patch\|base` (default `patch`) works for every spelling |
| Read evidence | None | `--trace-assets` prints `asset NAME size=N crc32=HEX` per successful read |

Ranks come from substrings of the archive file name, ignoring ASCII case:
`patch` 40, `exp` 30, `char` 20, `data` 10, anything else 15. Higher rank
wins a lookup. So the default order is patch > d2exp > d2char > other
archives (music, speech, video; rank 15) > d2data. Note that rank 15 is
*above* d2data. This is the viewer's policy only; whether Storm searches
those archives in this order has not been checked.

`--mpq-priority base` gives the patch archive rank 5, below every other
archive. It exists to compare the two copies of a file, not to select a game
behavior.

## Cause of the earlier `rle overrun`

The first native run failed on frame 1 of `gameselectscreenEXP.dc6` with
`rle overrun`. The C and Python readers returned identical bytes, so the
reader was not the problem. The candidate `priv/game/1.14d/patch_d2.mpq`
(mtime 08:55) predates the Python partial-word/CRC fix (d7b04c0); its copy of
that file was corrupt.

`tools/intake.py` was re-run into `build/claude-wave4/asset_view/intake/`
(not over `priv/`). The fresh `patch_d2.mpq` has a different SHA-256 from the
stale one (`410e37ac...` vs `918ab736...`); its menu background member is
byte-identical to the `d2exp.mpq` copy, and the viewer renders it. Running
the viewer against the stale `priv/` directory still fails the same way:

    d2r_view: asset data\global\ui\frontend\gameselectscreenexp.dc6 size=488892 crc32=49128b2b
    d2r_view: frame 1 decode failed: rle overrun

DC6 decoding semantics were not changed. The intake report stays
`incomplete` (rc 2, 210 uncertain targets from undecoded delta terminals), so
the fresh `patch_d2.mpq` is still a candidate, not a verified 1.14d archive.
`priv/game/1.14d/patch_d2.mpq` should be replaced by the rebuilt one after
root review.

## Acceptance test

    python3 -I tests/claude_wave4/menu_native_archive_test.py
        [--out DIR] [--archives DIR] [--no-real]

Part 1 uses synthetic assets only (own DC6 encoder, tiny archives from
`tools/mpq.py`; one member zlib-compressed). It checks directory vs archive
source, patch vs base priority, trace CRCs, and the error paths, with the
viewer built under ASan/UBSan (`-fno-sanitize-recover=all`) and leak
checking. Two groups target specific bugs:

* Ranking: `patch_d2.mpq`, `Patch_D2.mpq` and `PATCH_D2.MPQ` are each
  mounted over a `d2char` copy and over a `d2data` copy of the background,
  in both priority modes, plus a retail-cased set (`D2Data`, `D2Char`,
  `D2Exp`, `Patch_D2`, `D2Speech`). Every copy differs, so the trace CRC
  names the archive that won; the mount log ranks are checked too.
  A 242-byte archive name ending in `patch_d2.mpq` must also rank 40 above
  `d2char`, guarding against a fixed-size copy of the archive name.
* Long names: the archive holds a member named by 511 `x` bytes. That name
  must resolve (positive control) and a 600-byte name must be rejected
  rather than truncated onto it.

`--viewer-src FILE` builds another `asset_view.c` for negative controls. A
mutant with case-sensitive matching fails 10 ranking checks, and a mutant
that truncates names with `snprintf` fails the long-name check. Part 2 needs a private
candidate directory (default `build/claude-wave4/asset_view/intake`; skipped
if absent). It compares, pixel for pixel across 800x600:

* the viewer's output at `--frames 1` and `--frames 30` (animated frame 29)
  with a Python composition of bytes read by the Python reader
  (`tools/mpq.py`, the viewer's assumed order for the four main archives)
  and decoded by `tools/celview.py`;
* the trace size/CRC-32 of the palette and the five menu assets with
  `zlib.crc32` of the Python-read bytes;
* `data\global\items\invrVex.dc6`, a real file that differs between
  `patch_d2.mpq` (687 bytes) and the base archives (688 bytes), in both
  priority modes.

Only the requested members are read; nothing is extracted to disk. The
Python reader loads the whole archive into memory (about 0.8 GB for patch,
d2exp and d2data) and cannot decode some masks (0x41 huffman+ADPCM), which
the menu does not use.

Palette handling matches the viewer contract: `pal.dat` entries are BGR,
index 0 is transparent in blits and shows palette entry 0 elsewhere. Menu
placement is `top_left = (400 + ox, 118 + oy - h + 1)` for each logo half;
the real offsets used are printed by the test. A native menu screenshot at
frame 1 is also byte-identical to the directory-mode capture of
`build/assets` (extracted from the same archives).

Derived images are written under `build/claude-wave4/` (ignored). No Blizzard
bytes are tracked.

## Not established

* That patch_d2.mpq from `tools/intake.py` equals a genuine 1.14d patch
  archive (delta terminals are still undecoded).
* Equality for files other than the six menu assets and `invrVex.dc6`, and
  for codecs the menu does not use (sound, video, `d2char`).
* The original runtime's palette selection, logo anchor, or draw order.
* Any Metal/Apple behavior; the capture is the SDL3 offscreen renderer
  (`render backend 'opengl'`, SDL 3.4.x on Linux).
* Direct DCC viewing from archives beyond the lookup path (the trace works
  for any asset; only DC6 pixels were compared).
