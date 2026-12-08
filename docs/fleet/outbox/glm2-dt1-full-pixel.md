# outbox — glm2-dt1-full-pixel (wave 44)

FILES:
- tests/glm_wave2/dt1_full_pixel_driver.py (new: full-coverage driver; imports the
  UNMODIFIED dt1_pixel_tier_test.py machinery — Harness, sweep_ok_dt1s, v41_files,
  check_invariants, ppm_smoke; select_samples() caps at 16, hence this driver)
- docs/fleet/DT1_PIXEL_TIER.md (APPEND-only: one section "Full-sweep addendum
  (glm2-dt1-full-pixel)" with the fleet aggregates + pointer; that doc belongs to
  the terminal pixel lane, nothing else in it was touched)
- docs/fleet/status/glm2-dt1-full-pixel.md (new)
- docs/fleet/outbox/glm2-dt1-full-pixel.md (this file; carries the full per-file
  FNV table below)
- build/glm2-dt1-full-pixel/full-20261008-062428-b16f203e/ (gitignored: harness
  sources + gcc/clang binaries, per-file .bin/.ppm, report.json. Per-file .allbin
  canvases are hashed and cross-compiler-compared in memory, then deleted; their
  byte counts live in the report. Rerun run full-20261008-062452-9954454e = the
  determinism leg.)

VERIFY:
- Sweep headline (fresh, 2026-10-08):
  dt1 full-pixel sweep: 268/268 files PASS (262 v7.6 + 6 v4.1), gcc == clang on every file, 0 failures
    tiles=16944 decoded=16836 subtiles(flagsnz)=109152 iso25=8105 pixels=133295082 canvas_bytes=342760704
    fleet fnv(fnv_all words, run order) = 00d3ce11  palette: real ACT1 pal.dat
    artifacts: build/glm2-dt1-full-pixel/full-20261008-062428-b16f203e (6.6 s)
- Rerun (independent run dir): all 268 rows identical (tiles/decoded/subtiles/
  iso25/px/fnv_all/ppm0), same fleet fnv 00d3ce11.
- Per-version rollup: v4.1 6 files / 252 tiles / 176 dec / 3,230,590 px;
  v7.6 262 files / 16,692 tiles / 16,660 dec / 107,829 subtile flags / 8,105
  iso25 / 130,064,492 px. By act (v7.6 dec/px): ACT1 2561/19.9M, ACT2
  4091/30.0M, ACT3 3130/21.6M, ACT4 1912/13.4M, Guild 812/5.9M, expansion
  4154/39.2M.
- Duplicates observed (not failures): Kurast/sets.dt1 and BigCliff/cliffright.dt1
  ship byte-identical (same sha256) from two archives each; ACT4/Expansion/
  specials.dt1 vs expansion/specials.dt1 have DIFFERENT sha256 but decode to
  pixel-identical canvases (fnv_all cef3f26f) — byte-diff proposed below.
- make poc test runtime -> rc=0; python3 tools/repo_guard.py tree -> clean;
  python3 tests/glm_wave2/dt1_pixel_tier_test.py -v -> OK (predecessor suite
  untouched and green).

