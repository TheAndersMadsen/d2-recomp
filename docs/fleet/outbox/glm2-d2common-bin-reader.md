# outbox — glm2-d2common-bin-reader (wave 44 bench #46)

FILES:
- tests/glm_wave2/d2common_bin_reader_test.py (new — the reader + 31 tests;
  14 embedded schemas / 768 descriptors generated from the excel_compile.c
  registry, zero hand transcription)
- docs/fleet/D2COMMON_BIN_READER.md (new, 70 lines — contract + per-table
  evidence + named ambiguities)
- docs/fleet/status/glm2-d2common-bin-reader.md (new)
- docs/fleet/outbox/glm2-d2common-bin-reader.md (this file)
- build/glm2-d2common-bin-reader/** (gitignored lane dir: reflink-copied
  reference bins, schema_dump.c + schemas.json scratch, no game bytes in
  tracked files)

VERIFY:
- python3 tests/glm_wave2/d2common_bin_reader_test.py
  -> Ran 31 tests in 1.080s / OK, plus the real-tier fixed-point table:

  armor        rows=  202 stride=424 FIXED-POINT sha256:25dd0a0080b8bf7c
  weapons      rows=  306 stride=424 FIXED-POINT sha256:70f6677a8b2c0197
  misc         rows=  151 stride=424 FIXED-POINT sha256:4c0b0e6c2f888847
  cubemain     rows=  151 stride=328 FIXED-POINT sha256:a907396dc4c5e20e
  monstats2    rows=  609 stride=308 FIXED-POINT sha256:9d605ca4a2039ce9
  skills       rows=  357 stride=572 FIXED-POINT sha256:0b57ba62b6b5c74b
  states       rows=  185 stride= 60 FIXED-POINT sha256:534886c9d4022928
  experience   rows=  101 stride= 32 FIXED-POINT sha256:2cffe98258e40e45
  books        rows=    3 stride= 32 FIXED-POINT sha256:1f50356b5340ecfd
  lvlmaze      rows=   81 stride= 28 FIXED-POINT sha256:4da089a98d38235a
  monseq       rows= 1010 stride=  6 FIXED-POINT sha256:09fae7cb918e426b
  montype      rows=   59 stride= 12 FIXED-POINT sha256:81c4732b29d441a6
  events       rows=   13 stride=  2 FIXED-POINT sha256:a5752635f978bbba
  monai        rows=  148 stride=  2 FIXED-POINT sha256:0c4c75bda2029730
  misscalc     rows=   43 stride=  4 FIXED-POINT sha256:c19cdc632ae9fb97
  monpreset    rows=  229 stride=  4 FIXED-POINT sha256:a61f484c591d4e76

  (each line = emit(parse(real_bin)) byte-identical + canonical-padding /
  zero-hole / unowned-bit checks clean; sha256 of re-emitted == input)
- make poc test runtime -> exit 0; excel tail:
  "units: 75 checks, 0 failures / ACCEPTANCE 36/36 bit-exact /
  excel_compile: 75 checks, 0 failures"
- python3 tools/repo_guard.py tree -> "clean — no Blizzard binaries/assets
  tracked (0 violations)"

STATUS: done. Evidence bar met and exceeded: 16 tables parsed (>=6 asked),
row counts + column maps documented vs schema (strides 16/16 match
D2COMMON_SCHEMA.md, census count axis holds, fingerprints pinned), the
fixed point holds on 16/16 (>=4 asked) INCLUDING all three type-23-carrying
tables (cubemain, monstats2, monpreset) — no table left in an ambiguous
class; the ambiguities that DO exist are format-level and named in the doc
(stem identity, pre/suf list truncation, derived aggregate, index-vs-key).

PROPOSALS:
1. tests/glm_wave2 convention note: this suite is standalone (no make
   wildcard) per the wave-44 root convention; its runnable contract is the
   reproduce line in D2COMMON_BIN_READER.md. No Makefile change requested.
2. docs/fleet/EXCEL_COMPILE.md addendum idea (owner lane terminal; root
   call): the reader-side byte-ownership model is the exact mirror of the
   compiler's write order — cubemain output containers are 58/84 shadowed
   by plain columns, monstats2 windows/aggregate live outside descriptor
   spans. Worth a cross-reference so future schema work starts from the
   ownership map, not just the descriptor list.
3. None in files I don't own otherwise.

NEXT: key-resolution tier — embed the recovered linker pools (the
harness's POOL_SRC + fixed pools) so link-backed columns (13/15/17/19/20/
21/22/25) decode to KEYS ("sor", state names, treasure classes), making
parsed rows directly diffable against future txt edits; then the
bin->txt->bin round trip against the compiler's own txt output. Remaining
20 schema tables are mechanical to add (same dumper path) if a consumer
appears.
