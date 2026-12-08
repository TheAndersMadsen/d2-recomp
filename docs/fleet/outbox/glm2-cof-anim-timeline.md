# glm2-cof-anim-timeline — final report (wave 44)

## FILES

- tests/glm_wave2/cof_anim_timeline_test.py (NEW; 12 stdlib unittests,
  embedded C harness, independent Python COF/AnimData readers, timeline
  builder; SKIP convention when real sources are absent)
- docs/fleet/COF_ANIM_TIMELINE.md (NEW; 70 lines, evidence summary)
- docs/fleet/status/glm2-cof-anim-timeline.md (NEW)
- docs/fleet/outbox/glm2-cof-anim-timeline.md (NEW; this file)
- build/glm2-cof-anim-timeline/run-*/ (evidence: sandbox, c_facts,
  agreement, timeline, summary JSONs, extract logs; regenerable)

No shared/runtime/Makefile files touched. No git writes. No Blizzard
bytes in tracked files (repo_guard clean).

## VERIFY

    $ python3 tests/glm_wave2/cof_anim_timeline_test.py
    Ran 12 tests in 4.669s
    OK

    $ make poc test runtime ; echo exit=$?
    PASS runtime/winshim          (last suite; all suites PASS)
    exit=0

    $ python3 tools/repo_guard.py tree
    repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)

Key evidence (run-20261008-181008-5281a9; rerun 181012 byte-identical):

- Corpus: 524 char COFs from d2char.mpq (881,640 B; AM 95 / BA 150 /
  NE 94 / PA 91 / SO 94; 79 (token,mode) pairs; >= 2 modes per class)
  + w13-tree provenance rows (2 asserted byte-identical dups, 2 FA
  monster rows) = 528 files; AnimData.d2 -> 2,563 records.
- Independent cross-check: 528/528 files AGREE, 945,292 fields compared,
  0 mismatches (C = shipped cof.c/animdata.c via embedded harness, gcc
  AND clang; Python = independent reader from the format doc).
- Structural: priority rows are layer permutations everywhere; COF
  anim_rate == AnimData speed, frames == frames_per_dir, keyframes ==
  event row, tail events zero, pad zero — 528/528 each.
- Timelines: per-direction rows >= 4 (16 everywhere); RH/TR front/back
  draw-order flip in 403/404 COFs carrying both components (BAWLHTH
  dir0 "RA LG TR LA S1 HD S2 SH" vs dir8 "SH LA LG TR RA S2 HD S1").
- Rerun stable: facts sha256 f7f22dc0d5d98a6e…, timeline sha256
  0c889716d6e4f9e7… — identical across gcc/clang/fresh-rerun.
- Truth tier (authored fixture, never skips): truncation sweep
  0..119 + garble sweep 0..119 — C/Py accept-reject verdicts identical
  at every offset; C-vs-Py deep agreement on the intact fixture.

## STATUS

done (evidence bar met: >= 8 real COFs — actually 528 across 5
characters + FA monster provenance rows; >= 2 modes each — actually 79
(token,mode) pairs; C-vs-Python agreement table — every field, 0
mismatches; timeline rows for >= 4 directions — 16 per COF; rerun
stable — byte-identical facts + timelines across two full invocations
and both compilers).

## PROPOSALS

- runtime/include/d2r/cof.h: the d2r_cof_parse contract ("free an
  earlier parse before reusing `out`") is easy to violate — my harness
  hit `free(): invalid pointer` passing a fresh stack struct. Consider
  either memset-on-entry in d2r_cof_parse or a doc bump (NOT edited:
  shared file, read-only for this lane).
- docs/reversing/UNIT_ASSETS.md: could record the corpus-wide facts
  verified here (rate/frames/events equality holds for all 524 char
  COFs, not just the w13 four) — owner's call.
- chars_cof.d2 (d2exp.mpq, 1,278,822 B) is an unexplored 1.14d pack
  format; a future lane could characterize it (likely the pre-1.14
  per-class COF set bundled).

## NEXT

- Characterize `data\global\chars_cof.d2` (container of COFs?) — would
  complete the 1.14d animation-metadata map alongside AnimData.d2.
- Fold the timeline builder into a runtime module (d2r_cof_timeline) if
  the animation lane wants C-side timelines; Python reference here is
  the oracle.
