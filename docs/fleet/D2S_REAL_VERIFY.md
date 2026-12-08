# D2S real-save verification — d2s.c against the sealed w41 saves

2026-10-08, wave 44 `glm2-d2s-real-verify`. Fidelity evidence for
`runtime/src/d2s.c` against the REAL savegame files written by the booted
1.14d Game.exe during the wave-41 targeted-gameplay runs
(`build/w41-targeted-gameplay/**`, read-only evidence). Authored-format
coverage lives in `docs/fleet/SAVE_VARIANTS.md`; this is the real-save half.
Published facts under test (docs/fleet/outbox/w41-targeted-gameplay.md):
XP 33 → 66, HP 14080 unchanged, final save985 checksum 1196849267.

## Evidence table (4 distinct saves; 15 copies in the tree, deduped by sha256)

All 985 bytes, version 96 (0x60 era), checksum field VALIDATES (rotl-left
sum) both in independent Python and in the shipped C parser. XP = stat 13,
HP = stats 6/7 raw (saved << 8). "vs facts" = matches the published w41
facts AND the run's own recorded `independent-stats.json` (stats, checksum,
sha256).

| seal (run/save-verification) | sha256 | cksum | XP | HP | vs facts |
|---|---|---|---|---|---|
| run-3-h8x8pmez/after (final, save985) | `88f797a01fe35328ff37b7b6771ce1b375569df4cf62ab0201fe11809698db2a` | 1196849267 | 66 | 14080 | OK (cksum = published 1196849267) |
| run-3-h8x8pmez/before (pre-kill) | `a35130b153e49ae07c9d4cce31a35133fc45d186980cdb76180012df5e92320b` | 920035315 | 33 | 14080 | OK |
| run-1-pwcm5p1n/after | `b1e8689b1def6a75588439c47aaf8812babd72b7b738bc67baf27700ea550898` | 920050803 | 33 | 14080 | OK |
| run-2-msd54e21/after | `bf1ecdee1e77df9c25d18952b6911066138f4738f0415bd2087521ab8fdf4feb` | 920038643 | 33 | 14080 | OK |

The shared `before` seal (hash `a35130…`) is byte-identical across all three
runs; every frozen/replay-input copy under the evidence tree hashes to one
of the four seals (asserted per copy).

## Method

`tests/glm_wave2/d2s_real_verify_test.py` (stdlib unittest) walks
`build/w41-targeted-gameplay/**` + `build/w43*/**` for `*.d2s`, then per
distinct save asserts three independent views agree:

1. **Pure Python** (no C): header magic/version/size field, rotl-left
   checksum over the whole file (checksum bytes read as zero), and an
   independent LSB-first bitstream parse of the `gf` stats block @765 using
   CSvBits widths from the run's real `ItemStatCost.txt`.
2. **Shipped C parser**: the test writes a small reader harness into a
   unique `build/glm2-d2s-real-verify/run-*/` dir and compiles it against
   `runtime/src/d2s.c` + `runtime/src/d2s_itemdb.c` (gcc AND clang, `-Wall
   -Wextra -Werror`). The harness loads the run's five real tables, calls
   `d2r_d2s_checksum` / `d2r_d2s_verify` / `d2r_d2s_parse_ex` strict +
   reject-unknown, dumps stats, and re-serializes the document.
3. **Cross-checks**: C checksum == stored == Python checksum; C parsed
   stats == Python parsed stats; parse rc=0 and byte-identical round trip
   for every save and both compilers; stats match the published facts and
   each run's recorded independent stats.

No boot, no gameplay, no writes into the evidence tree. The suite writes
only a sha256 manifest + parsed facts to `build/glm2-d2s-real-verify/`
(gitignored); no save bytes in any tracked file. Negative control: flipping
one published fact (HP 14080 → 14081) in a private copy fails 5 checks, so
the oracle binds.

## Result

`d2s.c` accepts all four sealed saves with `VERIFY_RC 0`, strict +
reject-unknown `PARSE_RC 0 ok`, and `ROUNDTRIP_EQUAL 1` — 8/8 parse+roundtrip
pairs across gcc/clang. The shipped `d2r_d2s_checksum` reproduces the stored
checksum for every seal, including save985's 1196849267. **No parser finding;
no production proposal.** Sample harness output (final seal, run-3 after):

```text
SIZE 985 / MAGIC aa55aa55 / VERSION 96 / HDR_SIZE_FIELD 985
STORED_CKSUM 1196849267 / COMPUTED_CKSUM 1196849267 / VERIFY_RC 0
PARSE_RC 0 ok / ROUNDTRIP_EQUAL 1
STAT 6 14080 / STAT 7 14080 / STAT 13 66  (12 stats total)
```

## Honesty notes

- Parser-vs-real-save evidence for the four w41 seals only; format coverage
  is not broadened (SAVE_VARIANTS.md GAP-1: pre-96 versions stay rejected).
- XP/HP bind to the w41 published facts; other stat values are cross-checked
  between two independent parsers — agreement, not ground truth.
- Items: strict reject-unknown parse (rc=0) + byte-exact round trips; no
  item data reproduced in tracked files.

## Reproduction (repository root)

```sh
python3 tests/glm_wave2/d2s_real_verify_test.py          # 5 tests, OK
make poc test runtime                                    # build stays green
python3 tools/repo_guard.py tree                         # clean
```

Suite exits 0 with an explicit skip message when absent. Artifacts:
`build/glm2-d2s-real-verify/run-*/` (manifest.json, harness sources/binaries).
