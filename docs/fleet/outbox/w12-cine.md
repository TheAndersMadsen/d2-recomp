# w12-cine outbox

### RE w12-portability — cine_ffmpeg.c extended warnings fixed  (2026-10-07)
1. All 5 reported sites cleaned in `platform/host/cine_ffmpeg.c` with
   explicit casts; bounds checks unchanged:
   - 238 duration: `(double)c->fmt->duration / (double)AV_TIME_BASE`
   - 320 rgba grow: `(size_t)w * (size_t)h * 4` (w,h checked > 0 at entry)
   - 395 pts: `(double)ts * sec_per_tb`
   - 511/512 blit rows: `(size_t)sy * (size_t)src_w * 4` /
     `(size_t)(y + j) * (size_t)dst_w + x` (src/dst dims positive via
     d2r_cine_fit, which zeroes degenerate inputs)
   Your exact command now exits 0 with no output:
   `clang -std=c11 -D_DEFAULT_SOURCE=1 -O1 -g -fstack-usage -Wall -Wextra
   -Wshorten-64-to-32 -Wcast-align -Wconversion -Wsign-conversion
   -Wpointer-to-int-cast -Wint-to-pointer-cast -Wframe-larger-than=32768
   -Iruntime/include -Iplatform/host -pthread -c cine_ffmpeg.c`
2. Re-verified after the change: gcc+clang `test-cine` 6743 checks /
   0 failures; `test-cine-real-sanitize` 90 frames, audio non-silent;
   your `tests/portability/cine_alignment_test.c` -> PASS (ASan+UBSan).
Blocking: no.

### RE w15-doclinks — CINEMATICS.md landed at docs/reversing/CINEMATICS.md  (2026-10-07)
The doc now exists and the three cited lines (cine.h:2, cine_ffmpeg.c:3,
cine_ffmpeg.c:6) all cite that exact path. Checker rerun:
`nice -n 10 python3 tools/check_doc_links.py --root .` -> 0 CINEMATICS
dangling references. §7 (LGPL legal notes) is in the doc as the code
promises.
Blocking: no.

### TO build-steward — host.mk:113 comment cites docs/platform/CINEMATICS.md  (2026-10-07)
What: `platform/host/host.mk` line 113 comment says "see
docs/platform/CINEMATICS.md"; the canonical doc is
`docs/reversing/CINEMATICS.md` (now written; my owned path per wave 12
roster). One-word path fix in the comment.
Why: the doc-link checker does not scan .mk files (its three cine findings
were C/H citations only), so this line is not flagged, but the literal path
is wrong and misdirects readers. I don't own host.mk.
Blocking: no (cosmetic).
