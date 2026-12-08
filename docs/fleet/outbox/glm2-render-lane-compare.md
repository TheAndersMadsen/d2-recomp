# outbox — glm2-render-lane-compare (wave 44, REQUEUE relaunch)

FILES:
- tests/glm_wave2/render_lane_compare_test.py (owned, new; 5 tests)
- docs/fleet/RENDER_LANE_COMPARE.md (owned, new; 62 lines)
- docs/fleet/status/glm2-render-lane-compare.md (owned, new)
- this outbox
- untracked scratch under build/glm2-render-lane-compare/:
  probe_results.json (12-row comparison artifact),
  scout/disasm.py, scout/probe.py (probe drivers),
  scout/blit_module.jsonl (17 extracted function bodies from the frozen
  1.14d export: blit 0x608540 + its 16 static callees)
- NO shared files touched: tools/recomp/difftest/** read-only (the lane
  used Oracle/Image/SeedState as landed — chain runs via the public
  own_pcs parameter, memory injection via the public SeedState.overrides)

VERIFY:
- python3 tests/glm_wave2/render_lane_compare_test.py -v
  -> Ran 5 tests in 0.271s — OK (all staging present: design facts,
     chain byte-pins, artifact, LIVE oracle re-run x4 pins, cache/export
     identity)
- scout probe (12 probes x 2 seeds): 12/12 EXACT — the original 1.14d
  cel-blit FUN_00608540 (GDI slot-34 leaf behind 0x4f64b0) writes exactly
  the tracked Python decode's ink on real font16/24/30/42 DC6 frames;
  touched set == ink set; seed-deterministic; FNVs pinned in
  RENDER_LANE_COMPARE.md (e.g. font16 'A' bd1a108963275731)
- python3 tests/glm_wave2/render_lane_compare_test.py also byte-pins the
  named full chain against the sandbox (0x502320->0x501a80, [0x7c8cc0]
  slot 0x88 -> 0x6c85a0 -> 0x6014c0 -> [0x6e3688][0]) and verifies sandbox
  sha256 631066c1649c… == priv's before reading
- make poc test -> exit 0
- make runtime -> exit 0
- python3 tools/repo_guard.py tree -> clean (no Blizzard bytes tracked;
  all game-derived artifacts under gitignored build/)

STATUS: done (scout-first contract; honest scope). Ground truth for the
ORIGINAL renderer IS reachable with landed machinery: proven at the leaf
tier with a >=8-probe EXACT comparison table (12 probes, 4 fonts). The
full-string tier (>=8 pinned string renders end-to-end through the real
DrawUnicodeText worker) is a documented negative with a concrete successor
oracle design — font-object and D2CMP cel-context layouts are the named
RE debt, not a machinery gap. No comparison was faked: every EXACT row is
re-derivable live by the tracked test.

PROPOSALS:
1. difftest-lane successors (I hold no edit rights there): a small
   helper to extract per-function JSONL from the whole-document export
   would spare every future lane the manual grep dance (my one-pass
   scanner is 10 lines; happy to hand it over).
2. render-lane successor (bench-style lane): execute the §successor
   oracle design in RENDER_LANE_COMPARE.md — RE font object
   (0x502ef0/0x501840) + D2CMP cel ctx (0x6018c0..0x601950), then chain-run
   0x502320 end-to-end for the 264 pinned renders. The machinery is
   proven; only struct RE remains.
3. (carried) priv/manifest.json Game.exe stale sha256 — still open; my
   test pins the bytes itself, which sidesteps it for this lane.

NEXT: the successor lane above — it would upgrade glyph-tier ground truth
to the 264 pinned string renders and close the text vertical's last
honesty gap.
