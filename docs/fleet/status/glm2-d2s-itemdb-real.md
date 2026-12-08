# glm2-d2s-itemdb-real — lane status (wave 44)

Owner: glm2-d2s-itemdb-real (flash). Real-item tier: walk the ITEM LISTS of
the w41 sealed saves with the shipped item stack (`runtime/src/d2s.c` +
`runtime/src/d2s_itemdb.c` + the runs' real five tables) and cross-check
every structural fact against an independent pure-Python bitstream walk.
Evidence tree read-only; production sources read-only; no git writes; no
boot; no gameplay; no item bytes in tracked files (counts, bit positions,
codes, hashes only). Python stdlib only.

## Delivered

`tests/glm_wave2/d2s_itemdb_real_test.py` — 5-test stdlib unittest suite
(4 distinct seals by sha256; 15 .d2s copies in the tree):

- discovery over `build/w41-targeted-gameplay/**` + `build/w43*/**`;
  SKIPs cleanly (exit 0, `skipped=5`) when absent;
- independent Python: rotl checksum, full item walk (main/corpse/merc/
  golem containers), own itemdb re-derivation from the run's real tables
  (trait columns + ItemTypes quest closure), per-record structural facts
  incl. start/end bit offsets and the alignment pad;
- shipped parser: embedded C reader harness compiled per run into a unique
  `build/glm2-d2s-itemdb-real/run-*/` dir against `d2s.c` + `d2s_itemdb.c`
  + `address_space.c` (gcc AND clang, `-Wall -Wextra -Werror`); strict +
  REJECT_UNKNOWN_ITEMS parse rc 0 (all codes known, 659 item rows),
  byte-identical round trip; per-item bit offsets via `d2r_d2s_measure()`
  prefix differencing (payload ends byte-aligned ⇒ prefix lengths are the
  real tree boundaries);
- cross-checks: field-for-field equality of all per-item facts (C vs
  Python), container ranges equal, EOF exact at bit 7880 = 8 × 985;
- invariants: XP-66 item multiset ⊇ XP-33; observed stronger — all four
  seals bit-identical (kill was XP-only, item delta 0, recorded);
  records contiguous, quality in range, traits⇒optional-field presence;
- integrity: every .d2s copy hashes to a seal; manifest + facts JSON
  (structural facts only) written to the run dir;
- negative control (`EXPECT_RECORDS 8 → 7` private copy): 4 failures,
  exit 1 — oracle binds.

`docs/fleet/D2S_ITEMDB_REAL.md` — evidence table, per-record structure,
method, honesty notes, reproduction (79 lines).

## Result

Both implementations agree on every structural fact of every item record
in all four sealed saves. The w41 character inventory is the untouched
starting kit (4× hp1 belt, tsc + isc in inventory, hax + buc equipped,
all starter/identified, quality normal, ver 101); the zombie kill changed
saved XP only — item delta 0. All codes known to the shipped itemdb;
traits (armor/weapon vs stackable/tome/quest) consistent with parsed
optional-field presence. No parser finding; no production proposal.

## Verification (2026-10-08, e.g. build/glm2-d2s-itemdb-real/run-*)

```text
python3 tests/glm_wave2/d2s_itemdb_real_test.py — Ran 5 tests in 1.4s — OK
skip-path control: 5 skipped, exit 0
negative control (flipped record count): FAILED (failures=4), exit 1
make poc — exit 0
make test — Ran 24 tests in 89.8s — OK (exit 0)
make runtime — exit 0 (d2s_test 199 checks, d2s_itemdb_test 119 checks PASS)
python3 tools/repo_guard.py tree — clean
```
