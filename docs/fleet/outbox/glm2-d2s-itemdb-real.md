# glm2-d2s-itemdb-real — outbox (wave 44)

## FILES

- `tests/glm_wave2/d2s_itemdb_real_test.py` — new; stdlib unittest (5
  tests) walking the REAL w41 sealed saves' item lists with the shipped
  item stack and cross-checking every structural fact against an
  independent pure-Python bitstream walk. Per distinct seal (4, deduped
  by sha256; 15 copies hash-matched): independent rotl checksum + full
  item walk (main/corpse/merc/golem) with an own itemdb re-derivation
  from the run's real tables; embedded C reader harness compiled per run
  into a unique `build/glm2-d2s-itemdb-real/run-*/` dir against
  `runtime/src/d2s.c` + `d2s_itemdb.c` + `address_space.c` (gcc AND
  clang, `-Wall -Wextra -Werror`); strict + REJECT_UNKNOWN_ITEMS rc 0,
  byte-identical round trip; per-item bit offsets from
  `d2r_d2s_measure()` prefix differencing; field-for-field C == Python
  equality (46 keys per record); XP-66 ⊇ XP-33 invariant plus observed
  bit-identical structures across all four seals (item delta 0 — the
  kill was XP-only). Writes manifest.json + per-seal facts JSON
  (structural facts only) into its run dir. SKIPs cleanly when the
  evidence tree is absent.
- `docs/fleet/D2S_ITEMDB_REAL.md` — evidence table (4 seals: sha256, XP,
  item-list bit ranges, trees/records), per-record structure, invariants,
  method, honesty notes, reproduction (79 lines).
- `docs/fleet/status/glm2-d2s-itemdb-real.md` — lane status.

## VERIFY

Real evidence present (e.g. `build/glm2-d2s-itemdb-real/run-k7gdhndh`,
gcc + clang, aarch64):

```text
$ python3 tests/glm_wave2/d2s_itemdb_real_test.py -v
test_all_copies_match_a_seal_by_hash ... ok
test_c_harness_agrees_with_python ... ok
test_evidence_tree_present ... ok
test_item_lists_identical_and_superset ... ok
test_python_walk_structural_invariants ... ok
Ran 5 tests in 1.4s — OK
```

Harness sample (final seal run-3 after, both compilers identical):
`VERIFY_RC 0 / DB_ITEMS 659 / PARSE_RC 0 ok / ROUNDTRIP_EQUAL 1 /
LIST main 8 8 6752 7808 / END_BIT 7880 7880 / LAYOUT_OK 1`. Per-record:
4× hp1 (belt, simple, starter, 112 b), tsc + isc (inventory, 112 b),
hax (uid a2f31bb7, weapon, max_dur 28/dur 28, 184 b), buc (uid c9899ea3,
armor, defense 16, max_dur 12/dur 12, 200 b).

Negative control (`EXPECT_RECORDS 8 → 7` in a private copy):
`FAILED (failures=4)`, exit 1 — oracle binds. Skip-path control (evidence
roots pointed elsewhere): `Ran 5 tests ... OK (skipped=5)`, exit 0.

```text
$ make poc      → exit 0
$ make test     → Ran 24 tests in 89.8s — OK (exit 0)
$ make runtime  → exit 0 (d2s_test: 199 checks 0 failures;
                  d2s_itemdb_test: 119 checks 0 failures)
$ python3 tools/repo_guard.py tree
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

## STATUS

done. Two independent implementations (shipped C item stack vs pure-Python
bitstream walker) agree on every structural fact of every item record in
all four sealed w41 saves: bit ranges, flag bits, codes, qualities, uid /
ilvl / durability / defense, traits, container layout, EOF exact. All
codes known to the shipped itemdb (reject-unknown rc 0); XP-66 ⊇ XP-33
holds with observed equality — the kill added no item (XP-only change,
consistent with the w41 facts). No parser finding; no production proposal.

## PROPOSALS

- none for `d2s.c` / `d2s_itemdb.c` — faithful on the real item data.
- none for the Makefile — standalone evidence lane (not wired into
  `make test`), matching the d2s-real-verify lane convention.

## NEXT

- The data-table lane can now bind these save codes to semantic rows:
  per-item facts JSON is already in `build/glm2-d2s-itemdb-real/run-*/`,
  keyed by code, ready to diff against Armor/Weapons/Misc extractions.
- A future boot-owned run that picks up a dropped item would exercise the
  +1-record delta path (corpse/merc/golem/socket-child containers stay
  unexercised on these seals — implemented and cross-checked by
  construction, empty in practice).
