# glm2-trigger-corpus-sweep — final report (wave 44)

## FILES

- tests/glm_wave2/trigger_corpus_sweep_test.py (NEW; 11 stdlib
  unittests: authored truth tier with violation-classifier proof both
  directions + full real corpus through embedded C harness vs
  independent Python readers; consumes runtime/src/animdata.c + cof.c
  READ-ONLY; structs zero-initialized at call sites — cof.c validity
  tag makes that belt-and-braces). Standalone lane-test convention,
  not under make test/runtime.
- docs/fleet/TRIGGER_CORPUS_SWEEP.md (NEW; exactly 70 lines).
- docs/fleet/status/glm2-trigger-corpus-sweep.md (NEW).
- docs/fleet/outbox/glm2-trigger-corpus-sweep.md (this file).
- build/glm2-trigger-corpus-sweep/run-*/ (gitignored): fresh-extraction
  sandboxes (AnimData.d2 + 133 monster A1/A2 COF entries via
  tools/mpq.py exact-name alternation), c_facts/agreement/
  trigger_table/summary JSONs, harness sources + binaries, extract
  logs. Also a pilot/ scratch dir from derisking (regenerable).
  No shared/runtime/Makefile files touched; no git writes.

## VERIFY

    $ timeout 1200 python3 tests/glm_wave2/trigger_corpus_sweep_test.py -v
    test_05_corpus_shape_pins ... ok          (133 entries -> 132 unique,
                                               123 pairs, 90 tokens; SQ=0)
    test_10_full_field_agreement ... ok       (132/132 files, 25,510
                                               fields, 0 mismatches;
                                               bucket audit 2,563/2,563)
    test_15_compiler_agreement ... ok
    test_20_conventions_and_classification ... ok  (1 classified row:
                                               VMA1HTH rate_ne_speed_nth0)
    test_25_vma1hth_duplicate_variants_pair ... ok
    test_30_trigger_distribution ... ok       (0x01 x89, 0x02 x29,
                                               0x03 x3; 14 no-trigger)
    test_40_attack_lane_pins ... ok           (MPA1HTH f179e1cc.../MPA2HTH
                                               cca7ee97... facts equal)
    test_50_rerun_stability ... ok
    test_10_truth_c_vs_python_both_compilers ... ok
    test_20_classifiers_fire_both_directions ... ok
    test_30_table_equal_from_both_sides ... ok
    ----------------------------------------------------------------------
    Ran 11 tests in 8.4s
    OK        (suite exit 0; re-run 4 more times, all OK)

    Rerun/compile stability: facts sha256 7e347c78a464a663... and table
    sha256 c590e96f7ac4be48... identical across gcc-run1 / clang-run1 /
    gcc-run2 (fresh extraction each run) — verified over 5 independent
    suite invocations.

    $ make poc test runtime ; echo exit=$?     # exit=0 (55 PASS lines)
    $ python3 tools/repo_guard.py tree         # clean (0 violations)

## STATUS

done — corpus sweep landed at full-coverage scale, no sampling: every
d2data.mpq monster A1/A2 COF (132 unique files, 123 (token,mode) pairs,
90 tokens, 8 weapon classes; SQ proven absent corpus-wide) through the
shipped animdata.c/cof.c parsers with C==Python agreement on every
field (25,510 fields, 0 mismatches) and a JSON-identical trigger table
from both sides. Conventions: events[144] tail zero 132/132, COF
keyframes == events 132/132 (record-independent), COF frames == record
frames 132/132, bucket == name hash 2,563/2,563 both sides, all pads
zero. Distribution: 0x01 x89 / 0x02 x29 / 0x03 x3 trigger frames,
14/132 rows triggerless; attack-lane MPA1HTH/MPA2HTH facts re-asserted
incl. sha prefixes. Exactly ONE convention violation corpus-wide, fully
classified: VMA1HTH rate_ne_speed_nth0 — the archive ships two
header-divergent copies of VMA1HTH.COF (3b18948b... rate 232 standard,
1f6e1164... rate 256 nested vm\cof\vm\) and AnimData carries two
records (block 249, speeds 256/232, frames and events identical), so
standard copy pairs with nth1, nested with nth0; the trigger row
(frame 8 -> 0x01) is record- and copy-independent. Rerun stable x2
(plus compilers): facts sha 7e347c78... x3+ identical. Honest labels:
trigger-code semantics, game-side nth selection, priority tables
(cof-anim's lane) and animation out of scope; rate facts derived, not
measured.

## PROPOSALS

1. docs/reversing/UNIT_ASSETS.md owner: record the VM duplicate facts
   (7 AnimData names with 2 records each, divergent speeds; the nested
   vm\cof\vm\ archive copy with zeroed box/unknown1) so future lanes
   don't misread nth0/nth1 divergence as a parser bug — this lane only
   documents them in TRIGGER_CORPUS_SWEEP.md.
2. Bench lane: widen the same harness unchanged to monster S1-S4 +
   A3-A5 modes (S1 alone is 68 files; total corpus would roughly
   double) — zero code change, only the mode filter.
3. For any future AnimData consumer (excel/txtbin or game logic):
   d2r_animdata_find(nth) selection policy is caller-owned; the game's
   own nth resolution for duplicate names is unpinned RE (good small
   D2CMP/D2Game lane) — my corpus gives the exact 7-name ground truth.

## NEXT

Widen to S1-S4/A3-A5 (proposal 2) for the complete monster
attack/skill trigger map, or close the loop on nth semantics (proposal
3) to say which of the duplicate VMA1HTH records the game actually
consumes.
