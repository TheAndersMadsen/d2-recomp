# status — glm2-render-lane-compare (wave 44, REQUEUE relaunch)

Scout-first contract: satisfied. Original-renderer ground truth for text is
REACHABLE and PROVEN at the leaf tier; the full-string tier is a documented
negative with a concrete oracle design.

- Machinery verdict: the landed difftest oracle (tools/recomp/difftest) can
  execute real 1.14d Game.exe render code with crafted state — designed-in
  SeedState page overrides (real glyph bytes), Oracle own_pcs chain runs,
  EmuResult.dirty (final-memory diff). No harness edits needed; all lanes'
  files read-only.
- Landed comparison: 12/12 glyph probes EXACT x 2 seeds (font16 x6,
  font24/30/42 x2 each) — original blit FUN_00608540 output == tracked
  Python decode of the same real DC6 frames, touched set == ink set (no
  spurious writes), FNV pins in docs/fleet/RENDER_LANE_COMPARE.md.
- Documented negative: the >=8 full-STRING renders are not driven (font
  object + D2CMP cel-context layouts un-RE'd); successor design written
  (functions, addresses, struct leads) in the same doc.
- Tracked deliverables: tests/glm_wave2/render_lane_compare_test.py (5
  tests, SKIP-not-fail without staging), docs/fleet/RENDER_LANE_COMPARE.md,
  this file, the outbox. Evidence artifacts live under
  build/glm2-render-lane-compare/ (gitignored): probe_results.json +
  scout/{disasm.py,probe.py,blit_module.jsonl}.
- Sandbox discipline: game bytes touched only as the round-5 reflink
  sandbox clone (sha256 verified in-test); priv/ untouched; no boot; no
  git writes; boot lane untouched.
