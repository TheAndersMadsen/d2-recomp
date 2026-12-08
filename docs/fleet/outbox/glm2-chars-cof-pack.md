# glm2-chars-cof-pack — final report (wave 44)

## FILES

- tests/glm_wave2/chars_cof_pack_test.py (NEW; 13 stdlib unittests;
  embedded C harness compiled gcc AND clang -Werror linking the
  SHIPPED runtime/src/cof.c; independent Python container walker;
  authored-fixture truth tier + full truncation/garble verdict sweeps;
  SKIP convention when the 1.14d MPQs are absent)
- docs/fleet/CHARS_COF_PACK.md (NEW; characterization, ≤70 lines)
- docs/fleet/status/glm2-chars-cof-pack.md (NEW)
- docs/fleet/outbox/glm2-chars-cof-pack.md (NEW; this file)
- build/glm2-chars-cof-pack/run-*/ (evidence: sandbox extractions,
  facts.clang/gcc.txt, manifest.json, summary.json, extract logs,
  sweep variants + verdicts; regenerable)

No shared/runtime/Makefile files touched. No git writes. No Blizzard
bytes in tracked files.

## VERIFY

    $ python3 tests/glm_wave2/chars_cof_pack_test.py
    Ran 13 tests in 6.307s
    OK

    $ python3 tests/glm_wave2/chars_cof_pack_test.py   # independent rerun
    Ran 13 tests in 6.376s
    OK

    $ make poc test runtime ; echo exit=$?
    PASS runtime/winshim (last suite; all suites PASS)
    exit=0

    $ python3 tools/repo_guard.py tree
    repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)

Key evidence (run-20261008-190443-6219b9; rerun 190446 + full second
invocation identical):

- Provenance: d2exp.mpq block 7420 @ 0x09F8ACBE, csize 145,482,
  fsize 1,278,822, EXISTS|COMPRESS; pack sha256 6c1aa967…86cf,
  FNV-1a32 cf0d09cd.
- Container: 754 back-to-back records {u32 ffffffff, u32 0, u32 size,
  char[8] name, u32 ffffffff, COF[size]}; no file header/count; walk
  closes exactly at EOF; size == 28+9L+F+D·F·L for every record (a
  complete .cof image per record).
- Corpus: 754 distinct names — ba 150 / ai 138 / am 95 / so 94 /
  ne 94 / pa 91 / dz 92; 112 (token,mode) pairs (5-class subset 79 ==
  cof-anim pin); 14 weapon classes; layers {1,8,9,10}; dirs {8,16};
  frames 1–28; rate 64–288; version 20; pad 0.
- Independent cross-check: C (own walker + SHIPPED d2r_cof_parse) vs
  Python (independent walker/reader): 754/754 records, 0 mismatches;
  facts sha256 ec75700f…196f identical across gcc, clang and a fresh
  rerun; truth tier sweeps (truncate ×190, garble ×190): verdicts AND
  facts byte-identical at every offset.
- d2char cross-check: 524/524 corpus COFs byte-identical inside the
  pack; 0 d2char-only; pack-only = ai 138 + dz 92.
- AnimData join: 524 class records join speed/frames/events; ai/dz
  have NO AnimData keys. Priority-row permutation holds for all 754.
- ≥8 samples decoded (10 pinned in summary.json; suite pins soscbow,
  bawl1js, amwk1hs facts).

## STATUS

done (evidence bar met: container structure table; 754 entries decoded
≥ 8 required; d2char-corpus cross-check table; sha256/FNV provenance
for pack + samples; rerun stable ×2 — byte-identical facts across two
suite invocations, two fresh in-suite extractions and both compilers).

Honest unknowns (also in the doc): ai/dz in-game purpose; loader path
(no literal "chars_cof" string in either 1.14 monolith — grep named);
unknown1 = 16 distinct leaked pointer-like values (0x7ffdf000 ×322).

## PROPOSALS

- docs/reversing/UNIT_ASSETS.md: record chars_cof.d2 as a packed
  byte-exact superset of the char COF corpus (owner's call).
- runtime/include/d2r/cof.h: no change needed; cof.c parsed all 754
  pack bodies cleanly (memset-on-entry suggestion from cof-anim still
  stands for harness reuse).
- tools/mpq.py: none (extraction + block row used as-is).

## NEXT

- The 1.14d animation-metadata map is complete: COFs (d2char.mpq ==
  chars_cof.d2 records), AnimData.d2 (joins class COFs; no ai/dz), and
  the container itself. A natural follow-on is bench #8/#9
  (cof-sprite-animate / unitcomp-cof-layers) which can now cite the
  pack as an alternate COF source.
- ai/dz provenance (alpha leftover? unused rigs?) would need 1.00–1.09
  archives or D2Char RE — out of scope here.
