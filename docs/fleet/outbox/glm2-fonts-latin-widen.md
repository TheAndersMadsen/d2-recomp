# outbox — glm2-fonts-latin-widen (wave 44)

FILES:
- tests/glm_wave2/fonts_latin_widen_test.py (NEW; 16 tests: 8
  truth-model + 8 real-tier, SKIP-clean without staging)
- docs/fleet/FONTS_LATIN_WIDEN.md (NEW, 70 lines)
- docs/fleet/status/glm2-fonts-latin-widen.md (NEW)
- docs/fleet/outbox/glm2-fonts-latin-widen.md (NEW; this file)
- build/glm2-fonts-latin-widen/ (gitignored run trees + run-001 staging)

VERIFY (all run, real output):

    python3 tests/glm_wave2/fonts_latin_widen_test.py -v
    -> Ran 16 tests in 7.407s  OK
       (per-pair verdict table in build/glm2-fonts-latin-widen/
        run-20261008-182324-83a01bef/evidence.txt: 14/14 PASS)
    FONTS_LATIN_WIDEN_STAGING=/tmp/opencode/nonexistent-staging \
      python3 tests/glm_wave2/fonts_latin_widen_test.py
    -> Ran 16 tests in 0.000s  OK (skipped=8)
    make poc test runtime        -> exit 0
    python3 tools/repo_guard.py tree
    -> repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)

STAGING (exact parameters; one-time, READ-ONLY sources):

    # budget raise: <=40 files / <=5 MB (font-real-pair used <=20 / <=5 MB);
    # actual use: 20 files / 374,194 B uncompressed
    mkdir -p build/glm2-fonts-latin-widen/run-001/font/data/local/font/latin
    # 1) reflink copies from the landed lanes' stagings (SHA-verified
    #    identical to the sources):
    cp --reflink=always build/glm2-font-real-pair/run-001/font/data/\
local/font/latin/{font16,font24,font30,font42}{.tbl,.DC6} \
      build/glm2-fonts-latin-widen/run-001/font/data/local/font/latin/
    cp --reflink=always \
      build/glm2-tbl-real-verify/run-001/tbl/\
d2data__data__local__lng__eng__string.tbl \
      build/glm2-fonts-latin-widen/run-001/string.tbl
    # 2) the 10 new pairs, fresh from the archive:
    python3 tools/mpq.py extract-subset priv/game/1.14d/d2data.mpq \
      --match 'data\\local\\font\\latin\\(font6|font8|fontexocet8|\
fontexocet10|fontformal10|fontformal11|fontformal12|fontingamechat|\
fontridiculous|ReallyTheLastSucker)\.(tbl|DC6|dc6)$' \
      --out build/glm2-fonts-latin-widen/run-001/font \
      --total-bytes 2000000
    # 3) the corrupt shadow copy for the negative test:
    python3 tools/mpq.py extract priv/game/1.14d/patch_d2.mpq \
      'data\LOCAL\FONT\LATIN\ReallyTheLastSucker.dc6' \
      build/glm2-fonts-latin-widen/run-001/shadow/\
ReallyTheLastSucker.patch_d2.dc6

EXTRACTED SHA-256s (10 new pairs, d2data.mpq; full hashes):

    font6.tbl               584d82fbe6e836637683d32c6cfaf3ce0646cd1f5970ff282ba3ac03ff41efff
    font8.tbl               b234e88bbd82ea65253a0e7199ab150bb4678a0d6019800f8e5ef52cf5183ea7
    fontexocet8.tbl         b5d5d4b3166900aa5aaaf49836fdc8dfd1f407b8f12c389e68e75d56009bf9fc
    fontexocet10.tbl        1153f4bbb69bef109c6d932c2e54ff57538d1c15fcfc5a1378d5e09ba96abcb7
    fontformal10.tbl        b931e2557ee7e18dffe17c6306c410766581559cd99a449b3178d1c7d5e68ac8
    fontformal11.tbl        f29b19fbc35a50ebfb6c260b710af3e69344db5b98c318f819a3a6a8d1270b3a
    fontformal12.tbl        84d70d805992d931b6f0a5b1c6d08254214fb210865d2d67846f5c9db7a618ed
    fontingamechat.tbl      44c306e944ae01e21b9da7a94c20d7828da93569bbc17ef8fb517e2828b42046
    fontridiculous.tbl      c97ed09e5739ad5a5bb2d3213f34233ae6180c09930b0b08d7f8bdb168ddf192
    ReallyTheLastSucker.tbl 584d82fbe6e836637683d32c6cfaf3ce0646cd1f5970ff282ba3ac03ff41efff
    font6.DC6               bf801cca643f64a810c0a909d5e5ac6051bbafd69564051f13f29d3fac090718
    font8.DC6               84f0983f08c171ee4feda893a79ff4b9c28cb504dc85c4243d04b99ce4ee7d8e
    fontexocet8.DC6         09eb48e4fe7def4092335ec18c2b9c10ebf2345837e7d33cfcc4b36eb0e8a350
    fontexocet10.DC6        dcd7dc82a3698daf64442e4ac2f19ffcb07b3cbafcfed2d29f2e749b9d6c8483
    fontformal10.DC6        492adfc1ed331060fd7a975c5290d4cf7635b7cbc31fbde45acf0a6cd5721ccd
    fontformal11.DC6        581368326c48a7f4f97c8551c4d5bbeb1778cc25b6af15c695237fc6feecf362
    fontformal12.DC6        5966c5ea8f14a699c0d40828a4a1a1ce4fa938436cda54756972c85ff4864fea
    fontingamechat.dc6      90a0cbcf330209b34d1ebb80e65800bbc91d9f93895f47429f8dc38d7130df8d
    fontridiculous.DC6      21fe4dc41339bd239dfa8875f8e24c18712be6c3a5b27e57cb83e774a833ec35
    ReallyTheLastSucker.dc6 3f9e5754ee5483728248aa26dc8dfd1fde0c07b3cbea162f23bbabf15cbdd11e
    shadow (patch_d2)       c275be21a9cf3d34721f21a90af0c360d6db9882521ee4980005da7ec3d71a2b

Note: font6.tbl and ReallyTheLastSucker.tbl share one SHA (byte-identical);
their sheets differ in bytes but decode to identical pixels (running FNV
d5f3f56c716fd18f for both). The d2exp.mpq copy of ReallyTheLastSucker.dc6
(SHA 55ae831f969338d1…) also decodes clean, 256/256 frames.

STATUS: done — all 14 latin pairs enumerated and byte-exact (14/14
PASS); named negative pinned (patch_d2 shadow "truncated dc6");
reruns byte-identical across independent suite runs and gcc/clang.

PROPOSALS (files this lane does not own):
- ASSET_CENSUS.md: the ReallyTheLastSucker.dc6 "truncated dc6" entry
  is the patch_d2.mpq copy specifically — the d2data.mpq and d2exp.mpq
  copies of the same name are healthy (SHAs above). A per-archive
  qualifier on that row would prevent over-generalizing the damage.
- FLEET_WAVE44.md bench note: bench #2 (this lane) is complete; bench
  #3 (dcc-roundtrip) stays held on dc6-roundtrip conventions.

NEXT: bench #3 glm2-dcc-roundtrip (once dc6-roundtrip conventions
land), or the render-lane comparison vs the original text path — the
one remaining honesty gap shared by every rendered-text lane.
