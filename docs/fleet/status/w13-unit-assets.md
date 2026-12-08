# w13-unit-assets status (wave 13)

Current task: DONE — verified the inherited COF/AnimData/unit-composition
package; authored the missing owned doc `docs/reversing/UNIT_ASSETS.md`.
No source changes were needed: zero mechanical parser/test problems found.
The wave12 predecessor attempt (w12-unit-assets) left no status/outbox and
no partial changes (all 9 owned runtime files were still untracked from
their original authoring); asset-finisher's wave10 notes were read and
their DEPS_unitcomp dependency is in place (Makefile line 495).

## Verified results (2026-10-07, this worktree)

All builds `nice -n 10`, one compiler at a time, private outputs under
`build/w13-unit-assets/`. Inputs frozen (sha256 in
`build/w13-unit-assets/hashes/inputs.sha256` and
`smoke_inputs.sha256`; smoke outputs in `smoke_outputs.sha256`).

1. Direct gcc 16.1.1 and clang 22.1.8, `-std=c11 -Wall -Wextra -Werror
   -pedantic`: cof/animdata/unitcomp suites compile clean and pass.
2. Shared build path (the `make runtime` rule, private
   `BUILD_DIR=build/w13-unit-assets/mk`): all three test targets build
   via `DEPS_unitcomp` and pass.
3. ASan/UBSan (clang, `-fno-sanitize-recover=all`): all three suites
   plus one full real-data smoke run clean, exit 0.
4. Real-data smoke on the pre-extracted gitignored `build/assets` tree
   (1.14d data, inputs hashed, game bytes untouched):

       build/w13-unit-assets/out/unitcomp_test_gcc build/assets \
         build/w13-unit-assets/out

   - AnimData.d2 411,104 bytes -> 2563 records, hash-vs-bucket
     mismatches 0 (matches the count pinned in animdata.h).
   - COF/animdata/DCC cross-checks equal for BATNHTH (8f/16d @80),
     BAWLHTH (8f/16d @168), FANUHTH (20f/8d @256), FAWLHTH (10f/8d
     @256); every component DCC `streams_exact=1`.
   - 8 composite PPM strips (BA/FA x TN/WL x dir 0/4), foreground
     coverage 35-58%, visually correct barbarian + fallen walk layering
     (PNG previews: build/w13-unit-assets/out/ba_walk_dir0.png,
     fa_walk_dir0.png).

## READY TO COMMIT

Files (2 new, 0 modified — the 9 runtime files were authored in earlier
waves and are listed so root can commit the package in one piece):

- docs/reversing/UNIT_ASSETS.md                      (new, this wave)
- docs/fleet/status/w13-unit-assets.md               (new, this wave)
- runtime/include/d2r/cof.h
- runtime/include/d2r/animdata.h
- runtime/include/d2r/unitcomp.h
- runtime/src/cof.c
- runtime/src/cof_test.c
- runtime/src/animdata.c
- runtime/src/animdata_test.c
- runtime/src/unitcomp.c
- runtime/src/unitcomp_test.c

Verify (re-run; last line of each is the pass marker):

    nice -n 10 gcc -std=c11 -Wall -Wextra -Werror -pedantic -Iruntime/include \
      -o build/w13-unit-assets/mk/cof_test runtime/src/cof_test.c runtime/src/cof.c \
      runtime/src/address_space.c && nice -n 10 build/w13-unit-assets/mk/cof_test
    # -> runtime cof: PASS
    nice -n 10 clang -std=c11 -Wall -Wextra -Werror -pedantic -Iruntime/include \
      -o build/w13-unit-assets/mk/animdata_test runtime/src/animdata_test.c \
      runtime/src/animdata.c runtime/src/address_space.c && \
      nice -n 10 build/w13-unit-assets/mk/animdata_test
    # -> runtime animdata: PASS
    nice -n 10 make BUILD_DIR=build/w13-unit-assets/mk2 \
      build/w13-unit-assets/mk2/unitcomp_test && \
      nice -n 10 build/w13-unit-assets/mk2/unitcomp_test
    # -> runtime unitcomp: PASS
    nice -n 10 build/w13-unit-assets/out/unitcomp_test_gcc build/assets build/w13-unit-assets/out2
    # -> unitcomp smoke: OK (needs the gitignored build/assets tree, see doc)

## Limitations

- Parsing/path/draw-order verification only; no animation-semantics
  claims (trigger codes, blend correctness on real overrides — stock
  COFs never set the override byte — shadow rendering, speed
  interpolation). No boot, no gameplay claim; boot is w12-boot's.
- Smoke evidence depends on the gitignored `build/assets` extraction
  (inputs hashed in build/w13-unit-assets/hashes/); if that tree is
  cleaned the smokes need re-extraction, synthetic suites do not.
- Known nit, left as-is: cof_test's file-wrapper fixture uses the fixed
  path `build/cof_test_fixture.cof` (created and removed per run). Only
  a simultaneous run of this exact suite could race it; not worth
  churning verified files this wave.

## Next

No blocker for this package. Most valuable next step for unit assets
overall: root commit of the package, then a consumer wiring d2r_uc_* into
the render path (owner of that path to decide; happy to answer questions
via outbox).
