# outbox — glm2-asset-census (wave 44)

FILES:
- tests/glm_wave2/asset_census_harness.c (new)
- tools/asset_census.py (new)
- docs/fleet/ASSET_CENSUS.md (new)
- docs/fleet/status/glm2-asset-census.md (new)
- docs/fleet/outbox/glm2-asset-census.md (this file)

VERIFY (all commands run from repo root; outputs pasted in the report):
1. gcc + clang self-test (no priv/ needed):
   for cc in gcc clang; do $cc -std=c11 -O2 -Wall -Wextra -Werror \
     -Iruntime/include -o build/glm2-asset-census/<uniq>/harness-$cc \
     tests/glm_wave2/asset_census_harness.c runtime/src/dc6.c \
     runtime/src/dcc.c runtime/src/dt1.c runtime/src/ds1.c \
     runtime/src/d2pal.c runtime/src/address_space.c; \
     build/glm2-asset-census/<uniq>/harness-$cc --self-test; done
   -> "self-test: PASS (102 checks)" x2
2. Real census:
   python3 tools/asset_census.py --root build/glm2-asset-census/extract-001 \
     --out-dir build/glm2-asset-census/run-001
   -> 971 candidates, 951 OK / 20 FAIL / 0 timeout, 1.7 s
   (dc6 151/171, dcc 679/679, dt1 5/5, ds1 99/99, dat 17/17)
3. Graceful skip without real payload:
   python3 tools/asset_census.py --out-dir build/glm2-asset-census/skip-001
   -> "SKIP: no decodable candidates ... exit 0"
4. python3 tools/repo_guard.py tree -> clean
5. make runtime -> green (untouched shared paths; harness lives in
   tests/glm_wave2/, not runtime/src/)

NOTES:
- priv/game/1.14d/Files/** held no asset payload (3 uninstaller files);
  sample extracted read-only via shipped tools/mpq.py into the gitignored
  run dir build/glm2-asset-census/extract-001/ (patch_d2.mpq dc6/dcc/dt1/ds1
  + d2data.mpq pal.dat). priv/ untouched.
- All 20 DC6 failures are damaged/repacked bytes (missing scanline EOLs;
  font sheet frame 178 declares a 537,100,825-byte RLE length). Decoders
  rejected cleanly — no crash/hang on any of 971 real files.

PROPOSALS (files I do not own):
1. runtime/src/dc6.c: OPTIONAL tolerant-EOL fallback (treat row-full
   without 0x80 as line end) would decode ~19/20 failing files, but no
   coherent rule fits both the well-formed majority and pure-transparent
   `0x80` rows; recommend keeping strict rejection unless reference
   evidence appears (Diablerie/OpenDiablo2 are strict too). Minimal
   reproducers: extract-001/files/data/global/ui/BIGMENU/amazontab.dc6
   (frame 1) and .../data/LOCAL/FONT/LATIN/ReallyTheLastSucker.dc6
   (frame 178).
2. runtime/src/d2pal.c: future palshift.dat (2048 B COF shift-table)
   loader — 65 such files in d2data.mpq currently outside decoder scope.

NEXT: extend the census to d2exp/d2data sprite+map assets (budget-bound
sweep), and/or pair with the celview render path for pixel-verified
spot checks on a handful of OK files.
