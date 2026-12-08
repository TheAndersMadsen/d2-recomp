# outbox — glm2-render-sweep-264 (wave 44, bench #42)

FILES:
- tests/glm_wave2/render_sweep_264_test.py (owned, new; 6 tests)
- docs/fleet/RENDER_SWEEP_264.md (owned, new; 68 lines)
- docs/fleet/status/glm2-render-sweep-264.md (owned, new)
- this outbox
- untracked evidence under build/glm2-render-sweep-264/:
  render_sweep_264_results.json (merged artifact: 264 rows x 2 seeds +
  20 new-coverage rows, per-row verdicts/FNVs/root causes),
  sweep_seed{0,1}.json, extra_seed{0,1}.json (raw runs),
  scout/{sweep264.py,esc_nl.py,escdiag.py,dis_worker.py,dirtyone.py}
- NO shared files touched: the proven staging is byte-identical
  (RENDER_STRING_ORACLE); font-real-render/tbl-real-verify/
  fonts-latin-widen stagings READ-ONLY; the pin universe is rebuilt via
  the tracked font_real_render_test module.

VERIFY:
- python3 tests/glm_wave2/render_sweep_264_test.py -v
  -> Ran 6 tests in 1.019s — OK (universe == 264 ids; 168/96 split,
     seed-identical, every DIFFERS = record-31 fallback with
     dst_fnv == fallback_fnv and badpx_vs_fallback == 0; ppm ties
     168 ink-identical / 96 ink-differs; extra rows incl. the named
     0x6c864e fault; sandbox byte pins incl. the 0x1B2 miss const,
     newline advance sequence, escape compare, fault load; BSS proof
     for 0x8426e0; LIVE oracle re-derivation of 9 rows — deterministic
     sample of 8 (3 DIFFERS included) + font16-NL, all FNV-match)
- SKIP degradation: artifact moved away -> OK (skipped=4), restored -> OK
- full sweep ×2 seeds: 264/264 + 20/20 identical verdict/status/FNV/
  badpx/calls across sweep_seed0.json vs sweep_seed1.json and
  extra_seed0.json vs extra_seed1.json (17 s per seed)
- make poc test -> exit 0
- make runtime -> exit 0
- python3 tools/repo_guard.py tree -> clean

STATUS: done. The mission's evidence bar is met: 100% of the pin set
swept (264/264, honest denominator — the universe is rebuilt from
tracked logic and compared 1:1), EXACT/DIFFERS per row with named root
cause, per-row FNVs in the artifact, summary table by font in
RENDER_SWEEP_264.md, live re-derivation of a random sample (9 rows,
incl. 3 DIFFERS), rerun stable ×2 (plus a third partial via the live
sample). Headline findings: (1) the original renderer is EXACT on every
miss-free row — probes and full strings alike — extending the
string-tier truth to all four pin-set fonts; (2) the 96 miss rows are
DIFFERS by policy, not by pixels: the game's miss path draws fallback
record 31 (code 0x1F) and continues, so dst(skip) == dst(stop) — our
MISS_SKIP/MISS_STOP are font_raster conventions; (3) new coverage:
newline rows render EXACT two-line layouts (advance = staged TBL header
byte ×16/10; [0x72e000] not involved — predecessor assumption
corrected), the 0xFF escape's empty-name/no-match/digit-0 arms are
EXACT, and the digit-3 color arm faults at 0x6c864e on the unstaged
palette-shift table (named, deterministic).

PROPOSALS:
1. font_raster lane (runtime/src/font_raster.c, owner terminal ->
   root routes): add a MISS_FALLBACK policy mirroring the game
   (miss -> glyph record 31 = code 0x1F, advance = its width byte,
   continue) — this lane's 96 fallback-compose rows are the oracle
   pins to test it against; dst(skip)==dst(stop) per (font,L) is the
   invariant.
2. user32-text/menu-text successors: real game text containing 0xFF
   bytes renders as the 0xFF glyph followed by reprocessed chars unless
   the (runtime-populated) escape name at 0x8426e0 matches; a color
   index >= 1 needs the palette-shift table staged at [edx + idx*4 +
   0xD0] before any color-code rendering claim.
3. text-stack doc owners: RENDER_STRING_ORACLE.md's "no newline rows
   (0x72e000 line-height scale unstaged)" is superseded — the newline
   advance is tbl[10]*16/10 read per font, no global involved (this
   lane's doc + artifact are the record; that file is not mine).

NEXT: fold the string-oracle sweep FNVs into the gallery as captured
text-vertical evidence (predecessor NEXT option 2), or a font-LOADER
oracle (RENDER_STRING_ORACLE PROPOSAL 3) to remove the hand-built
celinfo staging and reach fonts beyond the staged-slot set.
