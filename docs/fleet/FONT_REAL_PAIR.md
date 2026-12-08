# FONT_REAL_PAIR — real font pairs through the text stack (wave 44 glm2-font-real-pair)

Status: LANDED (`tests/glm_wave2/font_real_pair_test.py`; 9 tests — 4
truth-model + 5 real-tier — 9/9 PASS with staging, `OK (skipped=5)`
without; gcc+clang `-std=c11 -O2 -Wall -Wextra -Werror` clean). The
font tier upgrades from AUTHORED (FONT_TBL.md / MENU_TEXT_E2E.md) to
REAL: `data\local\font\latin` .TBL + .DC6 pairs from d2data.mpq drive
font_tbl + dc6 + font_raster AND the user32 text adapters.
## Extracted pairs (budget: 8 files / 331,089 B of ≤20 files / ≤5 MB)

| pair   | .tbl B | .DC6 B | glyphs | frames | cell  | verdict |
|--------|-------:|-------:|-------:|-------:|-------|---------|
| font16 |  3,596 | 35,214 |    256 |    256 | 14x16 | PAIRED  |
| font24 |  3,596 | 60,410 |    256 |    256 | 22x26 | PAIRED  |
| font30 |  3,596 | 84,155 |    256 |    256 | 29x30 | PAIRED  |
| font42 |  3,596 |136,926 |    256 |    256 | 39x41 | PAIRED  |

All: version 1, locale 0x01000000, hdrW 20, hdrH {10,15,19,27}, 256
glyphs, code==record==frame (stock-Latin identity — asserted because it
holds; the decoders never rely on it), present 256/256, frame_oor 0.
SKIPped by budget: font6/8/exocet/formal/ridiculous/chat pairs + the 2
impostor .TBLs (BAD_MAGIC-proven by FONT_TBL.md). SHA-256s: outbox.

## Method (menu-text-e2e conventions)

1. Truth model (stdlib, always run): independent mini font-TBL reader +
   mini DC6 RLE decoder + hand compose(), unit-tested on synthetic
   fixtures built byte-by-byte (bottom-up + flipped frames, transparent
   runs; no game bytes).
2. Real tier (SKIP when staging absent): a generated C harness (unique
   dir under build/glm2-font-real-pair/run-<uniq>/, untracked) links
   the font stack + user32_text_adapters/user32shim/winshim/dispatch/
   cpu/pe_image; TSV stdout carries NO game bytes (counts, metrics,
   FNV-1a-64 only).
3. Per pair: ALL 256 frames decoded via d2r_dc6_decode_frame (running
   FNV == Python decoder); "SINGLE PLAYER" rendered via
   d2r_font_raster_text — metrics + surface FNV + rgb FNV + PPM
   byte-exact vs compose; the SAME pair through d2r_user32_text_out,
   guest TextOutA (real d2r arena) and guest DrawTextA — all three
   FNV-identical to the font_raster render; extent == metrics;
   DrawTextA returns the header line advance. FNVs stable across
   reruns x gcc/clang; PPMs byte-identical; run-001 FNVs pinned.

Honesty: glyph SHAPES are the game's own art — this tier claims
STRUCTURAL PAIRING + DETERMINISM, not artistic correctness (render-lane
pixel comparison remains future). Pinned real-file fact: the record
width byte is the ADVANCE, NOT the frame ink width (sheets ship ONE
uniform cell per size; the frame is the truth for pixels, as
font_raster.h documents); record height == header height byte.
## SKIP semantics + reproduce

Real-tier tests SKIP (never FAIL) when staging is absent — extraction
is an explicit command, not a suite step. Env: FONT_REAL_PAIR_STAGING.

    mkdir -p build/glm2-font-real-pair/run-001
    python3 tools/mpq.py extract-subset priv/game/1.14d/d2data.mpq \
      --match 'data\\local\\font\\latin\\font(16|24|30|42)\.(tbl|DC6)$' \
      --out build/glm2-font-real-pair/run-001/font --total-bytes 5000000
    python3 tests/glm_wave2/font_real_pair_test.py -v

## TEXT_STACK.md menu-text path: steps 3-5 now REAL

3. DC6 font sheet — real sheets, every frame decoded; 4. runtime
adapters — user32 TextOutA/DrawTextA-class bodies over a real font
context; 5. integration — string -> glyph metrics -> real frames ->
raster (menu-text-e2e proved this only with an AUTHORED font). Still
open for on-menu text: tbl-hash-re (hash lookup refuted on real string
TBLs — iteration works), D2Lang string-API adapters, palette-accurate
present path. Evidence: build/glm2-font-real-pair/run-*/ (gitignored;
counts/metrics/hashes only). Repo-guard clean.