STATUS: done. The pixel tier's invariants hold at census scale: every one of
the 262 v7.6 + 6 v4.1 real DT1s fully decoded through the shipped production
decoder, cross-compiler-identical, census- and DT1_V41.md-count-agreeing,
subtile-permutation-clean (8,105 == the pixel tier's tree-wide count), and
palette-recomposition-checked per file. 133,295,082 decoded pixels, zero
failures, no minimality case ever needed.

PROPOSALS:
1. The pixel-identical specials.dt1 pair (tiles/ACT4/Expansion/specials.dt1 vs
   tiles/expansion/specials.dt1: different sha256, but identical 37-tile /
   252,173-px canvases, fnv_all cef3f26f): a byte-level diff would locate the
   divergence (header/padding vs payload) — census/dedup lane owner.
2. Wire dt1_pixel_tier_test.py + this driver into an optional make target: both
   SKIP cleanly without the sweep extract and cost ~2 s + ~7 s — the 268-row
   table below is a ready-made regression baseline for any future dt1.c change.
3. dt1.h grid_x/grid_y comment fix (from glm2-dt1-pixel-tier) still open with
   the dt1.c/dt1.h owner; this sweep adds nothing against it.

NEXT: nothing blocking; the table below is the regression baseline — rerun the
driver (~7 s) and diff fnv_all columns after any dt1.c change.

## Full per-file FNV table (268 files, run order)

Root-style columns, same meaning as DT1_PIXEL_TIER.md's sample table: fnv_all =
FNV-1a over the file's whole decoded index canvas; ppm0 = rgb FNV of the
palette-applied first tile (real ACT1 pal.dat); iso25 `-` for v4.1 (their
blocks are all RLE). Order: the 6 v4.1 files, then the v7.6 census sorted by
path. Generated from the run's report.json (glm2-dt1-full-pixel).

| ver | file | tiles | dec | iso25 | px | fnv_all | ppm0 |
|---|---|---|---|---|---|---|---|
| 4.1 | files/d2data/data/global/tiles/ACT1/BARRACKS/barracks.dt1 | 34 | 18 | - | 451380 | 23e80994 | b4574e25 |
| 4.1 | files/d2data/data/global/tiles/ACT1/BARRACKS/gargtrap.dt1 | 1 | 1 | - | 8189 | 3ad14a52 | 4867c9a9 |
| 4.1 | files/d2data/data/global/tiles/ACT1/CATACOMB/Catacombs.dt1 | 22 | 16 | - | 377246 | 427e73f5 | 0ee407ad |
| 4.1 | files/d2data/data/global/tiles/ACT1/CATHEDRL/Cathedrl.dt1 | 65 | 51 | - | 1039430 | c3de7154 | 25d82915 |
| 4.1 | files/d2data/data/global/tiles/ACT1/COURT/Court.dt1 | 76 | 44 | - | 1006704 | a3a89ea7 | e5f26c55 |
| 4.1 | files/d2data/data/global/tiles/ACT1/OUTDOORS/Outdoor1.dt1 | 54 | 46 | - | 347641 | de0d53c6 | df136795 |
| 7.6 | data/global/tiles/ACT1/BARRACKS/barset.dt1 | 17 | 17 | 0 | 179712 | 38887247 | cd0ae539 |
| 7.6 | data/global/tiles/ACT1/BARRACKS/basewall.dt1 | 27 | 27 | 0 | 354161 | b4708ee2 | 78a7d755 |
| 7.6 | data/global/tiles/ACT1/BARRACKS/exitdn.dt1 | 8 | 8 | 8 | 51200 | 74d4a179 | 317f9b55 |
| 7.6 | data/global/tiles/ACT1/BARRACKS/floor.dt1 | 29 | 29 | 29 | 185600 | 288c0851 | ff614025 |
| 7.6 | data/global/tiles/ACT1/BARRACKS/inviswal.dt1 | 19 | 19 | 0 | 137464 | 3ce4b972 | d13161bd |
| 7.6 | data/global/tiles/ACT1/BARRACKS/objects.dt1 | 61 | 59 | 0 | 209835 | 62df09cb | 5d6ad84d |
| 7.6 | data/global/tiles/ACT1/BARRACKS/stairup.dt1 | 8 | 8 | 0 | 109072 | eafb09f9 | ea382ccd |
| 7.6 | data/global/tiles/ACT1/BARRACKS/torture.dt1 | 14 | 14 | 0 | 53586 | 739f50b9 | fbfefe91 |
| 7.6 | data/global/tiles/ACT1/BARRACKS/warp.dt1 | 81 | 81 | 0 | 518400 | 7b3f26c5 | e6eec9c5 |
| 7.6 | data/global/tiles/ACT1/CATACOMB/andariel.dt1 | 54 | 54 | 36 | 405972 | f15a7a77 | b3e8cb41 |
| 7.6 | data/global/tiles/ACT1/CATACOMB/basewalls.dt1 | 54 | 54 | 0 | 510318 | 1f73c7cb | 9193ca49 |
| 7.6 | data/global/tiles/ACT1/CATACOMB/cathstr.dt1 | 4 | 4 | 0 | 52798 | e020d036 | db6cce61 |
| 7.6 | data/global/tiles/ACT1/CATACOMB/dwnstr.dt1 | 8 | 8 | 8 | 51200 | 52bb1521 | 16c839a1 |
| 7.6 | data/global/tiles/ACT1/CATACOMB/floor.dt1 | 24 | 24 | 24 | 153600 | 52eb23b2 | 7aac6ffd |
| 7.6 | data/global/tiles/ACT1/CATACOMB/upstr.dt1 | 4 | 4 | 0 | 56882 | 47fedf16 | eff86f2d |
| 7.6 | data/global/tiles/ACT1/CATHEDRL/alter.dt1 | 36 | 36 | 25 | 233412 | a9c20c8f | 7850346d |
| 7.6 | data/global/tiles/ACT1/CATHEDRL/coffers.dt1 | 28 | 28 | 0 | 331668 | d1de5105 | 7111ee89 |
| 7.6 | data/global/tiles/ACT1/CATHEDRL/column.dt1 | 1 | 1 | 0 | 21341 | 7f0e8e09 | b3dd3ed5 |
| 7.6 | data/global/tiles/ACT1/CATHEDRL/frescoes.dt1 | 20 | 20 | 0 | 253388 | 9372d333 | 10fbd379 |
| 7.6 | data/global/tiles/ACT1/CATHEDRL/rugs.dt1 | 26 | 26 | 26 | 166400 | bd16977a | 8ff2893d |
| 7.6 | data/global/tiles/ACT1/CATHEDRL/stained.dt1 | 17 | 17 | 0 | 215862 | 72129bd7 | f40717a9 |
| 7.6 | data/global/tiles/ACT1/CAVES/cave.dt1 | 212 | 212 | 196 | 1309221 | e5f57430 | e8c599dd |
| 7.6 | data/global/tiles/ACT1/CAVES/cavedr.dt1 | 44 | 44 | 22 | 277965 | 6db0d84b | cf5e41ed |
| 7.6 | data/global/tiles/ACT1/COURT/archwall.dt1 | 31 | 31 | 0 | 332366 | 572b8094 | f14fd269 |
| 7.6 | data/global/tiles/ACT1/COURT/floor.dt1 | 73 | 73 | 70 | 467196 | 83c53ff8 | 9527d005 |
| 7.6 | data/global/tiles/ACT1/COURT/outwall.dt1 | 25 | 25 | 0 | 312971 | a3c77b8b | 913a91b9 |
| 7.6 | data/global/tiles/ACT1/COURT/pboxwall.dt1 | 16 | 16 | 0 | 53187 | 9aa0225f | d4e157d5 |
| 7.6 | data/global/tiles/ACT1/COURT/plants2.dt1 | 36 | 36 | 10 | 215666 | 37698232 | 8c77467d |
| 7.6 | data/global/tiles/ACT1/Graveyard/graveyrd.dt1 | 104 | 104 | 17 | 596853 | 003d5bb2 | 5ee30c0d |
| 7.6 | data/global/tiles/ACT1/Monastry/facade.dt1 | 60 | 60 | 5 | 1388354 | 4ee9c4bf | f42f1cc5 |
| 7.6 | data/global/tiles/ACT1/OUTDOORS/blank.dt1 | 2 | 2 | 2 | 12800 | 765ba5c5 | d16459c5 |
| 7.6 | data/global/tiles/ACT1/OUTDOORS/border.dt1 | 22 | 22 | 0 | 133731 | 8e38761f | bb1370d5 |
| 7.6 | data/global/tiles/ACT1/OUTDOORS/bridge.dt1 | 60 | 60 | 40 | 388609 | 3c4809e4 | d9d21655 |
| 7.6 | data/global/tiles/ACT1/OUTDOORS/cairn.dt1 | 20 | 20 | 2 | 127957 | d392f509 | fc88f6a1 |
| 7.6 | data/global/tiles/ACT1/OUTDOORS/cliff1.dt1 | 13 | 13 | 0 | 399198 | 45b69a7d | 1ffe941d |
| 7.6 | data/global/tiles/ACT1/OUTDOORS/cliff2.dt1 | 13 | 13 | 0 | 384583 | 7c7a2b67 | 4a5cd7b1 |
| 7.6 | data/global/tiles/ACT1/OUTDOORS/corner.dt1 | 3 | 3 | 0 | 115153 | 24592bfc | 0defc20d |
| 7.6 | data/global/tiles/ACT1/OUTDOORS/cottages.dt1 | 157 | 157 | 58 | 960854 | 03c70859 | e6eec9c5 |
| 7.6 | data/global/tiles/ACT1/OUTDOORS/fallen.dt1 | 11 | 11 | 2 | 36670 | fa0e91b1 | 19e1c35d |
| 7.6 | data/global/tiles/ACT1/OUTDOORS/fence.dt1 | 23 | 23 | 0 | 116812 | b45e2755 | 12985ec1 |
| 7.6 | data/global/tiles/ACT1/OUTDOORS/objects.dt1 | 42 | 42 | 18 | 296143 | 43986d7e | dd3dc135 |
| 7.6 | data/global/tiles/ACT1/OUTDOORS/pond.dt1 | 16 | 16 | 6 | 102379 | e51147d7 | 675e9b75 |
| 7.6 | data/global/tiles/ACT1/OUTDOORS/puddle.dt1 | 24 | 24 | 3 | 153518 | 47e2ef35 | e4d9344d |
| 7.6 | data/global/tiles/ACT1/OUTDOORS/river.dt1 | 45 | 45 | 42 | 287998 | 9fa8e39f | 96f97d61 |
| 7.6 | data/global/tiles/ACT1/OUTDOORS/ruin.dt1 | 24 | 24 | 0 | 117709 | 8198b87e | 492f1181 |
| 7.6 | data/global/tiles/ACT1/OUTDOORS/stones.dt1 | 41 | 41 | 36 | 280968 | 16977e32 | bdf36fd5 |
| 7.6 | data/global/tiles/ACT1/OUTDOORS/stonewall.dt1 | 52 | 52 | 0 | 338945 | e9426cef | ac573bd1 |
| 7.6 | data/global/tiles/ACT1/OUTDOORS/swamp.dt1 | 138 | 138 | 7 | 877696 | c83614ef | b3b0d371 |
| 7.6 | data/global/tiles/ACT1/OUTDOORS/tome.dt1 | 9 | 9 | 0 | 46424 | 098e26e2 | fa100ea5 |
| 7.6 | data/global/tiles/ACT1/OUTDOORS/tower.dt1 | 59 | 59 | 13 | 609790 | fcd6e367 | 1e8f85c5 |
| 7.6 | data/global/tiles/ACT1/OUTDOORS/towerb.dt1 | 23 | 23 | 5 | 167087 | fc6601f6 | 794d5fd9 |
| 7.6 | data/global/tiles/ACT1/OUTDOORS/treegroups.dt1 | 21 | 21 | 0 | 365634 | 45fb54a4 | e40770ed |
| 7.6 | data/global/tiles/ACT1/Outdoors/cliff1.dt1 | 13 | 13 | 0 | 399458 | debbfdde | 1ffe941d |
| 7.6 | data/global/tiles/ACT1/Outdoors/corner.dt1 | 3 | 3 | 0 | 118320 | 35c9e9af | 069f3c95 |
| 7.6 | data/global/tiles/ACT1/TOWN/fence.dt1 | 31 | 31 | 0 | 330823 | 655d12b4 | 3f2ffedd |
| 7.6 | data/global/tiles/ACT1/TOWN/floor.dt1 | 144 | 144 | 142 | 921595 | 945e8578 | 0b51d14d |
| 7.6 | data/global/tiles/ACT1/TOWN/objects.dt1 | 91 | 91 | 16 | 533611 | 2b99352e | 7f3d33d5 |
| 7.6 | data/global/tiles/ACT1/TOWN/trees.dt1 | 117 | 110 | 0 | 288815 | 22b3ace3 | 5f6f2499 |
| 7.6 | data/global/tiles/ACT1/crypt/basewall.dt1 | 26 | 26 | 0 | 313707 | bf6c1e3b | 222cacc9 |
| 7.6 | data/global/tiles/ACT1/crypt/floor.dt1 | 30 | 30 | 30 | 192000 | 8f596886 | 61626779 |
| 7.6 | data/global/tiles/ACT1/tristram/town.dt1 | 157 | 156 | 59 | 1292579 | a85031d3 | 05bda909 |
| 7.6 | data/global/tiles/ACT2/Arcane/sanctuary.dt1 | 81 | 81 | 28 | 430335 | 90e364ff | ad9ab80d |
| 7.6 | data/global/tiles/ACT2/BigCliff/cliffleft.dt1 | 104 | 104 | 104 | 665600 | 32a92929 | 7523ce6d |
| 7.6 | data/global/tiles/ACT2/BigCliff/cliffmesa.dt1 | 69 | 69 | 69 | 441600 | ee6a969a | d908a679 |
| 7.6 | data/global/tiles/ACT2/BigCliff/cliffright.dt1 | 82 | 82 | 82 | 524800 | fba562fc | 36e4a369 |
| 7.6 | data/global/tiles/ACT2/BigCliff/cliffright.dt1 | 82 | 82 | 82 | 524800 | fba562fc | 36e4a369 |
| 7.6 | data/global/tiles/ACT2/BigCliff/corner.dt1 | 20 | 20 | 13 | 127989 | adf32655 | 1339bf39 |
| 7.6 | data/global/tiles/ACT2/BigCliff/kings.dt1 | 88 | 88 | 0 | 2237509 | 05f343d9 | 2e6e47c9 |
| 7.6 | data/global/tiles/ACT2/BigCliff/stairs.dt1 | 54 | 54 | 54 | 345600 | 5d19a823 | 36e4a369 |
| 7.6 | data/global/tiles/ACT2/BigCliff/taltombl.dt1 | 105 | 105 | 105 | 672000 | d66bf0da | b5932aa1 |
| 7.6 | data/global/tiles/ACT2/BigCliff/taltombr.dt1 | 132 | 132 | 132 | 844800 | 0375f2e3 | 2a03c419 |
| 7.6 | data/global/tiles/ACT2/BigCliff/tombcor.dt1 | 43 | 43 | 43 | 275200 | b451f1c5 | 94eafd31 |
| 7.6 | data/global/tiles/ACT2/BigCliff/tombleft.dt1 | 47 | 47 | 47 | 300800 | b00e712e | 20f0f051 |
| 7.6 | data/global/tiles/ACT2/BigCliff/tombrght.dt1 | 17 | 17 | 17 | 108800 | d2a526c8 | 63e50571 |
| 7.6 | data/global/tiles/ACT2/Maggot/den.dt1 | 69 | 69 | 0 | 567850 | af2ea967 | 5adcd1cd |
| 7.6 | data/global/tiles/ACT2/Maggot/entrance.dt1 | 30 | 30 | 16 | 211631 | 4c7475cd | d3215c75 |
| 7.6 | data/global/tiles/ACT2/Maggot/floor.dt1 | 67 | 67 | 52 | 428764 | 3b892407 | 4d0ec9c5 |
| 7.6 | data/global/tiles/ACT2/Maggot/hole.dt1 | 24 | 24 | 16 | 180296 | e5b805fe | 25751c61 |
| 7.6 | data/global/tiles/ACT2/Outdoors/bone.dt1 | 19 | 19 | 19 | 121600 | 97ae8fa4 | 8efb7034 |
| 7.6 | data/global/tiles/ACT2/Outdoors/dune.dt1 | 68 | 68 | 68 | 435200 | 13a2ddcf | 9e43fc79 |
| 7.6 | data/global/tiles/ACT2/Outdoors/head.dt1 | 19 | 19 | 13 | 131213 | 2c5ffe37 | f6bdae91 |
| 7.6 | data/global/tiles/ACT2/Outdoors/mesa.dt1 | 184 | 184 | 184 | 1177600 | f0d79fa5 | f39e30d9 |
| 7.6 | data/global/tiles/ACT2/Outdoors/oasis.dt1 | 162 | 162 | 162 | 1036800 | 6f0c1f19 | ec1b5dc5 |
| 7.6 | data/global/tiles/ACT2/Outdoors/palm.dt1 | 26 | 26 | 0 | 111490 | a76d676d | b87239f1 |
| 7.6 | data/global/tiles/ACT2/Outdoors/path.dt1 | 67 | 67 | 67 | 428800 | 89253965 | faeb369d |
| 7.6 | data/global/tiles/ACT2/Outdoors/prickly.dt1 | 52 | 52 | 0 | 146133 | f49f7375 | 745cd379 |
| 7.6 | data/global/tiles/ACT2/Outdoors/rocks.dt1 | 76 | 76 | 75 | 486360 | 7b4f6106 | ed00a179 |
| 7.6 | data/global/tiles/ACT2/Outdoors/scrub.dt1 | 13 | 13 | 0 | 34351 | bb8fee30 | 6bb016a1 |
| 7.6 | data/global/tiles/ACT2/Outdoors/smcliff.dt1 | 17 | 17 | 16 | 108799 | b5d5fb06 | 937d5101 |
| 7.6 | data/global/tiles/ACT2/Outdoors/tombent.dt1 | 23 | 23 | 0 | 236622 | 5bb33069 | ca27123d |
| 7.6 | data/global/tiles/ACT2/Outdoors/village.dt1 | 45 | 45 | 8 | 240745 | 7d6cdedd | c18274dd |
| 7.6 | data/global/tiles/ACT2/Outdoors/viper.dt1 | 12 | 12 | 4 | 149698 | a26d1b94 | 30336dc9 |
| 7.6 | data/global/tiles/ACT2/Outdoors/wagon.dt1 | 45 | 45 | 38 | 263762 | 703e1c64 | 19ddaced |
| 7.6 | data/global/tiles/ACT2/Palace/cellar.dt1 | 82 | 82 | 0 | 620117 | 7bfb0f60 | e5469961 |
| 7.6 | data/global/tiles/ACT2/Palace/cellflr.dt1 | 81 | 81 | 77 | 518324 | df312fbb | 51e23765 |
| 7.6 | data/global/tiles/ACT2/Palace/harem.dt1 | 31 | 31 | 0 | 248813 | a5b6201d | 763a7255 |
| 7.6 | data/global/tiles/ACT2/Palace/harement.dt1 | 18 | 18 | 4 | 146991 | 906e41ff | e761df99 |
| 7.6 | data/global/tiles/ACT2/Palace/haremflr.dt1 | 41 | 41 | 41 | 262400 | a7df82f3 | c06f7931 |
| 7.6 | data/global/tiles/ACT2/Palace/haremstair.dt1 | 16 | 16 | 16 | 102400 | 1bba2b8d | 08671225 |
| 7.6 | data/global/tiles/ACT2/Palace/inviswal.dt1 | 5 | 5 | 0 | 95919 | bacb6ea2 | 089a854d |
| 7.6 | data/global/tiles/ACT2/Palace/palace.dt1 | 98 | 98 | 38 | 790691 | 25e7678c | 1b0b3c29 |
| 7.6 | data/global/tiles/ACT2/Palace/sub-har.dt1 | 45 | 45 | 0 | 362809 | 56433e63 | c9f38b2d |
| 7.6 | data/global/tiles/ACT2/Palace/sub-harflr.dt1 | 127 | 127 | 127 | 812800 | 52db60cb | 38133921 |
| 7.6 | data/global/tiles/ACT2/Palace/wall.dt1 | 13 | 13 | 0 | 153046 | d93da6dd | c1e5d4e5 |
| 7.6 | data/global/tiles/ACT2/Ruin/column.dt1 | 34 | 34 | 0 | 246312 | c067313e | 430380d1 |
| 7.6 | data/global/tiles/ACT2/Ruin/ground.dt1 | 108 | 108 | 108 | 691200 | 40e95e19 | 13e403a5 |
| 7.6 | data/global/tiles/ACT2/Sewer/chamb.dt1 | 32 | 32 | 13 | 260813 | 50dd51df | 84699545 |
| 7.6 | data/global/tiles/ACT2/Sewer/items.dt1 | 15 | 15 | 9 | 74174 | 6675e0fe | 94be9e99 |
| 7.6 | data/global/tiles/ACT2/Sewer/radament.dt1 | 22 | 22 | 18 | 131207 | 44bd5747 | 60788c9d |
| 7.6 | data/global/tiles/ACT2/Sewer/walls.dt1 | 41 | 41 | 8 | 369773 | e9354711 | 4285e8d6 |
| 7.6 | data/global/tiles/ACT2/Tomb/columns.dt1 | 11 | 11 | 5 | 73211 | e508bb60 | bedd35d1 |
| 7.6 | data/global/tiles/ACT2/Tomb/duriel.dt1 | 130 | 130 | 100 | 994096 | af7e9909 | 494a7fad |
| 7.6 | data/global/tiles/ACT2/Tomb/secret.dt1 | 4 | 4 | 0 | 47555 | 97ec58ee | 58f810d5 |
| 7.6 | data/global/tiles/ACT2/Tomb/serpent.dt1 | 133 | 133 | 113 | 924055 | a3835838 | cc5bb795 |
| 7.6 | data/global/tiles/ACT2/Tomb/stairs.dt1 | 6 | 6 | 0 | 86255 | 7bc59e13 | 57953ca1 |
| 7.6 | data/global/tiles/ACT2/Tomb/statuerm.dt1 | 22 | 22 | 0 | 274666 | 074a9208 | acf23c51 |
| 7.6 | data/global/tiles/ACT2/Tomb/talrasha.dt1 | 279 | 271 | 183 | 1423219 | 2c510faa | 0cbee759 |
| 7.6 | data/global/tiles/ACT2/Tomb/things.dt1 | 41 | 41 | 12 | 201919 | 73a94d4a | ad093161 |
| 7.6 | data/global/tiles/ACT2/Tomb/tomb.dt1 | 104 | 104 | 53 | 897127 | 50444fbb | 52619b6d |
| 7.6 | data/global/tiles/ACT2/Tomb/tombsteps.dt1 | 24 | 24 | 8 | 144114 | af91b198 | 037e639d |
| 7.6 | data/global/tiles/ACT2/Tomb/treasure.dt1 | 61 | 61 | 0 | 762135 | 57a243b3 | 1351d44d |
| 7.6 | data/global/tiles/ACT2/Town/build.dt1 | 72 | 72 | 3 | 926500 | ed475a87 | da56fcf5 |
| 7.6 | data/global/tiles/ACT2/Town/canal.dt1 | 165 | 165 | 155 | 1047713 | 94221c28 | a80b07e5 |
| 7.6 | data/global/tiles/ACT2/Town/curbs.dt1 | 16 | 16 | 0 | 25551 | 87cce1ef | db759c79 |
| 7.6 | data/global/tiles/ACT2/Town/gate.dt1 | 8 | 8 | 0 | 141094 | 36401f8a | d998d5f9 |
| 7.6 | data/global/tiles/ACT2/Town/ground.dt1 | 60 | 60 | 60 | 384000 | 5ab31b8c | a17e205d |
| 7.6 | data/global/tiles/ACT2/Town/guard.dt1 | 8 | 8 | 0 | 161278 | 03752cc5 | 55d65c49 |
| 7.6 | data/global/tiles/ACT2/Town/shop.dt1 | 54 | 54 | 4 | 419313 | 6577169f | befae14d |
| 7.6 | data/global/tiles/ACT2/Town/tavern.dt1 | 121 | 121 | 40 | 876369 | e3dcbd93 | ace96eb1 |
| 7.6 | data/global/tiles/ACT2/Town/wagon.dt1 | 3 | 3 | 0 | 33126 | 45439a56 | 72a755fd |
| 7.6 | data/global/tiles/ACT2/Town/walls.dt1 | 26 | 26 | 0 | 292402 | d75eed61 | c949fdfd |
| 7.6 | data/global/tiles/ACT3/Docktown/boat.dt1 | 60 | 60 | 56 | 384484 | 0e8bd54e | 300bd409 |
| 7.6 | data/global/tiles/ACT3/Docktown/bridge.dt1 | 59 | 59 | 51 | 369298 | 431b9464 | 82d774ad |
| 7.6 | data/global/tiles/ACT3/Docktown/docks.dt1 | 64 | 64 | 64 | 409600 | a973da84 | 0ea6f899 |
| 7.6 | data/global/tiles/ACT3/Docktown/huts.dt1 | 97 | 97 | 69 | 775622 | 32542979 | 890b70dd |
| 7.6 | data/global/tiles/ACT3/Docktown/market.dt1 | 35 | 35 | 14 | 340067 | db84c771 | 31b07819 |
| 7.6 | data/global/tiles/ACT3/Docktown/pyramid.dt1 | 18 | 18 | 8 | 219906 | 1d577082 | 688074c1 |
| 7.6 | data/global/tiles/ACT3/Docktown/ruinflr.dt1 | 179 | 179 | 177 | 1156040 | bb73813e | d9c169a1 |
| 7.6 | data/global/tiles/ACT3/Docktown/ruinwall.dt1 | 46 | 46 | 0 | 228024 | 3b832ccf | 9d789c79 |
| 7.6 | data/global/tiles/ACT3/Docktown/shack.dt1 | 98 | 98 | 47 | 844474 | 42388edf | ceeef339 |
| 7.6 | data/global/tiles/ACT3/Ground/darkgrass.dt1 | 60 | 60 | 60 | 384000 | e837df03 | ae8accc9 |
| 7.6 | data/global/tiles/ACT3/Ground/darkmud.dt1 | 78 | 78 | 74 | 487097 | c76512b5 | 860607a1 |
| 7.6 | data/global/tiles/ACT3/Ground/drymud.dt1 | 67 | 67 | 67 | 428800 | 43b16d7b | 94eca189 |
| 7.6 | data/global/tiles/ACT3/Ground/greenmud.dt1 | 41 | 41 | 41 | 262400 | dedddcc4 | d4f3f491 |
| 7.6 | data/global/tiles/ACT3/Jungle/dungent.dt1 | 61 | 61 | 57 | 402804 | e6995c20 | f553c2c1 |
| 7.6 | data/global/tiles/ACT3/Jungle/dungeon.dt1 | 183 | 183 | 88 | 1228151 | 35445af1 | 61688bad |
| 7.6 | data/global/tiles/ACT3/Jungle/pygmy.dt1 | 29 | 29 | 13 | 154971 | 2f56052d | 2b222f35 |
| 7.6 | data/global/tiles/ACT3/Jungle/ruin.dt1 | 75 | 75 | 24 | 386188 | 3542323b | ec8781a1 |
| 7.6 | data/global/tiles/ACT3/Jungle/treegrp.dt1 | 24 | 24 | 0 | 617322 | 93d94f96 | d21a47ed |
| 7.6 | data/global/tiles/ACT3/Jungle/trees.dt1 | 189 | 189 | 18 | 829399 | c1d134f3 | 853c6ff5 |
| 7.6 | data/global/tiles/ACT3/Kurast/floors.dt1 | 61 | 61 | 35 | 301479 | e09cfd37 | 1aa74959 |
| 7.6 | data/global/tiles/ACT3/Kurast/huts.dt1 | 97 | 97 | 14 | 520397 | d12fe778 | 36ad3d71 |
| 7.6 | data/global/tiles/ACT3/Kurast/interior.dt1 | 73 | 73 | 0 | 794479 | 4e80bd9e | aec96a51 |
| 7.6 | data/global/tiles/ACT3/Kurast/roofs.dt1 | 205 | 205 | 51 | 1013845 | a12f5569 | 85064a29 |
| 7.6 | data/global/tiles/ACT3/Kurast/sets.dt1 | 29 | 29 | 25 | 180234 | f9541edd | 008bffb5 |
| 7.6 | data/global/tiles/ACT3/Kurast/sets.dt1 | 29 | 29 | 25 | 180234 | f9541edd | 008bffb5 |
| 7.6 | data/global/tiles/ACT3/Kurast/terraces.dt1 | 105 | 105 | 69 | 503503 | 8f116734 | 790c780d |
| 7.6 | data/global/tiles/ACT3/Kurast/walls.dt1 | 112 | 112 | 0 | 1187572 | 7c2be432 | aa937ed5 |
| 7.6 | data/global/tiles/ACT3/River/pool.dt1 | 25 | 25 | 25 | 160000 | 329bc8a7 | 60740c59 |
| 7.6 | data/global/tiles/ACT3/River/rivbank.dt1 | 326 | 326 | 326 | 2086400 | 59de4aca | 194dca89 |
| 7.6 | data/global/tiles/ACT3/Sewer/floors.dt1 | 49 | 49 | 49 | 313600 | a0539667 | bee0a891 |
| 7.6 | data/global/tiles/ACT3/Sewer/walls.dt1 | 29 | 29 | 0 | 286996 | 816da880 | 87b76a45 |
| 7.6 | data/global/tiles/ACT3/Spider/lair.dt1 | 109 | 109 | 55 | 905005 | b3cea9ed | 33834279 |
| 7.6 | data/global/tiles/ACT3/Spider/lair.dt1 | 109 | 109 | 55 | 905005 | 3fb6578d | 36b136a5 |
| 7.6 | data/global/tiles/ACT3/Spider/spiderent.dt1 | 66 | 66 | 64 | 423484 | bbea1fb9 | 750f63ad |
| 7.6 | data/global/tiles/ACT3/Travincal/floors.dt1 | 55 | 55 | 53 | 347802 | d1f82ffd | 8ceb847d |
| 7.6 | data/global/tiles/ACT3/Travincal/gate.dt1 | 23 | 23 | 0 | 298359 | 4d470a80 | f7fbf4e1 |
| 7.6 | data/global/tiles/ACT3/Travincal/terraces.dt1 | 120 | 120 | 98 | 668603 | 8f4c5a6b | 13bb43e9 |
| 7.6 | data/global/tiles/ACT3/Travincal/walls.dt1 | 45 | 45 | 0 | 621652 | c1a19afa | c1ade7c9 |
| 7.6 | data/global/tiles/ACT4/Diab/bridge.dt1 | 82 | 82 | 43 | 404419 | 8c2dbd4c | e89dc43d |
| 7.6 | data/global/tiles/ACT4/Diab/floor.dt1 | 295 | 295 | 211 | 1722747 | f8bee634 | 83b39dc1 |
| 7.6 | data/global/tiles/ACT4/Diab/walls.dt1 | 48 | 48 | 0 | 735612 | 6b88c97b | 9ab25669 |
| 7.6 | data/global/tiles/ACT4/Expansion/specials.dt1 | 37 | 37 | 16 | 252173 | cef3f26f | 5be5f891 |
| 7.6 | data/global/tiles/ACT4/Fort/exterior.dt1 | 55 | 55 | 12 | 512646 | 99e63d65 | 52dfc1a9 |
| 7.6 | data/global/tiles/ACT4/Fort/foregate.dt1 | 64 | 64 | 27 | 706316 | 5861f2c5 | 1c034041 |
| 7.6 | data/global/tiles/ACT4/Fort/interior.dt1 | 30 | 30 | 18 | 310844 | a074be71 | 60227f31 |
| 7.6 | data/global/tiles/ACT4/Fort/plaza.dt1 | 78 | 78 | 58 | 476747 | 8b56dec3 | 2cebd741 |
| 7.6 | data/global/tiles/ACT4/Lava/extwalls.dt1 | 29 | 29 | 0 | 257963 | f59e28df | f83b4559 |
| 7.6 | data/global/tiles/ACT4/Lava/floor.dt1 | 494 | 494 | 295 | 2675607 | 4734ebec | 7be5d3bd |
| 7.6 | data/global/tiles/ACT4/Lava/floornew.dt1 | 198 | 198 | 113 | 1119749 | 810529d1 | 5f2edea1 |
| 7.6 | data/global/tiles/ACT4/Lava/intwalls.dt1 | 30 | 30 | 0 | 271531 | ed4e2688 | bd8b6a21 |
| 7.6 | data/global/tiles/ACT4/Lava/rocks.dt1 | 22 | 22 | 0 | 100048 | 8cf06c70 | a3771069 |
| 7.6 | data/global/tiles/ACT4/Lava/specials.dt1 | 18 | 18 | 0 | 183076 | 74491972 | 3fa8bedd |
| 7.6 | data/global/tiles/ACT4/Lava/walls.dt1 | 44 | 44 | 0 | 354788 | 5d6cb0be | b86478ed |
| 7.6 | data/global/tiles/ACT4/Mesa/arch_walls.dt1 | 12 | 12 | 0 | 135771 | d525f919 | fbb666a9 |
| 7.6 | data/global/tiles/ACT4/Mesa/brick_walls.dt1 | 31 | 31 | 0 | 225428 | 76889477 | 07310921 |
| 7.6 | data/global/tiles/ACT4/Mesa/chain_walls.dt1 | 26 | 26 | 0 | 202336 | 372e8e4b | f631a191 |
| 7.6 | data/global/tiles/ACT4/Mesa/dist_wall.dt1 | 23 | 23 | 0 | 346850 | 9b0c7ff5 | 105f4115 |
| 7.6 | data/global/tiles/ACT4/Mesa/floor.dt1 | 215 | 215 | 133 | 1225019 | 2637cfc0 | 3b0aa0f9 |
| 7.6 | data/global/tiles/ACT4/Mesa/inv_wall.dt1 | 24 | 24 | 0 | 595606 | 2cf481ec | 46e46445 |
| 7.6 | data/global/tiles/ACT4/Mesa/stairs.dt1 | 20 | 20 | 0 | 91973 | be36077f | c9f6c8ad |
| 7.6 | data/global/tiles/ACT4/Mesa/surf_struct.dt1 | 14 | 14 | 0 | 145255 | 47345453 | fa1c5c21 |
| 7.6 | data/global/tiles/ACT4/Mesa/surf_wall.dt1 | 22 | 22 | 0 | 371368 | c748b507 | 7869e5c1 |
| 7.6 | data/global/tiles/ACT4/Mesa/weird.dt1 | 1 | 1 | 0 | 10024 | 113079dd | 616a3189 |
| 7.6 | data/global/tiles/Guild/cottages/cottwalls.dt1 | 156 | 156 | 58 | 958658 | 126d11bb | 34675dc5 |
| 7.6 | data/global/tiles/Guild/house1/ext.dt1 | 59 | 59 | 0 | 745366 | 8a68c986 | f11b1fb5 |
| 7.6 | data/global/tiles/Guild/house1/int.dt1 | 44 | 44 | 12 | 372953 | 6d041bd4 | 4d9ce239 |
| 7.6 | data/global/tiles/Guild/house2/ext.dt1 | 32 | 32 | 0 | 293290 | 1ebf4c4a | 128b52fd |
| 7.6 | data/global/tiles/Guild/house2/int.dt1 | 45 | 45 | 10 | 386921 | b6d0054a | 8cee54bd |
| 7.6 | data/global/tiles/Guild/house2/roof.dt1 | 77 | 77 | 33 | 280890 | 566c7f1b | e0729d49 |
| 7.6 | data/global/tiles/Guild/outdoors/cliff.dt1 | 19 | 19 | 0 | 588296 | d5af25bf | 70d5cbc9 |
| 7.6 | data/global/tiles/Guild/outdoors/floor.dt1 | 156 | 156 | 138 | 999605 | d43d346a | b33e0f4d |
| 7.6 | data/global/tiles/Guild/outdoors/stones.dt1 | 41 | 41 | 36 | 280968 | c5f0583c | 6c15596d |
| 7.6 | data/global/tiles/Guild/outdoors/stonewall.dt1 | 52 | 52 | 0 | 338945 | 0a82e144 | 697608ed |
| 7.6 | data/global/tiles/Guild/outdoors/treegroups.dt1 | 21 | 21 | 0 | 365634 | 28bbd7a2 | 08d39a85 |
| 7.6 | data/global/tiles/Guild/outdoors/trees.dt1 | 117 | 110 | 0 | 288815 | a2ce0c46 | f1023f9d |
| 7.6 | data/global/tiles/expansion/BaalLair/floor.dt1 | 198 | 197 | 132 | 1200216 | 44a1db3e | a9c5e1e5 |
| 7.6 | data/global/tiles/expansion/BaalLair/throne.dt1 | 46 | 46 | 17 | 376860 | e9ec3c5a | 0c93e829 |
| 7.6 | data/global/tiles/expansion/BaalLair/underflr.dt1 | 34 | 34 | 27 | 220161 | 7ec1dbce | 27047bb9 |
| 7.6 | data/global/tiles/expansion/BaalLair/underwall.dt1 | 70 | 70 | 0 | 792644 | bc513473 | ac1c71cd |
| 7.6 | data/global/tiles/expansion/BaalLair/walls.dt1 | 70 | 70 | 0 | 800634 | 2317c18d | ca41657d |
| 7.6 | data/global/tiles/expansion/BaalLair/worldstone.dt1 | 125 | 125 | 22 | 1575476 | 632455f7 | 74cdd0a3 |
| 7.6 | data/global/tiles/expansion/Icecave/exterior.dt1 | 32 | 32 | 20 | 712726 | 8dd89979 | efe424f1 |
| 7.6 | data/global/tiles/expansion/Icecave/interior.dt1 | 288 | 288 | 126 | 2263839 | deb615ff | 95c8828d |
| 7.6 | data/global/tiles/expansion/Icecave/warps.dt1 | 6 | 6 | 0 | 38400 | 0b1288ed | 1242fbf5 |
| 7.6 | data/global/tiles/expansion/MountainTop/columns.dt1 | 37 | 37 | 0 | 306465 | 21d79efa | 961b274d |
| 7.6 | data/global/tiles/expansion/MountainTop/entrance.dt1 | 28 | 28 | 12 | 431982 | c91c0ca9 | 8d1b0f55 |
| 7.6 | data/global/tiles/expansion/MountainTop/floor.dt1 | 76 | 76 | 59 | 486298 | 581644fd | c5f9c085 |
| 7.6 | data/global/tiles/expansion/Siege/ascendors.dt1 | 80 | 80 | 26 | 511693 | e09682d0 | dc7b4959 |
| 7.6 | data/global/tiles/expansion/Siege/barricade.dt1 | 7 | 7 | 0 | 72663 | bef65955 | 89616c05 |
| 7.6 | data/global/tiles/expansion/Siege/battle.dt1 | 122 | 122 | 49 | 926507 | 91a35664 | 1e139be5 |
| 7.6 | data/global/tiles/expansion/Siege/building.dt1 | 121 | 121 | 33 | 608671 | 954cde72 | 086cb1e5 |
| 7.6 | data/global/tiles/expansion/Siege/camp.dt1 | 83 | 83 | 5 | 415938 | 9303d759 | 12836f59 |
| 7.6 | data/global/tiles/expansion/Siege/cliff.dt1 | 125 | 125 | 2 | 4555048 | 400bfe58 | 5599915d |
| 7.6 | data/global/tiles/expansion/Siege/fence.dt1 | 33 | 33 | 0 | 155965 | 05eca757 | 2f0ca4bd |
| 7.6 | data/global/tiles/expansion/Siege/fortified.dt1 | 14 | 14 | 0 | 340106 | b7fb6a70 | 75a4a7e9 |
| 7.6 | data/global/tiles/expansion/Siege/ground.dt1 | 75 | 75 | 45 | 479821 | 5a59e282 | 991ca3c9 |
| 7.6 | data/global/tiles/expansion/Siege/hellgate.dt1 | 94 | 94 | 28 | 1016241 | 1f7d296c | db78ddf5 |
| 7.6 | data/global/tiles/expansion/Siege/path.dt1 | 67 | 67 | 10 | 428530 | 1f906d5e | 51b985d1 |
| 7.6 | data/global/tiles/expansion/Siege/pens.dt1 | 31 | 31 | 1 | 163019 | 7b40020b | a1d68419 |
| 7.6 | data/global/tiles/expansion/Siege/pinetree.dt1 | 23 | 23 | 0 | 88230 | 16fb8de1 | 841fdc6d |
| 7.6 | data/global/tiles/expansion/Siege/rockcliff.dt1 | 57 | 57 | 0 | 3198024 | 0eca9e47 | 13006381 |
| 7.6 | data/global/tiles/expansion/Siege/rockclifffloor.dt1 | 145 | 145 | 76 | 875165 | 02272c3e | 87a750b9 |
| 7.6 | data/global/tiles/expansion/Siege/rocks.dt1 | 28 | 28 | 0 | 175622 | fd4234c7 | 3170ee3d |
| 7.6 | data/global/tiles/expansion/Siege/shrub.dt1 | 15 | 15 | 0 | 58459 | a522d172 | 864b7441 |
| 7.6 | data/global/tiles/expansion/Siege/snow.dt1 | 174 | 174 | 133 | 1106794 | 81d6e919 | 1377cd19 |
| 7.6 | data/global/tiles/expansion/Siege/special.dt1 | 2 | 2 | 0 | 12800 | 53de0fc5 | e6eec9c5 |
| 7.6 | data/global/tiles/expansion/Siege/spike.dt1 | 32 | 32 | 32 | 204800 | d43f8319 | 39f06ff5 |
| 7.6 | data/global/tiles/expansion/Siege/temptile.dt1 | 82 | 82 | 4 | 680305 | 2f9fe1e2 | bc22c115 |
| 7.6 | data/global/tiles/expansion/Siege/trees.dt1 | 143 | 143 | 0 | 535175 | 2bd89b9e | 9a5cbfd1 |
| 7.6 | data/global/tiles/expansion/Siege/trench.dt1 | 88 | 88 | 55 | 563129 | a2d94c03 | 5d1a65f1 |
| 7.6 | data/global/tiles/expansion/Town/blacksmith.dt1 | 35 | 35 | 5 | 198246 | 795cf37f | 90c1b491 |
| 7.6 | data/global/tiles/expansion/Town/buildings.dt1 | 222 | 221 | 53 | 1861764 | 2594a3ea | d632946d |
| 7.6 | data/global/tiles/expansion/Town/buildingses.dt1 | 229 | 228 | 53 | 1901832 | 3f64402f | d632946d |
| 7.6 | data/global/tiles/expansion/Town/clutter.dt1 | 11 | 11 | 0 | 60476 | 6cd32d79 | caeb696d |
| 7.6 | data/global/tiles/expansion/Town/collision.dt1 | 48 | 48 | 0 | 176340 | 172a8389 | 10aae880 |
| 7.6 | data/global/tiles/expansion/Town/ground.dt1 | 199 | 199 | 160 | 1249702 | 7535d9d9 | d3f84b85 |
| 7.6 | data/global/tiles/expansion/Town/keepwall.dt1 | 54 | 54 | 0 | 1580899 | 6b1bf6f9 | 5ca0ebd9 |
| 7.6 | data/global/tiles/expansion/Town/maingate.dt1 | 28 | 28 | 0 | 220412 | 0a0d4191 | 59c9464d |
| 7.6 | data/global/tiles/expansion/Town/otherwalls.dt1 | 13 | 13 | 0 | 47794 | 9878b8b0 | 111f6a81 |
| 7.6 | data/global/tiles/expansion/Town/rkwall.dt1 | 22 | 22 | 0 | 1010297 | 6183924e | 12bda2f9 |
| 7.6 | data/global/tiles/expansion/Town/shrine.dt1 | 5 | 5 | 0 | 64684 | 0168745f | b5bd12cb |
| 7.6 | data/global/tiles/expansion/Town/tent.dt1 | 58 | 58 | 3 | 346901 | ef66bc3b | 19ea63ad |
| 7.6 | data/global/tiles/expansion/Town/trees.dt1 | 25 | 25 | 0 | 41047 | fb1811d8 | c3dee96d |
| 7.6 | data/global/tiles/expansion/Town/walls.dt1 | 15 | 15 | 0 | 389226 | 2db90a9d | fb91e4b5 |
| 7.6 | data/global/tiles/expansion/Town/walls2.dt1 | 47 | 47 | 0 | 360224 | 15a34793 | 3bd18b49 |
| 7.6 | data/global/tiles/expansion/Town/waypt.dt1 | 9 | 9 | 8 | 57323 | 6d4be86f | 4686a30c |
| 7.6 | data/global/tiles/expansion/Wildtemple/entrance.dt1 | 198 | 194 | 71 | 1150692 | 6d690cb8 | c3ddc499 |
| 7.6 | data/global/tiles/expansion/Wildtemple/interior.dt1 | 173 | 173 | 52 | 1304519 | e879ce96 | eccebad9 |
| 7.6 | data/global/tiles/expansion/ruins/furnish.dt1 | 27 | 27 | 19 | 153791 | 83de3fda | 59b0260d |
| 7.6 | data/global/tiles/expansion/ruins/walls.dt1 | 55 | 55 | 0 | 377961 | e55b4d3c | 1a3cf6ad |
| 7.6 | data/global/tiles/expansion/specials.dt1 | 37 | 37 | 16 | 252173 | cef3f26f | 5be5f891 |
