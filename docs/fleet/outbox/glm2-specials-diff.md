# outbox — glm2-specials-diff (wave 44)

2026-10-08. Byte-diff result for the pixel-identical DT1 pair; full
findings in docs/fleet/SPECIALS_DIFF.md, state in
docs/fleet/status/glm2-specials-diff.md.

FINDINGS (headline): the pair differs in exactly 3 bytes of 314,149 —
the tile-record `type` field of floor tiles 23/24/25 (8 vs 1), nothing
else. Header, block headers, payloads, and the 212-byte trailer are all
byte-identical. Classification: gameplay-metadata divergence, not
timestamps/padding/encoding. Pixel identity is structurally forced
(dt1.c ignores `type`) and matches the C run's sha256-equal canvases.

PROPOSALS:
1. Census tooling (tools/asset_sweep_full.py owner): when two records
   share size + format + decode verdict but not sha256, a cheap
   byte-diff (or decode-range diff) flag would have surfaced this pair
   automatically — worth ~20 lines if more metadata-only dupes matter.
2. Future decode-cache lane: key pixel caches on decode-relevant byte
   ranges (header sans nothing, tile records sans `type`, block
   headers, payloads), not whole-file sha256 — this pair is the
   regression case; `type` must stay part of semantic identity if the
   runtime ever consumes it.
3. docs/fleet/DT1_PIXEL_TIER.md addendum already names the pair; no
   edit needed there — SPECIALS_DIFF.md is the canonical reference.

NEXT: nothing blocking; the analysis JSON + suite pin the facts.
