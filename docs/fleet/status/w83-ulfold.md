# w83-ulfold run8 — the d2launch_widen1_test pin cascade: DONE

## State (updated 2026-10-13, root)
- The d2launch-w1 wrapper fold is DONE: all 4 cited generations
  (d2lw2-run1..3 + the canonical) merged successor-wins (9 UL rows →
  7 VD + 2 RA); x2 identical (w83-ulfold/d2launch-w1-r1/r2, seeds 8,
  prefix 20001). The canonical corpus test passes 38 OK.
- The pin cascade LANDED atomically: dc91224a applied PROBE_MOVES
  (the refresh-56 fold pairs, dup-key successor-wins over the four
  original placement pins) + the 8-seed RUN1_SEEDS; test GREEN 24 OK.
- test_refresh56_fold added (25 tests OK): pins the wrapper x2 twins
  build/w83-ulfold/d2launch-w1-r1/r2 — 9 rows = the 10 non-pass rows
  minus RA_ROW, verdict mix 7 VD + 2 RA, the two new RAs witnessed
  (0x6fa74ff0 seed 0 sub; 0x6fa865c6 seed 4 dec; both UNSAT for their
  own operand images), every row x2-identical.

## The original remaining-work list (all items complete)

1. `RUN1_SEEDS` (line 82): extend all 10 rows from 4 to 8 seeds using
   the per-seed outcome maps from
   build/w83-ulfold/d2launch-w1-r1/report.json (the post-fold state).
   Dump command: `python3 -c` printing `{k.upper(): {s: v['outcome']
   for s, v in f['seeds'].items()} for ...}` filtered to the 10 UL
   entries (the list is in build/w83-ulfold/ul-d2launch-w1.txt).
2. The RA_ROW / PLACEMENT_* pins: RA_ROW may need updating (the fold
   adds 2 new RA rows: 0x6fa74ff0 seed 0 + 0x6fa865c6 seed 4); the
   PLACEMENT_* rows' seed outcomes may shift.
3. `test_per_stratum_verdicts` + `test_non_pass_row_seed_pins` +
   `test_probe_budget_stability`: update the counts/pins to the
   post-fold state.
4. `test_zero_unexplained_diverged`: the non-pass set = all 10 rows
   (7 now VD + 3 RA incl. 0x6fa71ec0).
5. Add a `test_refresh56_fold` method (mirroring the other refresh
   tests) asserting the fold.

UPDATE (the RUN1_SEEDS extension attempt): extending RUN1_SEEDS to 8
seeds fixed test_non_pass_row_seed_pins but BROKE
test_probe_budget_stability — the 40001 probe classifies the folded
rows' seeds as untriaged-liveness while the post-fold RUN1_SEEDS says
pass-deadflag. The probe-budget-stability test needs PROBE_MOVES
extended with the newly-moved (entry, seed) pairs BEFORE the
RUN1_SEEDS extension lands. Both edits together are the remaining work
(~30-45 min); do them atomically (PROBE_MOVES first, then RUN1_SEEDS).
Evidence: build/w83-ulfold/d2launch-w1-r1/report.json (8-seed maps),
## THE 18 PROBE_MOVES PAIRS (computed, exact — append to PROBE_MOVES)

    (0x6FA87A90, "0"): ("pass-deadflag", "untriaged-liveness"),
    (0x6FA87A90, "2"): ("pass-deadflag", "untriaged-liveness"),
    (0x6FA88D14, "0"): ("pass-deadflag", "record-artifact"),
    (0x6FA74FF0, "0"): ("record-artifact", "untriaged-liveness"),
    (0x6FA74FF0, "1"): ("pass-deadflag", "untriaged-liveness"),
    (0x6FA74FF0, "2"): ("pass-deadflag", "untriaged-liveness"),
    (0x6FA74FF0, "3"): ("pass-deadflag", "untriaged-liveness"),
    (0x6FA85A32, "0"): ("pass-deadflag", "untriaged-liveness"),
    (0x6FA85A32, "1"): ("pass-deadflag", "fail"),
    (0x6FA84C20, "1"): ("pass-deadflag", "inconclusive"),
    (0x6FA8A60E, "0"): ("pass-deadflag", "untriaged-liveness"),
    (0x6FA865C6, "1"): ("pass-deadflag", "untriaged-liveness"),
    (0x6FA865C6, "3"): ("pass-deadflag", "untriaged-liveness"),
    (0x6FA86595, "1"): ("pass-deadflag", "untriaged-liveness"),
    (0x6FA71B70, "0"): ("pass-deadflag", "untriaged-liveness"),
    (0x6FA71B70, "1"): ("pass-deadflag", "untriaged-liveness"),
    (0x6FA71B70, "2"): ("pass-deadflag", "untriaged-liveness"),
    (0x6FA71B70, "3"): ("pass-deadflag", "untriaged-liveness"),

Format: (entry, seed): (post-fold RUN1_SEEDS outcome, 40001-probe outcome).
The probe-budget-stability assertion `got in want` accepts BOTH outcomes
for these pairs; the (PLACEMENT_FAIL_ROW, "1") == "fail" pin stays.
d2launch-w1-r2 (the x2 twin). The canonical test is 38 OK; the corpus
is at 183 VD / 73 UL / 61 RA, ZERO DIVERGED.

## Refresh-60 (2026-10-13, root): d2common-w1 folded; d2common_w3_test pin debt named

- d2common-w1's 6 UL rows re-cited 5 VD + 1 RA via the promoted wrapper
  (w83-ulfold/d2common-w1-r1/r2 — the runs a previous session had
  already completed; verified x2-identical before merging). 0x6fd6a210
  RA = the add @0x6fd6a21c record UNSAT for its own operand images.
  Corpus: 209 VD / 53 UL / 61 RA, ZERO DIVERGED (132ac846).
- NEXT FAMILY: d2direct3d-widen2 (6 UL rows; its ul- list and possibly
  r1/r2 wrapper runs may already exist in build/w83-ulfold/ — verify
  x2-identity before merging, as done here).
- DEBT (pre-existing, refresh-45): d2common_w3_test.py fails 6 — its
  RUN1 (build/glm2-d2common-w3/d2w3-run1/report.json) carries the
  d2common-w2 wrapper fold in-place (11 UL -> 9 VD + 2 RA) but the
  lane test still pins the pre-fold buckets (964/11-UL/2-RA), the
  zero-verdict-moves invariant, and the UL_ROWS focus set. Fix =
  refresh-45-aware pin split (pred keeps the original buckets; run1
  pins the folded buckets + the 11 documented moves), ~30-45 min.
