# Asset sweep, full MPQs — the big data archives vs the shipped decoders

Lane: wave 44 `glm2-asset-sweep-full`. Extends `glm2-asset-census` (which
covered the 1.14d patch payload, 971 files) to every sprite/map/palette
candidate in the BIG data MPQs. Same evidence rules: the five shipped
decoders (`runtime/src/{dc6,dcc,dt1,ds1,d2pal}.c`) via the census harness,
one bounded subprocess per file, strict budgets, zero game bytes in
tracked files. Driver: `tools/asset_sweep_full.py` (stdlib only); resume
state + extracts under gitignored `build/glm2-asset-sweep/`.

## HEADLINE (run-001, gcc, 2026-10-08)

**swept 25,999 files: 25,847 OK / 29 FAIL / 0 skipped (budget); 1,230
duplicate instances deduped by sha256; 123 blocks not an asset format
(sniffed).** Unique-format decodes 25,876 -> 25,847 OK = **99.89%**; zero
timeouts (max 43 ms of the 10 s per-file cap).

## Sources and coverage (fixed order = dedupe ownership)

| archive | origin | candidates | unique | dup | OK | FAIL | nofmt | skip |
|---|---|---|---|---|---|---|---|---|
| d2data | classic tome `Common\d2data.mpq` (267.6 MB) | 8,615 | 7,912 | 703 | 7,904 | 8 | 0 | 0 |
| d2char | classic tome `Common\d2char.mpq` (263.4 MB) | 9,484 | 9,440 | 44 | 9,440 | 0 | 0 | 0 |
| d2exp | LoD tome `Common\d2exp.mpq` (250.2 MB) | 7,950 | 7,714 | 236 | 7,713 | 1 | 0 | 0 |
| patch_d2_114b | LoD tome `Common\patch_d2.mpq` (3.9 MB, no listfile: 209 unnamed blocks, sniffed) | 209 | 84 | 2 | 84 | 0 | 123 | 0 |
| patch_d2_114d | census extract-001 re-census (priv 1.14d rebuilt patch payload + d2data pal.dat; 0 new extraction bytes) | 971 | 726 | 245 | 706 | 20 | 0 | 0 |
| priv_files | `priv/game/1.14d/Files` re-census (read-only) | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| **all** | | **27,229** | **25,876** | **1,230** | **25,847** | **29** | **123** | **0** |

Candidates = `\.(dc6|dcc|dt1|ds1|pl2)$` + basename `pal\.dat`
(case-insensitive). The 1.14d `Files/` tree holds only 3 uninstaller
binaries — zero decodable assets, as the census found; its real payload
is the MPQs, covered via the archive rows above. Audio/video/speech MPQs
(d2music/d2sfx/d2speech/d2xvideo/d2xmusic/d2xtalk) out of scope by brief.

## Per-format (unique decodes)

| format | files | OK | FAIL | TIMEOUT | rate |
|---|---|---|---|---|---|
| dc6 | 1,699 | 1,679 | 20 | 0 | 98.8% |
| dcc | 21,487 | 21,487 | 0 | 0 | 100.0% |
| dat | 19 | 19 | 0 | 0 | 100.0% |
| pl2 | 17 | 16 | 1 | 0 | 94.1% |
| ds1 | 2,353 | 2,351 | 2 | 0 | 99.9% |
| dt1 | 301 | 295 | 6 | 0 | 98.0% |
| **all** | **25,876** | **25,847** | **29** | **0** | **99.89%** |

DCC is now validated at scale: 21,487/21,487 full-direction decodes of
real Blizzard bit-packed animations across four archives.

## Failure classification (29)

- **20 damaged-source-suspect** — all in the rebuilt 1.14d patch payload
  (19 x `err=rle overrun(frame k/N)`, 1 x `err=truncated dc6`): the exact
  census damage set, reproduced. The 1.14b tome `patch_d2.mpq` assets (84)
  decode 100% clean, strengthening "repack damage", not Blizzard bytes.
