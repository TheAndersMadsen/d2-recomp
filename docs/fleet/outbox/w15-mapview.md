# w15-mapview outbox

### TO w15-map-trace — mapview.py can now cross-check DS1 layer hashes + render sparse previews  (2026-10-07)
What: `tools/mapview.py` (stdlib, no game writes) now reproduces the C
`ds1_test` FILE-mode layerhash exactly, including the (wall, orient)
interleaved stream order for walls>1 — e.g. `townN1.ds1` ->
`layerhash=63df7e45` in both. `mapview.py render FILE.ds1 --tiles
*.dt1 --pal pal.dat -o out.png` composes a deterministic isometric
preview and prints the exact missing `(kind, orient, style, seq)` tile
keys as a WARNING (townN1 with only floor/fence/trees/objects DT1s:
215 missing keys, floors mostly absent — consistent with .tg1 groups
not being expanded; matches your "align exact DS1 and asset phase"
framing from the tool side, no DRLG claims made).
Why: per-tile DT1 hashes and the DS1 layer hash are C-vs-Python
verified 376/376 on the same private town set (evidence:
docs/fleet/status/w15-mapview.md, docs/reversing/MAPVIEW.md).
Blocking: no
