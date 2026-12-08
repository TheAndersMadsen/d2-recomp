# Asset decode census — real extracted game data vs the shipped decoders

Lane: wave 44 `glm2-asset-census`. Question: do the shipped asset decoders
(`runtime/src/dc6.c`, `dcc.c`, `dt1.c`, `ds1.c`, `d2pal.c`) accept REAL
extracted Diablo II data? All prior evidence was synthetic fixtures; this
census is the missing real-data leg. Read-only over `priv/**`; every write
lands in a per-run dir under `build/glm2-asset-census/`.

## Method

1. `tests/glm_wave2/asset_census_harness.c` links the five shipped decoders
   exactly as the generic runtime test rule does (`X.c` + `address_space.c`,
   `-Iruntime/include`). Modes:
   - `--self-test`: decodes a DC6 authored byte-by-byte in the harness
     (runtime/src/dc6_test.c fixture pattern), asserts parse + pixel-exact
     decode + clean FAILs on truncated/garbled/junk inputs (102 checks);
     makes the lane verifiable with **no priv/ present**.
   - `<format> <path>`: decodes one real file, prints one strict TSV line
     `<path>\t<OK|FAIL>\t<detail>` — dimensions/counts on OK, the decoder's
     own error string on FAIL. Input capped at 256 MiB, frame canvases at
     16 MiB, detail sanitized to one line.
2. `tools/asset_census.py` (stdlib only): compiles the harness (gcc or
   clang, `-Wall -Wextra -Werror`), gates on `--self-test`, walks the
   extracted tree, sha256-hashes each candidate (hashes only — never game
   bytes), and decodes each through the harness under `nice` + `timeout`
   (10 s per file, 300 s budget). Aggregates per-format rates, a failure
   histogram by error string, per-file records, and writes
   `census.json` + `census.md` into the run dir. When the root is absent or
   has no decodable candidates it prints SKIP and exits 0.
3. Source of the real sample: `priv/game/1.14d` is a candidate LoD tree
   whose `Files/` holds only uninstaller stubs — the patch payload lives in
   the MPQs. Per FLEET rules priv/ is read-only for workers, so the census
   run extracted with the shipped clean-room reader
   (`tools/mpq.py extract-subset`, case-insensitive `\.(dc6|dcc|dt1|ds1)$`
   from `patch_d2.mpq`; `pal\.dat$` from `d2data.mpq`) into
   `build/glm2-asset-census/extract-001/`. 971 files, ~10.8 MB.

## Headline table (run-001, gcc, 2026-10-08; 1.7 s wall, 0 timeouts)

| format | files | OK | FAIL | rate |
|---|---|---|---|---|
| dc6 | 171 | 151 | 20 | 88.3% |
| dcc | 679 | 679 | 0 | 100.0% |
| dt1 | 5 | 5 | 0 | 100.0% |
| ds1 | 99 | 99 | 0 | 100.0% |
| dat (pal.dat) | 17 | 17 | 0 | 100.0% |
| **all** | **971** | **951** | **20** | **97.9%** |

Decode-quality signal beyond "accepted": every sampled DCC direction
reported `streams_exact=1` — declared sub-stream sizes were consumed to
the bit, on real Blizzard bit-packed data. DS1 details carry version/grid
(v3..v18 range seen), DT1 7.6, DC6 v6 flags=1.

## Failure analysis (all 20 failures are DC6)

- 19 x `rle overrun(frame k/N)`: mid-frame, a literal run crosses the
  scanline boundary (e.g. `amazontab.dc6` frame 1: run of 24 starting at
  x=36 on a 36-wide row) — i.e. the stream lacks the end-of-line 0x80 the
  strict per-line model requires. The shipped decoder implements the same
  model as the public references (Diablerie, OpenDiablo2): `0x80` ends a
  line. No alternative rule fits these files *and* the well-formed
  majority (an implicit row-end would double-advance on `skip+run+0x80`
  rows and break pure-transparent `0x80` rows), so the bytes look damaged,
  not differently-encoded.
- 1 x `truncated dc6`: the font sheet `ReallyTheLastSucker.dc6` (256
  frames) carries a corrupted frame-length field (frame 178 declares
  537,100,825 RLE bytes) plus two further malformed frames — byte-level
  corruption, consistent with the pack's own caveat
  (`MANIFEST.txt`: "complete patched-data provenance remains unverified").
- Clustering: failures concentrate in 1.14-era rebuilt UI screens
  (BIGMENU, FrontEnd, trademarkscreen/waitingroom/PlayerProfile) and
  localized A5L2x images — precisely the assets a repack tool would have
  re-touched. The 679 DCC game animations are pristine.
- In every case the decoders returned a precise error string; no crash,
  hang, timeout, or memory blowup on any of the 971 real files (nor on
  the harness's truncation/garble sweep).

## Honesty notes

- OK = the shipped decoder parsed and fully decoded the file (for DC6/DCC/
  DT1: every frame/direction/tile decoded). NOT pixel-verified rendering.
- Sample = the 1.14d `patch_d2.mpq` decodable subset + `d2data.mpq`
  `pal.dat` base palettes (971 files). NOT full MPQ contents: d2data/
  d2exp/d2char hold tens of thousands more assets (dcc/ds1/dt1/COF) not
  censused here.
- The 65 COF `palshift.dat` shift tables (2048 B) in d2data are a `d2pal`
  non-goal (they are not 768 B base palettes) and were excluded rather
  than mislabeled OK.
- Only hashes, dimensions, counts, and error strings left this lane; game
  bytes stay in `priv/` + the gitignored run dirs.

## Reproduce

    out=build/glm2-asset-census/extract-<uniq>   # unique per run
    python3 tools/mpq.py extract-subset priv/game/1.14d/patch_d2.mpq \
        --match '\.(dc6|dcc|dt1|ds1)$' --out "$out/files"
    python3 tools/mpq.py extract-subset priv/game/1.14d/d2data.mpq \
        --match 'pal\.dat$' --out "$out/palette-base"
    python3 tools/asset_census.py --root "$out" --out-dir build/glm2-asset-census/run-<uniq>
    python3 tools/asset_census.py --self-test-only --compiler clang   # no priv/ needed

## Status

DONE for the patch payload; the wider-MPQ census (d2data/d2exp/d2char
sprite+map assets) is the natural follow-on now that the pipeline is proven.