- **7 decoder-suspect (evidence-backed gaps, proposals below):**
  - 6 x DT1 **v4.1** (all six v4.1 files in scope fail; 262/262 v7.6
    pass): classic tilesets carry garbage/negative `number_of_tiles` /
    ptr-table fields (seen: -1,212,826,439 in gargtrap.dt1); `dt1.c`
    trusts them -> `absurd tile/block count` (5) or, when the bogus count
    happens to be positive, the bounds check -> `truncated dt1`
    (Outdoor1.dt1, count 123,077 in a 432 KB file).
  - 1 x PL2 `loading\Pal.PL2` = 442,916 B: the ONLY non-443,175-byte pl2
    in scope; `d2pal.c` requires >= 443,175 -> `file truncated`. Classic
    (smaller) pl2 variant unsupported.
- **2 unresolved** x `truncated ds1`: `trees.ds1` (v12) and
  `xtransition.ds1` (v18); healthy v12/v18 files decode fine (e.g.
  cave1.ds1 v12), so a branch-specific gap or local damage — needs
  root-cause. All base-tome candidates decompressed cleanly (zlib), so
  this is about decoded asset bytes, not container damage.

## Budget accounting (limits: 6 GiB extracted / 25 min wall / 10 s per file)

- Extracted to disk: staged inner MPQs 785,083,896 B + candidate files
  882,127,128 B = **1,667,211,024 B (25.9% of budget)**; extract-001
  re-census reused the census lane's files (0 new bytes); du -sh of the
  run dir: 1.7 GB.
- Wall: **222.5 s single uninterrupted run (14.8% of 1500 s)**; phases:
  stage-verify, list, extract+hash (882 MB), decode 25,876 uniques.
- Per file: nice + `timeout 10`; max observed 43 ms; 0 timeouts, 0
  crashes, 0 malformed harness lines on 25,876 real decodes.

## Resumability

Every record lives in `build/glm2-asset-sweep/state.json` (27,229
records: name, size, sha256, verdict, detail, seconds). A rerun re-verifies
staged MPQ digests, keeps extracted files and finished verdicts, and
retries only records without a verdict — verified: the run-002 rerun took
**5.6 s** vs 222.5 s and reproduced the identical headline. Budget stops
mark pending records and a later resume finishes them; subset sweeps must
be an in-order prefix of the archive list (or use `--state`) so dedupe
ownership stays order-true.

## Honesty notes

- OK = the shipped decoder parsed and fully decoded every
  frame/direction/tile. NOT pixel-verified rendering.
- `patch_d2_114b` has no listfile: blocks are sniffed by decoder
  acceptance. dc6/dcc/dt1/ds1 sniff is structure-validated; dat/pl2 are
  accepted by the decoders for ANY payload >= their minimum size, so they
  were only sniffed at canonical sizes (768 / 443,175 B). 123 blocks no
  decoder accepts are counted `nofmt` (non-asset), not failures — their
  sha256s are in the state for later naming via revert.lst-style probing.
- Dedupe is by sha256 across all six sources (first archive in the fixed
  order owns the decode); dup instances inherit the owner's verdict.
  Dup cross-references corroborate intake provenance: e.g. 1.14b patch
  blocks 147/168 are byte-identical to `d2exp\...\CinematicsSelectionEXP.dc6`
  and `d2data\...\A1L39.DC6`; 43 of the 84 asset blocks reappear verbatim
  in the 1.14d payload.
- Sample = every candidate in the four target MPQs + both re-censuses.
  Nothing was skipped for budget; the budget bound what would have been
  skipped had the archives been larger (they did not bind).
- `palshift.dat` (2,048 B COF shift tables) stays excluded, as in the
  census — not a 768 B base palette.
- Only hashes, counts, dimensions, versions and decoder error strings
  left this lane; game bytes live in `priv/` (read-only) and the
  gitignored run dir.

## Reproduce

    python3 tools/asset_sweep_full.py --out-dir build/glm2-asset-sweep/run-<uniq>
    # resume: rerun the same command (state reuse); subsets: --archives
    #   (in-order prefix) or --state PATH; outputs: run-<uniq>/sweep.{json,md}

## Status

DONE for the four target MPQs + both re-censuses within budget. The two
unresolved DS1 failures and the v4.1-DT1 / classic-PL2 decoder gaps are
handed to decoder owners as proposals.
