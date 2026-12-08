# RENDER_SWEEP_264 — the full 264-render pin set vs the original renderer

Lane `glm2-render-sweep-264` (bench #42, data-only successor to
RENDER_STRING_ORACLE). VERDICT: **264/264 pinned renders swept** through
the proven string-oracle driver (byte-identical staging), ×2 seeds,
seed-identical: **168 EXACT / 96 DIFFERS, every DIFFERS named**. All
168 EXACT rows are ink-identical (bbox-aligned) with the pinned
FONT_REAL_RENDER PPMs. Artifact: build/glm2-render-sweep-264/
render_sweep_264_results.json (per-row verdicts, FNVs, root causes).
Universe (denominator-proof in the tracked test): font-real-render's
264 PPM-backed renders = font16/24/30/42 × [30 single-glyph probes +
12 real ENG string.tbl strings × asis/skip/stop]. Rows are data: the
driver change is only the row list + a fallback-hypothesis compose.

## Result by font (EXACT/DIFFERS)

| font   | probe | asis | skip   | stop   |
|--------|-------|------|--------|--------|
| font16 | 30 EX | 12 EX | 12 DIFF | 12 DIFF |
| font24 | 30 EX | 12 EX | 12 DIFF | 12 DIFF |
| font30 | 30 EX | 12 EX | 12 DIFF | 12 DIFF |
| font42 | 30 EX | 12 EX | 12 DIFF | 12 DIFF |

## The 96 DIFFERS: one root cause, pinned to the instruction

The real glyph getter (0x501690) miss path adds **0x1B2 (434)** to the
record base -> **record 31, code 0x1F** (present, identity code, advance
12/17/22/29). The game draws that fallback glyph and CONTINUES; our
MISS_SKIP (delete miss) / MISS_STOP (truncate) are render-path
conventions the original chain does not implement. Every miss row's dst
equals the record-31 fallback compose pixel-exactly (badpx_vs_fallback
= 0; dst FNV == fallback FNV), and dst(skip) == dst(stop) per (font,L):
the real chain has no miss policy at all.

## New coverage (honestly labeled: NOT part of the pin set)

- **Newline 0x0A (worker 0x501a80 @0x501d87): 4/4 EXACT.** x resets to
  x0; y -= tbl[10]*16/10 (C trunc) — read from the STAGED font TBL
  header byte @+0xA. **[0x72e000] is NOT involved in this path** (the
  predecessor's assumption is corrected by disassembly + run).
- **0xFF escape (worker @0x501cb1), name buffer *(u16*)0x8426e0**
  (0x526540 = 1-wchar compare; BSS, unbacked — sandbox reads zero):
  empty name (sandbox default) matches immediately: 0xFF + follower +
  one more wchar consumed (ebx = wchar-0x30 iff < 14 else 0), nothing
  drawn — 4/4 EXACT ("A" alone); non-matching name (staged 'c'): 0xFF
  renders literally as the font's 0xFF glyph — 4/4 EXACT; match +
  digit '0': ebx=0 no-op — 4/4 EXACT ("A B"); match + digit '3':
  ebx=3 **faults at 0x6c864e** (`mov edi,[edx+ecx*4+0xD0]`, base 0 =
  unstaged palette-shift table) — 4/4 DIFFERS-by-fault, deterministic.

## Evidence discipline

Sandbox sha pinned (631066c1…); zero stub calls on all 284 ok rows;
every EXACT row has touched==ink; out-of-dst dirty = the worker's stack
frame only. Suite: tests/glm_wave2/render_sweep_264_test.py (6 tests;
SKIP-not-fail; universe re-derivation, 168/96 + root-cause + ppm-tie
validation, byte pins incl. the 0x1B2 miss const + newline advance
sequence + escape compare + fault load, BSS proof, live re-derivation
of 9 rows — deterministic sample of 8 incl. 3 DIFFERS + font16-NL).
Full-sweep reruns: sweep_seed0/1.json identical for all 284 rows.

## Reproduce

    python3 tests/glm_wave2/render_sweep_264_test.py -v
    build/venv/bin/python build/glm2-render-sweep-264/scout/sweep264.py \
      tools/recomp/difftest tools/recomp . \
      build/glm2-fonts-latin-widen/run-001/font/data/local/font/latin \
      build/glm2-render-string-oracle/scout/chain_v2.jsonl \
      build/glm2-render-sweep-264/sweep_seedN.json N
    # extra rows: same argv with scout/esc_nl.py + extra_seedN.json
