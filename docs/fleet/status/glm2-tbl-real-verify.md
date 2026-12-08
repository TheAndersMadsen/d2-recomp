# glm2-tbl-real-verify status (wave 44)

Current task: DONE — real-MPQ string-TBL verification of
`runtime/src/tbl.c` (TEXT_STACK's recorded gap). See
`docs/fleet/TBL_REAL_VERIFY.md` for the full evidence.

## Done (2026-10-08, run-001)

- Sampled the COMPLETE lng-TBL universe in scope: 29 files / 4.13 MiB
  from d2data + d2exp (staged 1.14b tomes) and the 1.14d patch_d2
  (budget: 40 files / 10 MiB; nothing skipped). Font `.tbl` excluded
  (different format, own lane).
- Reader compiles via the documented standalone pattern, gcc+clang
  `-Wall -Wextra -Werror -pedantic`, 612-check authored suite green;
  own C harness (build artifact) drives `d2r_tbl_open/_at/_lookup` over
  every real file.
- CONFIRMED: 27/29 open; 60,809/60,809 records self-consistent through
  `Indices`/`#N` (`idx_miss == 0`).
- REFUTED: sdbm hash-path lookup 0/57,174 named records on real files.
  Node "HashValue" is actually the HOME SLOT (< hash_size always);
  true key hash unidentified after ~200 black-box candidates + GF(5393)
  Gaussian exclusion of Z-linear folds.
- REFUTED: header u16 CRC is none of 105 standard candidates (CRC-16
  family, CRC32/Adler halves, sums, sdbm/MPQ-crypt hashes) over 7
  byte-ranges. Stays opaque metadata.
- Rejections classified: patch_d2 ITA/JPN patchstring.tbl each carry
  exactly ONE active node with an out-of-range KeyOffset (damaged 1.14d
  repack payload, matching the asset sweep's known damage set); tbl.c
  correctly rejects them under fail-at-open.
- `tests/glm_wave2/tbl_real_verify_test.py`: 9 stdlib unittests —
  aggregation logic on synthetic TBLs built per the documented layout
  (incl. a foreign-hash fixture reproducing the real-file miss
  signature, round-trip-verified through the real C reader), CRC
  verdict classifier, and a real-evidence regression pinning the
  run-001 headline; skips cleanly when evidence is absent.

## Not done / handed over

- Identifying Blizzard's true string hash and header CRC (needs Game.exe
  RE via tools/ghidra — proposals to the text-stack lane in the outbox).
