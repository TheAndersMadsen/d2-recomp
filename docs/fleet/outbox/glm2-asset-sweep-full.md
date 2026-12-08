# outbox — glm2-asset-sweep-full (wave 44)

FILES:
- tools/asset_sweep_full.py (new)
- docs/fleet/ASSET_SWEEP_FULL.md (new)
- docs/fleet/status/glm2-asset-sweep-full.md (new)
- docs/fleet/outbox/glm2-asset-sweep-full.md (this file)

VERIFY (all commands from repo root; outputs pasted in the report):
1. Full sweep (single uninterrupted run, then a resume rerun):
   python3 tools/asset_sweep_full.py --out-dir build/glm2-asset-sweep/run-001
   -> "swept 25999 files: 25847 OK / 29 FAIL / 0 skipped (budget); 1230
   duplicate instance(s) deduped by sha256; 123 block(s) not an asset
   format (sniffed)"; wall 222.5s/1500s; extracted 1,667,211,024 B of
   6 GiB; per-file max 43 ms of the 10 s cap.
   Rerun (run-002, state reuse): same headline, 5.6 s.
2. Per-format (unique decodes): dc6 1679/1699, dcc 21487/21487,
   dat 19/19, pl2 16/17, ds1 2351/2353, dt1 295/301 -> 25847/25876 = 99.89%.
3. python3 tools/repo_guard.py tree -> clean (no game bytes tracked).
4. make poc test runtime -> green.

NOTES:
- Sources: classic tome Common\d2data.mpq + Common\d2char.mpq, LoD tome
  Common\d2exp.mpq + Common\patch_d2.mpq (staged via tools/mpq.py, read-
  only tomes outside the repo); extract-001 re-census; priv/game/1.14d/
  Files re-census (0 decodable assets — 3 uninstaller binaries only).
  Audio/video/speech MPQs skipped per brief; palshift.dat excluded as in
  the census.
- The 20 patch-payload failures are the census's exact damage set (repro);
  the 1.14b tome patch_d2's 84 sniffs accepted assets decode 100% clean.
- 9 non-catalog failures analyzed: 6 = ALL classic v4.1 DT1s (garbage
  count/ptr header fields; 262/262 v7.6 pass), 1 = classic PL2 variant
  (442,916 B vs 443,175 minimum), 2 = DS1 v12/v18 truncated (unresolved).

PROPOSALS (files I do not own):
1. runtime/src/dt1.c: support v4.1 classic tilesets — derive the tile
   count from the file body (header count/ptr fields are garbage/negative
   in v4.1; gargtrap.dt1 count = -1,212,826,439) instead of trusting
   offsets 0x408/0x40C. Repro: build/glm2-asset-sweep/files/d2data/data/
   global/tiles/ACT1/BARRACKS/{barracks,gargtrap}.dt1 (sha256s in state).
2. runtime/src/d2pal.c: accept smaller classic pl2 variants (loading\
   Pal.PL2 is 442,916 B) or reject with a distinct "variant" error.
3. runtime/src/ds1.c: investigate trees.ds1 (v12) / xtransition.ds1
   (v18) truncation — healthy same-version files decode, so likely one
   untested branch (substitution/sub-layer path) or local damage.

NEXT: revert.lst hash-probing to name the 123 nofmt 1.14b patch blocks
(naming only, no new decodes), and decoder-side work on the three gaps
above; then pixel-verified spot checks (celview) on swept OK assets.
