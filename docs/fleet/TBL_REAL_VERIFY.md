# TBL real-asset verification — real `data\local\lng\*.tbl` vs `runtime/src/tbl.c`

Lane: wave 44 `glm2-tbl-real-verify`; closes TEXT_STACK's recorded
real-MPQ gap. Reader untouched (owned by glm2-text-stack); extracts in
gitignored `build/glm2-tbl-real-verify/run-001/`; only counts left.

## HEADLINE (run-001, 2026-10-08)

**29 real string TBLs sampled (4.13 MiB; budget 40 files / 10 MiB): 27
open (93.1%), 2 rejected; all 60,809 active records resolve via
`Indices`/`#N` (0 inconsistencies); the sdbm hash-path lookup resolves
0 / 57,174 named records — REFUTED on real files. Header u16 CRC: 105
candidates tested, 0 match — REFUTED (algorithm unidentified).**

## Sample (complete lng universe in scope; font .tbl excluded = other format)

| source | files | note |
|---|---|---|
| d2data.mpq (staged 1.14b tome) | 2 | `eng\string.tbl`, `eng\BETA\string.tbl` |
| d2exp.mpq (staged 1.14b tome) | 18 | `LNG\{CHI..POR}` string/patchstring/expansionstring |
| patch_d2.mpq (priv 1.14d, read-only) | 9 | `data\LOCAL\LNG\*\patchstring.tbl` |

Largest: d2data `eng\string.tbl` 390,570 B, 5,391 strings. Version 1
everywhere; `hash_size` = count+2 (count+8 expansionstring), prime at
every sampled count; stats + sha256 in `run-001/manifest.tsv`.

## Verdicts

1. **Open/decode + `#N` addressing: CONFIRMED.** 27/29 open under
   tbl.c's full validation; 60,809/60,809 records agree between
   `d2r_tbl_at` and `lookup("#N")`. Header layout, Indices map,
   17-byte nodes, absolute offsets, NUL-inclusive lengths: correct.
2. **sdbm hash-path lookup: REFUTED.** 0/57,174 named records findable
   by name (authored fixtures passed because they were built with the
   same sdbm). The original sample suggested that the stored u32 was
   always below `hash_size` and might represent a home slot. That universal
   claim is refuted by the later [wave-45 verification](W45_TBL_VERIFY.md):
   1.14d patchstring.tbl record 959 stores 1,966,795 with hash_size 1,181.
   The field's general semantics remain unresolved; do not infer a home slot
   for every variant. The original sdbm candidate remains refuted:
   gcd(sdbm(k) - stored) = 1; ~200 black-box candidates (sdbm/djb2/FNV/
   Jenkins/rot-xor × case × reverse, MPQ crypt hash 0-3, CRC32/Adler/
   MD5/SHA1 truncations) hit chance level; Z-linear folds excluded by
   Gaussian elimination over GF(5393). Naming it needs the game binary.
3. **Header u16 CRC: REFUTED for all standard candidates.** 105
   algorithms × 7 ranges: CRC-16 ARC/XMODEM/CCITT-FALSE/Kermit,
   CRC32/Adler32 halves, sums, sdbm halves, MPQ crypt hash — 0 matches.
   Stays opaque metadata (as tbl.h says).
4. **Rejections (2) = damaged 1.14d payload, correctly rejected.**
   patch_d2 ITA/JPN patchstring.tbl: exactly ONE active node each has
   an out-of-range KeyOffset (ITA 1,507,348 vs file 54,963; JPN 62,240
   vs 60,080); their 1,178 sibling records are valid — the same payload
   pattern as the asset sweep's 20 known damaged files; by design.

## Reproduce (explicit commands; unique per-run dir)
    RUN=build/glm2-tbl-real-verify/run-001
    nice -n 10 gcc -std=c11 -Wall -Wextra -Werror -pedantic -Iruntime/include \
      -o $RUN/harness_tbl $RUN/harness_tbl.c runtime/src/tbl.c \
      runtime/src/address_space.c     # + clang build; 612-check suite green
    nice -n 10 python3 $RUN/extract_sample.py      # 29 files, 4.13 MiB
    nice -n 10 $RUN/harness_tbl $(cut -f5 $RUN/manifest.tsv | tail -n +2 \
      | sed 's|^|tbl/|') > $RUN/verify.tsv          # exit 1 = findings exist
    nice -n 10 python3 $RUN/crc_and_hash_probe.py   # CRC + hash ground truth
    python3 tests/glm_wave2/tbl_real_verify_test.py -v

`extract_sample.py` reuses the glm2-asset-sweep staged MPQs (falls back
to the pack tome path); the tracked unittest pins this headline.

## Honesty notes

- Sample = the COMPLETE lng-TBL universe of the three archives; nothing
  was skipped for budget. "Open" = tbl.c's documented validation
  contract, not a claim the true hash is known (verdict 2). One
  empty-string key: probes skipping it count 57,173 named; the
  harness's 57,174 is canonical. Hash candidates tested as
  `F(key) % hash_size == stored` (exact-match screens are vacuous
  post-mod). No game bytes in tracked files.

## Status

DONE (brief items 1-5) within budget. Successor: RE the 1.14d D2Lang
TBL loader to name the true string hash and header CRC.
