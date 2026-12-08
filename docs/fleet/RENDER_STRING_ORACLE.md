# RENDER_STRING_ORACLE — string-tier ground truth vs the original renderer

Lane `glm2-render-string-oracle` (bench #26, relaunch r2). VERDICT: the REAL
1.14d Game.exe text chain runs **end to end** in the difftest Unicorn oracle
and its drawn surface is **byte-exact** with the landed render-path compose:
**12/12 strings EXACT x 2 seeds** over font16/8/exocet8/formal10/42/24/30
(build/glm2-render-string-oracle/string_probe_results.json; the mission's
>=8 covered with margin). Zero stub calls, touched set == ink set, seed-
deterministic. Predecessor proved the leaf; this lane drove the whole chain.

## The chain (every stage driven natively; RE'd this lane)

0x502320 DrawUnicodeText (thiscall ECX=wstr, EAX=x0; stack y,centerw,tables,
centered) -> 0x501a80 worker: per char getter -> 0x48-B cel ctx (ctx[0]
frame idx, +0x34 *[0x841d88] celinfo, +0x40 0=dir) -> 0x4f64b0(ctx,x,y,-1,5,
tables), pen += byte @[glyph+3] -> tail-call [[0x7c8cc0]+0x88] -> 0x6c85a0
GDI impl: 0x6001f0/0x601840 resolves ctx+0x3c = celinfo ptrs[ctx[0]], clip
vs [0x7c9138]/[0x7c913c] -> cdecl 0x6014c0 dispatcher: rows=(y<h)?y+1:h,
dst = [0x7c9154] + y*[0x7c9138] + x, ECX=frame EDX=dst -> [0x6e3688]
[celinfo[+8]] = 0x608540 blit (ret 0x24, RLE rows bottom-up, tables NULL).

## Font-object RE (0x502ef0 / 0x501690 / 0x501840)

Slot table: 14 slots x 20 B at 0x841da8..0x841ec0: {+0 celinfo ptr, +8 TBL
image, +0xc glyph table, +0x10 last-use tick (GetTickCount>>10, 600-tick
eviction)}. Globals: [0x841d88] current slot, [0x841da0] getter (default
0x501690; alt 0x501650 when DAT_00841ec6 && fontid != 13), [0x72dffc] font
id. Getter 0x501690: count = *(u16*)([slot+8]+8); binary search over 14-B
records at [slot+0xc] (code u16 @+0, advance byte @+3, frame idx u16 @+8);
miss -> records + 0x1b2 (record 27). Width 0x501840: 0x00FF = 3-wchar
escape; 0x000A newline. Celinfo {type@0==6, flags@+4 bit2, frameCount@+0x14,
ptrs@+0x18}; 0x517abb = lowbitidx+1; 0x6c8250 = 0 for drawmode 5 -> blit
tables NULL (plain-copy arm); 0x681a48 = __security_check_cookie.

## Staging (SeedState overrides; bytes only under build/)

Worker args y=h-1, centerw/tables/centered=0 — arg 4 MUST be zero (garbage
enabled centering). TEXT u16 @0x2A000000; TBL @0x2A001000; DC6 @0x2A002000;
celinfo+frame ptrs @0x2A030000 — must clear the largest DC6 (font42 =
136,926 B: at 0x2A020000 the sheet clobbered the table; every resolve
asserted). Globals: [0x7c8cc0]=0x74c4a8, [0x7c9138]=640 (pitch AND right
bound), [0x7c913c]=480, [0x7c9154]=surface (NOT cell width), [0x98a168]=0
clipL, [0x98a16c]=640 clipR, [0x8F03C8]=1; surface 640x48 @0x2B000000.

## Comparison (oracle dst vs landed compose; pitch 640; both seeds equal)

font16 CHAT COMMANDS 830px e8a4b84ec02ed7e9 | font16 /away\<reason\> 598
02f984ad63b58a10 | font8 CHAT HELP 541 ed9d1fa4342ca9ca | font8 /whoami 390
6322475d82548e02 | fontexocet8 CREATE 366 1fd8dd4a674af80d | fontexocet8
/whisper 468 f386765641f3ddd2 | fontformal10 JOIN BALL 466 b0ff938ca6d74d28
| fontformal10 LADDER 419 77ecf23aa02b8c5c | font42 /me too 2043
2d824ffa651cba12 | font24 NORMAL 971 94a5e544d88ef418 | font30 EXPERT 1315
ca2bb534b2b3d660 | font16 HELLO WORLD 42 779 1aa1c7ce4d9e2f6e.
Compose = pen advances by the TBL width byte, frame top-left at the
pen, transparent index 0, later glyphs overwrite; y = h-1 makes the
real baseline anchoring coincide (staged fonts are fixed-cell), so
EXACT == our font_raster/FONT_REAL_RENDER pins.

## Debug chronicle + honest scope

[0x7c9154] is the surface base (cell width staged -> dst ~= 0x392
fault); [0x7c9138] is pitch AND right bound; centered flag must be 0;
the blit's 16-callee closure must be in the ops cache; DC6/CEL_VA
overlap; px row r IS surface row r — the y0-r flip read as "+1 row".
Scope: mode 0xFF + drawmode 5 only (menu text, no gamma/palette
tables); no 0xFF escapes, no newline rows (0x72e000 line-height
unstaged); plain palette indices. Reuse: `python3
tests/glm_wave2/render_string_oracle_test.py` (5 tests; SKIP
degrades without staging; RUN_RENDER_STRING_EXTRACT=1 rebuilds the
ops cache).
