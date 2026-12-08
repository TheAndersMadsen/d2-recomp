# D2S itemdb real-save verification — the item lists of the sealed w41 saves

2026-10-08, wave 44 `glm2-d2s-itemdb-real`. Real-item tier for
`runtime/src/d2s.c` + `runtime/src/d2s_itemdb.c` against the REAL saves the
booted 1.14d Game.exe wrote during the w41 targeted-gameplay runs
(`build/w41-targeted-gameplay/**`, read-only; parser half in
`D2S_REAL_VERIFY.md`). This lane walks the ITEM LISTS inside those saves,
cross-checking every structural fact between two independent implementations
— shipped C item stack vs pure-Python bitstream walk (formats.md §8).

## Evidence (4 distinct seals; 15 .d2s copies, all hash-matched to a seal)

Every seal: 985 B, version 96, checksum VALIDATES (Python rotl-left sum ==
stored; `d2r_d2s_verify` rc 0). Items parsed with each run's own five real
tables (Armor/Weapons/Misc/ItemTypes/ItemStatCost); itemdb = 659 rows;
strict + REJECT_UNKNOWN_ITEMS rc 0 (every non-ear code known); round trip
byte-identical (gcc AND clang). All seals: corpse 0, no merc list
(merc_seed 0), golem flag 0; the walk ends exactly at bit 7880 = 8 × 985.

| seal (run/tag) | sha256 | XP | item list (bits) | trees/records |
|---|---|---|---|---|
| run-3-h8x8pmez/after (final) | `88f797a0…` | 66 | main [6720, 7808) | 8 / 8 |
| run-3-h8x8pmez/before | `a35130b1…` | 33 | main [6720, 7808) | 8 / 8 |
| run-1-pwcm5p1n/after | `b1e8689b…` | 33 | main [6720, 7808) | 8 / 8 |
| run-2-msd54e21/after | `bf1ecdee…` | 33 | main [6720, 7808) | 8 / 8 |

## Per-record structure (identical in all 4 seals; 8 single-record trees)

| bits | code | structure |
|---|---|---|
| [6752, 6864) ×4 | `hp1` | simple, starter, belt loc 2, x=0..3, ver 101, 112 b each |
| [7200, 7312) | `tsc` | simple, starter, inventory (store 1) @ (9,3), 112 b |
| [7312, 7424) | `isc` | simple, starter, inventory (store 1) @ (9,2), 112 b |
| [7424, 7608) | `hax` | extended, uid a2f31bb7, q 2 normal, weapon, max_dur 28/dur 28, 184 b |
| [7608, 7808) | `buc` | extended, uid c9899ea3, q 2 normal, armor, def 16, mdur 12/dur 12, 200 b |

Shipped itemdb traits (armor/weapon/stackable/tome/quest via the ItemTypes
"ques" closure) match the Python re-derivation for every code; optional-
field presence follows the traits exactly. C == Python per item on every
structural key; records tile the list (contiguous, byte-aligned, EOF exact
at bit 7880 = 8 × 985).

## Invariants and method

- XP-66 seal's item multiset ⊇ XP-33's (briefed) — and the observed
  evidence binds stronger: **bit-identical** item structures across all
  four seals, item delta of the kill = **0 records** (XP-only change).
- `tests/glm_wave2/d2s_itemdb_real_test.py` (stdlib unittest, 5 tests):
  (1) **Python** (no C): rotl checksum; LSB-first walk of stats, skills,
  and every item container; independent itemdb re-derivation from the
  run's real tables (trait columns + quest closure). (2) **Shipped C**: a
  reader harness in a unique `build/glm2-d2s-itemdb-real/run-*/` dir,
  compiled against `runtime/src/d2s.c` + `d2s_itemdb.c` +
  `address_space.c` (gcc AND clang, `-Wall -Wextra -Werror`), strict +
  reject-unknown parse, byte-identical re-serialization; per-item BIT
  OFFSETS from `d2r_d2s_measure()` prefix differencing — the doc
  round-trips to the original bytes and every record ends byte-aligned,
  so a measured prefix length IS that tree boundary's offset in the file.
  (3) **Cross-checks**: field-for-field C == Python facts; C ranges ==
  Python ranges; cross-seal identity. Artifacts (sha256 manifest + facts
  JSON, structural facts only) under the run dir; no boot, no gameplay,
  no evidence writes, no item bytes in tracked files.

## Honesty notes

Structural fidelity only: codes, flags, qualities, bit ranges. Mapping a
code to its semantic row (name, base stats) in the game's own data tables
awaits the data-table lane; item NAMES beyond the 4-char save codes above
are not reproduced here. ⊇ holds trivially because the lists are identical;
a picked-up drop would appear as exactly one added record. C-side corpse/
merc/golem/socket-child paths only exercise the empty case on these seals.

## Reproduction (repository root)

```sh
python3 tests/glm_wave2/d2s_itemdb_real_test.py      # 5 tests, OK
make poc test runtime && python3 tools/repo_guard.py tree   # green + clean
```

SKIPs cleanly when absent; flipped-fact negative control exits 1.
