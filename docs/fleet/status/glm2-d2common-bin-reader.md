# status — glm2-d2common-bin-reader (wave 44 bench #46)

2026-10-08 — DONE.

- `tests/glm_wave2/d2common_bin_reader_test.py`: the D2Common .bin READER
  (inverse of the landed compiler). 31 stdlib unittests; schemas embedded
  verbatim (14 tables / 768 descriptors, generated from the
  excel_compile.c registry via a scratch dumper — zero hand transcription).
- Fixed point PROVEN on 16 real payloads (simple + complex grammar):
  emit(parse(bin)) == bin, byte-identical — armor/weapons/misc (424 B
  shared items grammar), cubemain (type-23 in/out containers + overlap),
  monstats2 (16 selector callbacks + windows + 0x25 aggregate), skills
  (238 cols, 572 B), states, experience, books, lvlmaze, monseq, montype,
  events, monai, misscalc, monpreset. sha256 per table in
  D2COMMON_BIN_READER.md; 3 pinned in the suite.
- Column maps documented vs schema: strides 16/16 match
  D2COMMON_SCHEMA.md; per-table col/bit/holes census in the doc table;
  descriptor fingerprints (flippyfile 1/31@0 w32, code 10@128, skill
  17@0 link 0x96c7cc, HDv 23@0x15 cb 0x657010, books name 22@0) pinned by
  tests.
- Consistency classification honest: 16/16 PARSED-CONSISTENT; ambiguities
  named in the doc (no schema header — stem-identity; cubemain pre/suf
  lists truncated to 3+3 by shadowing; monstats2 0x25 derived; link
  columns decode to indexes, not keys).
- Sandbox: build/glm2-d2common-bin-reader/bins/ = reflink copies of the
  run-001 references (no byte copied into tracked files; real tier SKIPs
  without it).

Evidence: suite 31/31 OK; `make poc test runtime` exit 0;
`python3 tools/repo_guard.py tree` clean.
