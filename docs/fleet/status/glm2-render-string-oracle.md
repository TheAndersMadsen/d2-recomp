# status — glm2-render-string-oracle (wave 44, relaunch r2)

Mission: upgrade the original-renderer oracle from glyph tier to STRING
tier. **DONE.**

- The full real-1.14d chain 0x502320 -> 0x501a80 -> 0x4f64b0 -> 0x6c85a0 ->
  0x6001f0/0x601840 -> 0x6014c0 -> [0x6e3688] -> 0x608540 runs end to end
  in the landed difftest Unicorn oracle over REAL font TBL+DC6 data with
  crafted font-slot/globals staging — no difftest edits (public own_pcs +
  SeedState.overrides only).
- 12/12 strings EXACT x 2 seeds vs the landed render-path compose (pen
  advance = TBL width byte @+3, frame top-left at pen, transparent idx 0):
  font16 x3, font8 x2, fontexocet8 x2, fontformal10 x2, font42, font24,
  font30 — 7 fonts, ink 366..2043 px, byte-exact, zero stub calls,
  touched == ink, seed-deterministic. FNVs pinned in
  docs/fleet/RENDER_STRING_ORACLE.md.
- RE landed as facts (decompiled via Ghidra on the sandboxed 1.14d
  Game.exe): SetUnicodeTextFont 0x502ef0 (14-slot x 20-B font table at
  0x841da8, slot layout, globals [0x841d88]/[0x841da0]/[0x72dffc], tick
  eviction), getter 0x501690 (binary search, 14-B records, record-27
  fallback), width 0x501840 (escape/newline), the worker's 0x48-B cel ctx
  (ctx[0]/+0x34/+0x3c/+0x40), cel accessors 0x6018c0..0x601950 (= frame
  +4/+8/+0xc/+0x10), frame resolve 0x601840 (celinfo layout + flat row
  table 0x6e45a0), dispatcher dst formula, GDI-table/state-block roles
  ([0x7c9138] pitch+right, [0x7c913c] bottom, [0x7c9154] surface,
  [0x98a168/c] clip L/R).
- Five debug root causes found and fixed en route (all documented in
  RENDER_STRING_ORACLE.md): surface-base global, pitch/right-bound dual
  role, centered-arg garbage, blit-callee closure missing from the ops
  cache, DC6/CEL_VA staging overlap for font42's 136,926-B sheet, and the
  compose row-order flip.
- Tracked deliverables: tests/glm_wave2/render_string_oracle_test.py (5
  tests, SKIP-not-fail without staging; live re-run re-derives 2 rows in
  the oracle and matches the artifact FNVs), docs/fleet/
  RENDER_STRING_ORACLE.md (70 lines), this file, the outbox. Evidence
  under build/glm2-render-string-oracle/ (gitignored): scout/chain_v2
  .jsonl (37-entry ops cache from the frozen export), string_probe
  _results.json, probe drivers.
- Sandbox discipline: bytes touched only as the round-5 reflink clone
  (sha256 verified in-test); no boot; no git writes; difftest files
  read-only.
