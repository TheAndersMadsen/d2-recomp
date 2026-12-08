# PL2 classic variant + DS1 v12/v18 — root causes and fixes

Lane: wave 44 `glm2-pl2-ds1-variants` (2026-10-08). Resolves the three
decoder-suspect classes left open by `glm2-asset-sweep-full` in
`runtime/src/d2pal.c` and `runtime/src/ds1.c`. Evidence from the sweep's
own extracts (read-only) plus vendored references.

## 1. PL2 classic variant (loading\Pal.PL2, 442,916 B)

Root cause: `d2r_pl2_parse` required `len >= D2R_PL2_SIZE` (443,175, the
LoD layout). Classic PL2s drop the 13th text color: 12x3 color bytes +
12x256 shift LUTs = exactly 259 bytes less (442,916 = 0x6C224).
Binary evidence (sha256 50824c1b...e5b8ac): bytes 0x6B600..0x6B623 (12
RGB triplets) are byte-identical to the LoD palettes' first 12 text
colors (FFFFFF, FF4D4D, 00FF00, 6969FF, C7B377, 696969, 000000, D0C27D,
FFA800, FFFF64, 008000, AE00FF); LoD adds a 13th (00C800). Only one
classic PL2 exists in 25,999 swept files. Both layouts land exactly on
EOF: 0x6B627 + 13*256 = 443,175; 0x6B624 + 12*256 = 442,916 — size is
the variant discriminator.

Fix: size-gated map — `len >= 443,175` parses LoD (13 shifts at 0x6B627,
trailing bytes ignored as before); `len >= 442,916` parses classic (12
shifts at 0x6B624); below -> TRUNCATED. `d2r_pl2_lut` now bounds-checks
each LUT against `p->len` (offset arithmetic, no OOB pointer formed), so
TEXT_SHIFT index 12 returns NULL on classic files. No speculative parsing.
Tests: `test_pl2_classic` (synthetic 442,916 fixture, markers, exact EOF
landing, 13th-index NULL, boundaries 442,915/443,174) + `test_pl2_real_
classic` (real file: size, shift offset, lut bounds; SKIP-with-message
when absent). `test_pl2` floor probe moved to 442,915.

## 2. DS1 v12 (trees.ds1) and v18 (xtransition.ds1)

Neither file is damaged — both are shipped engine-tolerated tails.
Verdicts: before `truncated ds1`, after OK.

- trees.ds1 (v12, 37x9, subst type 1, 6,960 B, sha256 9d1de76d...9826954):
  v12 substitution groups are 4 dwords (x, y, w, h); the 5th "unknown"
  dword starts at v13 (OpenD2 `Engine/DS1.cpp:491`, Diablerie `DS1.cs:158`;
  OpenDiablo2 — the model ds1.c shipped — reads 5 dwords at every
  version). With the 4-dword stride the tail parses as: object count 0,
  group count 20, 13 complete (x, y, 3, 3) groups + the 14th group's
  tileX, then EOF — matching OpenD2's comment at `DS1.cpp:445-448`, which
  names trees.ds1 verbatim: "There can be less groups than expected ...
  the file stops right after the last tileX group data". The engine
  bounds-checks each group dword and zero-fills the missing 6.5 groups.
- xtransition.ds1 (v18, 12x20, walls=0, subst type 0, 2,973 B, sha256
  b4162f71...712fa7ae): ends 4 bytes after the layer streams — the object
  count (0) is the last dword; the NPC-count dword is absent. Every other
  v18 file carries it (1,756 x sub=0 end with exactly the npc count);
  OpenD2 `DS1.cpp:506` bounds-checks the npc-count read, defaulting to 0.

Fix: group stride 4 dwords for v12 / 5 for v13+; group dwords read
bounds-checked, missing fields zero (declared count kept, like OpenD2's
malloc+memset); the v15+ NPC-count read defaults to 0 past EOF. Path
records stay strict; all other reads/counts unchanged.
Tests: v12 fixture rewritten to the 4-dword layout (unknown == 0), new
v13 fixture (unknown present), trees-shape short-tail fixture (count 3,
2.25 groups of data; zero-filled; per-byte truncation sweep), and an
xtransition-shape fixture (walls=0, EOF after object count -> npc_count
0). Existing malformed/garble sweeps unchanged and green.

## Before/after (sweep classes)

| class | before | after |
|---|---|---|
| pl2 | 16/17 OK | **17/17 OK** |
| ds1 | 2,351/2,353 OK | **2,353/2,353 OK** (0 FAIL) |

Regression: every .ds1 and .pl2 in the sweep + census extracts re-decoded
through the census harness after the change (2,350 + 99 ds1 instances,
17 pl2): 0 FAIL. The other 29 sweep failures are the documented
repack-damage set + 6 v4.1 DT1s (other lanes/decoders), untouched here.

Reproduce (census harness over the three files, then the suites):

    gcc -std=c11 -O2 -Wall -Wextra -Werror -Iruntime/include -o /tmp/h \
      tests/glm_wave2/asset_census_harness.c runtime/src/{dc6,dcc,dt1,ds1,d2pal,address_space}.c
    /tmp/h pl2 build/glm2-asset-sweep/files/d2data/data/global/palette/loading/Pal.PL2
    /tmp/h ds1 build/glm2-asset-sweep/files/d2data/data/global/tiles/ACT1/OUTDOORS/trees.ds1
    /tmp/h ds1 build/glm2-asset-sweep/files/d2exp/data/global/tiles/expansion/Siege/xtransition.ds1
    make runtime && python3 tools/repo_guard.py tree

Honesty notes: OK = decoder parses/decodes fully, not pixel-verified.
v14 DS1s do not exist in the corpus (versions: 3, 8, 12, 13, 15-18), so
the NPC gate (ds1.c `> 14` vs OpenD2 `>= 14`) is unobservable — left as
documented in ds1.h; same for object flags (references gate the 5th dword
on `> 5`; the only v3 file has 0 objects). v13 sub=1 files (swamp2/palm/
scrub) carry 4-8 trailing bytes after the declared group data that no
reference reads; we ignore them too (no full-consumption check added).
The d2pal.h text-color count (13 vs 12) is not exposed as a field (header
not owned by this lane); filed as a proposal.