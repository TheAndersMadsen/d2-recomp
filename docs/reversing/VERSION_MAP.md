# 1.14b ↔ 1.14d function address map

Purpose: transfer community-published 1.14d function names onto our 1.14b
recompilation target (and vice versa). The tool is
`tools/recomp/version_match.py`; the full per-function map is a derived
Blizzard-layout artifact and lives under `build/version_map/` (gitignored).
Only aggregate stats and method are tracked here.

## Inputs

Per build: Ghidra `export_meta.json` + `export_pcode_jsonl.jsonl`
(docs/reversing/PIPELINE.md). 1.14b uses the retained unseeded original
export (`build/ghidra/backups/game114b_unseeded_20261007T064917Z/`,
10,445 non-thunk functions) so both sides are the same auto-analysis
methodology. 1.14d uses `build/ghidra/game114d_meta.json` /
`game114d_pcode.jsonl` (12,962 non-thunk functions, 3,687,290 ops,
0 PCODEFAIL).

## Method

Eight evidence layers, strict 1:1, added in confidence order (see the
module docstring for exact levels): external seeds (`file_line` 0.97 from
545 `__FILE__`/`__LINE__`-keyed pairs; `prior_art` 0.995 signature
anchors), PE export names (0.99), normalized p-code hash (0.98), Ghidra
FID/CRT names (0.90), referenced-string sets (0.85), call-graph child
propagation to a fixed point (0.70), monotonic link-order windows between
>=0.95 anchors (0.70), then shape similarity of leftovers (<=0.60).

P-code normalization abstracts absolute addresses, data references, and
per-function temp numbering; algorithmic immediates are kept. 1.14d is a
frame-pointer rebuild, so raw byte signatures rarely transfer — normalized
p-code does.

## Results (build/version_map/game_114b_114d.json, 2026-10-07)

- **10,161 / 10,445 1.14b functions matched (97.3%)**; 2,801 of 12,962
  1.14d functions unmatched (1.14d recovers ~2.5k more function entries,
  mostly extra boundaries/fragments).
- By method: pcode_hash 2,856; callgraph 3,208; shape 2,229; linkorder
  942; file_line 477; strings 341; prior_art 54; ghidra_name 34;
  export_name 20.
- By confidence: >=0.95: 3,407; 0.80–0.94: 375; 0.65–0.79: 4,150;
  <0.65: 2,229.

### Validation (honest precision)

- **ported-verified** (`metadata/prior-art/d2-114-sources.toml`,
  two independent research checks): 29 in-universe entries, **29 agree,
  0 disagree**. Blind (seed-free control run): **29/29 = 100%**.
- **52 signature b_candidates** (reimplementations.toml): 42 in-universe;
  final map agrees 42/42 in-universe (97.7% blind — the one blind miss is
  an identical-code clone neighbor).
- **file_line 545 pairs**: final map agrees **477/477 in-universe (100%)**
  (68 pairs fall outside the Ghidra function universe, e.g. interior
  labels). Blind control: 77.4% — of the 108 blind disagreements, 88 are
  pcode_hash matches inside identical-code clone families where order is
  unknowable from code alone; the seeded map resolves them via call-site
  keys.
- **Monotonicity**: link order is kept (zero inversions on all 477 seeded
  file_line pairs). Among 2,684 high-confidence code-region pairs there
  are 33 local inversion pairs (1.2%) — spot-checks show genuine tiny
  Blizzard reorderings (e.g. the export cluster at b 0x5160a0, proven by
  export-name ground truth on both sides), not matcher noise. Global
  inversion counts are dominated by block-delta boundaries (e.g. the CRT
  block moved ≈−0x2B70 while game code moved up) and are not meaningful
  as a single number.
- **Named coverage**: 415/423 distinct community-named 1.14d function
  addresses (98.1%) are reachable through the map; 0 of 34 named 1.14d
  data addresses are hit by a function match (no data/code confusion).
- **Anchors** (1.14b → 1.14d): entry 0x6854f2 → 0x682985 (export_name);
  WinMain 0x402040 → 0x4066e0 (strings, 0.85); D2Gfx init 0x4f2870 →
  0x4f52e0 (strings, 0.85); CRT `_memcpy` 0x685530 → 0x6829c0;
  `_memset` 0x684ef0 → 0x681ef0; `__security_check_cookie` 0x684a4a →
  0x681a48; `__initterm_e` 0x684ae2 → 0x681ae0; `_sprintf` 0x684f6a →
  0x6823fd (pcode_hash/ghidra_name).

### D2Gfx region cross-check (render research)

Function-level (d−b) delta clusters in b 0x4F0000–0x540000: +0x25b0 (85
pairs), +0x25e0 (42), +0x25f0 (34), +0x2640 (33), **+0x29f0 (33),
+0x29e0 (12)**, +0x1e60 (35), +0x1ea0 (30), +0x1e70 (26), +0x27b0 (26).
The render research's draw-wrapper offsets **+0x29E0..0x29F0 are
confirmed** (+45 pairs). The +0x19B0 selector/settings offset was **not**
observed at function level (0 hits); nearest clusters sit at +0x1e60
..+0x1ea0 — that offset may apply to data/globals or a block outside the
function map. Globals (+0x7F78) are data addresses and cannot be checked
with a function-only map.

## Usage

```sh
python3 tools/recomp/version_match.py \
  --b-meta build/ghidra/backups/game114b_unseeded_20261007T064917Z/game114b_meta.json \
  --b-pcode build/ghidra/backups/game114b_unseeded_20261007T064917Z/game114b_pcode.jsonl \
  --d-meta build/ghidra/game114d_meta.json \
  --d-pcode build/ghidra/game114d_pcode.jsonl \
  -o build/version_map/game_114b_114d.json \
  --prior-art metadata/prior-art/reimplementations.toml \
  --sources-toml metadata/prior-art/d2-114-sources.toml \
  --file-line-pairs build/prior-art/fl_pairs_d_b.tsv \
  --seed-pairs build/prior-art/anchors_d_b.tsv \
  --anchor WinMain=0x402040
```

Output JSON: `{"meta", "stats" (incl. validation), "anchors",
"matches": [{b_addr, d_addr, method, confidence}]}` — hex-string VAs.
Runtime ~40 s (dominated by streaming two ~750 MB JSONL files).

## Caveats

- Confidence <0.65 (shape layer, 2,229 pairs) is best-effort: spot-check
  before relying on a specific pair. >=0.95 pairs are safe to consume.
- Clone families (identical normalized code) are order-ambiguous by
  construction; file_line seeding resolves the common cases.
- The map pairs Ghidra-recovered function entries; community addresses
  that are interior labels or fragments have no counterpart here (68
  file_line + 9 signature pairs fell outside the universe).
- Web search for community 1.14d Game.exe lists was unavailable in this
  environment (search integration returned no results); the external
  check instead uses the committed research corpora, which cite MIT-
  licensed community sources (libd2, d2-dedicated-server, D2MOO, D2GL,
  mira).
