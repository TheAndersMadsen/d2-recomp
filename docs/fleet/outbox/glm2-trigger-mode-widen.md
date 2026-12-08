# glm2-trigger-mode-widen — final report (wave 44, bench #27)

## FILES

- tests/glm_wave2/trigger_mode_widen_test.py (NEW; 11 stdlib
  unittests: authored truth tier with violation-classifier proof both
  directions under S-mode names + the full real S1–S4 corpus through
  embedded C harness vs independent Python readers; consumes
  runtime/src/animdata.c + cof.c READ-ONLY; structs zero-initialized
  at call sites — cof.c validity tag makes that belt-and-braces).
  Standalone lane-test convention, not under make test/runtime.
- docs/fleet/TRIGGER_MODE_WIDEN.md (NEW; exactly 70 lines).
- docs/fleet/status/glm2-trigger-mode-widen.md (NEW).
- docs/fleet/outbox/glm2-trigger-mode-widen.md (this file).
- build/glm2-trigger-mode-widen/run-*/ (gitignored): fresh-extraction
  sandboxes (AnimData.d2 + 95 monster S1–S4 COF entries via
  tools/mpq.py exact-name alternation) + a scout/ derisk dir, c_facts/
  agreement/trigger_table/summary JSONs, harness sources + binaries,
  extract logs. No shared/runtime/Makefile files touched; no git
  writes.

## VERIFY

    $ timeout 1200 python3 tests/glm_wave2/trigger_mode_widen_test.py -v
    test_05_corpus_shape_pins ... ok          (95 entries -> 94 unique,
                                               88 pairs, 70 tokens;
                                               A3/A4/A5/SQ = 0;
                                               A1/A2 132/123/90
                                               re-asserted; merged
                                               226/211/120)
    test_10_full_field_agreement ... ok       (94/94 files, 18,946
                                               fields, 0 mismatches;
                                               bucket audit 2,563/2,563)
    test_15_compiler_agreement ... ok
    test_20_conventions_and_classification ... ok  (1 classified row:
                                               VMS1HTH rate_ne_speed_nth0)
    test_25_vms1hth_duplicate_variants_pair ... ok (nested copy C-parsed
                                               + paired; 1cbbb57d/9c2778e2)
    test_30_trigger_distribution ... ok       (0x01 x3, 0x02 x14,
                                               0x03 x1; 76 triggerless;
                                               18 rows pinned; <=1/row)
    test_40_sweep_lane_mode_map_merged ... ok
    test_50_rerun_stability ... ok
    test_10_truth_c_vs_python_both_compilers ... ok
    test_20_classifiers_fire_both_directions ... ok
    test_30_table_equal_from_both_sides ... ok
    ----------------------------------------------------------------------
    Ran 11 tests in 8.2s    OK   (3 full invocations, all OK)

    Rerun/compile stability: facts sha256 9e429398f3e9fbd3... and table
    sha256 27e5b789ea240b0f... identical across gcc-run1 / clang-run1 /
    gcc-run2 (fresh extraction each run) — verified over 3 independent
    suite invocations (6 pipelines).

    $ make poc test runtime ; echo exit=$?     # exit=0 (56 PASS lines)
    $ python3 tools/repo_guard.py tree         # clean (0 violations)

## STATUS

done — the monster trigger map is COMPLETE. This lane widened the
proven A1/A2 harness to every new monster mode class the archive
ships, at full coverage (denominators stated, no sampling): 95 archive
entries -> 94 unique S1–S4 COF files (S1 67 / S2 16 / S3 8 / S4 3), 88
(token,mode) pairs, 70 tokens; monster A3/A4/A5/SQ COFs proven ZERO
(documented negative over all 911 monster COF entries). C==Python on
every field (18,946 per pipeline, 0 mismatches) plus the nested
VMS1HTH copy C-parsed and cross-checked; trigger table JSON-identical
from both sides (27e5b789...). Conventions re-asserted on the new
modes: events[144] tail zero 94/94, COF keyframes == events 94/94,
COF frames == record frames 94/94, bucket == name hash 2,563/2,563
both sides, all pads zero. Distribution: 0x01 x3 / 0x02 x14 / 0x03 x1
trigger frames, 76/94 rows triggerless, <=1 trigger frame per row (A1/
A2 allowed 2 — shape contrast), single 0x03 row TES1HTH {3:3}, S4
trigger-free; all 18 triggered rows pinned exact; ranges speed 40–256,
frames 1–130. Exactly ONE convention violation, fully classified:
VMS1HTH rate_ne_speed_nth0 — the S1 mirror of the sweep lane's
VMA1HTH: two archive copies (standard rate 160 1cbbb57d...; nested
vm\cof\vm\ rate 200 9c2778e2..., garbage unknown1/box rather than
zeroed) pair with two AnimData records (speeds 200/160, frames 17==17,
events identical), so the trigger row (frame 10 -> 0x02) is record-
and copy-independent. Merged map: 226 unique files / 211 pairs / 120
tokens, zero A1/A2-vs-S overlap; sweep lane's 132/123/90 pins
re-asserted from the current listing. Rerun stable x2 + compilers
(facts sha 9e429398... x3+). Honest labels: trigger-code semantics,
game-side nth selection (bench #28), priority tables, animation out
of scope; rate facts derived, not measured; object COFs (1,106
entries) are not monsters and were excluded.

## PROPOSALS

1. docs/reversing/UNIT_ASSETS.md owner: the VM duplicate family is now
   fully pair-accounted on BOTH modes — VMA1HTH (A1: standard 232 /
   nested 256, nested header zeroed) and VMS1HTH (S1: standard 160 /
   nested 200, nested header garbage). VMS1HTH was already one of the
   sweep lane's 7 duplicate-record AnimData names (all 7 are VM*:
   A1/DD/DT/GH/NU/S1/WL); what this lane adds is the archive-copy
   evidence — the nested vm\cof\vm\ COF file exists and pairs with the
   nth0 record, exactly like VMA1HTH. Note the 7 break into 5 with
   divergent speeds (A1/GH/NU/S1/WL) and 2 with identical duplicate
   records (DD/DT).
2. Bench #28 (glm2-nth-semantics-re): the ground truth stays the sweep
   lane's 7 duplicate names; this lane contributes the VMS1HTH
   archive/nth pairing fact to it (its S1 COFs were outside that
   lane's A1/A2 COF sweep).
3. If a future lane sweeps object COFs (1,106 entries, NU/A1/DD/...
   under data\global\objects\), my suite's machinery applies
   unchanged — only the path regex and token scheme differ.

## NEXT

The monster trigger map is closed; the natural follow-up is bench #28
(nth semantics RE over the 7-name VM duplicate ground truth, now with
both A1 and S1 archive-copy pairing facts), or folding this lane's
merged 226-file map into docs/reversing/UNIT_ASSETS.md via its owner.
