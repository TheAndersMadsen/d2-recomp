# w13-map-assets status

Current task: DONE this wave — inherited DT1/DS1 package recovered,
verified, documented. See READY below.

## What happened

- Predecessor w12-map-assets left no status/outbox (provider rate limit,
  no result). The six owned runtime files existed as untracked complete
  drafts (timestamps 16:37–17:01 today); they were preserved untouched
  except three comment-only doc-pointer fixes (see below).
- Verified the package end to end: both synthetic suites compile clean
  with gcc AND clang at `-std=c11 -O0 -g -Wall -Wextra -Werror`, pass on
  both, pass under ASan+UBSan (incl. every-byte truncation/garble fuzz
  loops), and are byte-deterministic across runs (gcc vs clang outputs
  `cmp`-equal).
- Shared-rule integration: `make BUILD_DIR=build/w13-map-assets/mk
  runtime-module-dt1 runtime-module-ds1` -> `PASS runtime/dt1`,
  `PASS runtime/ds1`. No Makefile change needed (wildcard rule already
  picks the tests up; tests link module + address_space only).
- Real-data smokes (private, gitignored `build/assets/map/` inputs —
  no game bytes tracked or published): townN1.ds1 v18 57x41 parses
  fully (layerhash=63df7e45, deterministic); floor/fence/trees/objects
  .dt1 (144/31/117/91 tiles) all parse+decode deterministically;
  floor tile 0 rendered with pal.dat to
  `build/w13-map-assets/floor_tile0.png` — visually correct isometric
  town floor wedge.
- The only code defect found was documentation: headers/source cited
  `docs/reversing/MAP_FORMATS.md`, which does not exist and is owned by
  nobody. Fixed comment-only in my three owned files to point at
  `docs/reversing/MAP_ASSETS.md` (written this wave). No algorithmic
  regression found — no other changes were necessary.
- `python3 tools/repo_guard.py tree` -> clean (0 violations).

## Verified results (commands + key output)

    build/w13-map-assets/dt1_test_gcc     -> runtime dt1: PASS (exit 0)
    build/w13-map-assets/dt1_test_clang   -> runtime dt1: PASS (exit 0)
    build/w13-map-assets/ds1_test_gcc     -> runtime ds1: PASS (exit 0)
    build/w13-map-assets/ds1_test_clang   -> runtime ds1: PASS (exit 0)
    build/w13-map-assets/dt1_test_san     -> runtime dt1: PASS (ASan+UBSan)
    build/w13-map-assets/ds1_test_san     -> runtime ds1: PASS (ASan+UBSan)
    make BUILD_DIR=build/w13-map-assets/mk runtime-module-dt1 \
      runtime-module-ds1                  -> PASS runtime/dt1, PASS runtime/ds1
    build/w13-map-assets/ds1_test_gcc build/assets/map/townN1.ds1
      -> version 18, 57x41 act=0 subst=0, files=8 walls=2 floors=1
         objects=41 npcs=5, streams=6, layerhash=63df7e45 (deterministic)
    build/w13-map-assets/dt1_test_gcc build/assets/map/floor.dt1 \
      build/assets/map/pal.dat build/w13-map-assets/floor_tile0.ppm 0
      -> 144 tiles, per-tile FNV hashes deterministic, PPM/PNG render OK
    python3 tools/repo_guard.py tree -> clean — 0 violations

Private artifacts under `build/w13-map-assets/` (gitignored).

## Open questions escalated

- DS1 v18 `act` raw-value semantics (0-based vs 1-based) — documented in
  MAP_ASSETS.md "Known open questions"; outbox note to root. Not blocking.
- Orientation bytes 16..19 ("lower wall") never observed in the sampled
  1.14 files; package treats orientation as opaque data — safe either way.
- `.tg1 -> .dt1` tileset mapping is a DRLG/pipeline concern, not ours.

## READY TO COMMIT

Files (all complete and green; the six runtime files are currently
UNTRACKED and need `git add` to enter git at all):

- runtime/include/d2r/dt1.h
- runtime/include/d2r/ds1.h
- runtime/src/dt1.c
- runtime/src/dt1_test.c
- runtime/src/ds1.c
- runtime/src/ds1_test.c
- docs/reversing/MAP_ASSETS.md
- docs/fleet/status/w13-map-assets.md
- docs/fleet/outbox/w13-map-assets.md

Verify commands for the orchestrator (re-run):

    make BUILD_DIR=build/w13-map-assets/orch runtime-module-dt1 runtime-module-ds1
    # expect: "PASS runtime/dt1" and "PASS runtime/ds1", aggregate exit 0
    python3 tools/repo_guard.py tree
    # expect: clean

Limitations: real-data evidence covers 1 DS1 (v18 town preset) + 4 DT1s
from the already-extracted private map set; not a full corpus sweep (per
brief). No gameplay/boot claims made or implied — boot owner's domain.
