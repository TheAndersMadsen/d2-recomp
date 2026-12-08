# TBL_HASH_RE — the TRUE D2 string-table name hash (wave 44, glm2-tbl-hash-re)

Lane: reverse-engineered the name→slot hash out of the 1.14d monolith
(`priv/game/1.14d/Game.exe`, sha256 `631066c1…`, READ-ONLY) after
TBL_REAL_VERIFY refuted sdbm (0/57,174 name lookups on real files).
**Result: HashPJW (the Dragon-Book / ELF hash fold) over SIGNED bytes.
Validated against all 27 open real TBLs: 57,157/57,157 well-formed named
records match `hash % HashTableSize`; the 1.14b corpus is 49,764/49,764
(100.000%). PROPOSAL for `runtime/src/tbl.c` at the bottom.**

## Algorithm (as compiled; Game.exe facts below)

    h = 0
    for each byte c of key (NUL-terminated, SIGNED char / MOVSX):
        h = (h << 4) + c                    # u32 wraparound
        g = h & 0xF0000000
        if g != 0:
            h ^= (g >> 24)                  # high nibble folds to bits 4-7
            h &= 0x0FFFFFFF                 # drop the high nibble
    home_slot = h % HashTableSize

- Case-sensitive; ASCII keys behave like the unsigned variant; bytes
  ≥ 0x80 are sign-extended (MOVSX), which changes their hash.
- Authored vectors (pinned in tests/glm_wave2/tbl_hash_re_test.py):
  `""→0x0`, `"a"→0x61`, `"aq"→0x681` == `"ba"→0x681` (true collision),
  `"zora"→0x81681` ≠ `"Zora"→0x61681`, `"\x9c"→0x0FFFFF6C`,
  `"0123456789"→0x067BAEE9` (two fold rounds).

## Game.exe 1.14d facts (addresses only; base 0x400000, PE32)

- `0x5249E0`–`0x524A21`: the hash helper `(name, hash_size) → h % size`.
  Loop body: `MOVSX` byte, `SHL 4`, `ADD`, `AND 0xF0000000` + fold
  (`SHR 0x18` / `XOR` / `AND 0xFFFFFFF`), then `DIV` by hash_size.
- `0x524C60`–`0x524CE7`: the string-table name lookup
  (module string `\StrTable\strtable.cpp` @ `0x6E0334`): nodes at
  `tbl + 21 + 2*NodesNumber` (u16 count @ +2, u32 hash_size @ +4,
  u32 HashMaxTries @ +13), 17-byte stride, `Active == 1` check,
  KeyOffset u32 @ node+7 (absolute), inline strcmp, probe
  `(slot + 1) % hash_size` under HashMaxTries. **The stored node
  HashValue field is never read here** — it is the record's HOME SLOT
  (build-time metadata; may differ from the physical slot when the
  builder linear-probed a collision).
- Table-open path: `0x525920` (file read) called from the loader that
  references `data\local\lng\%s\{expansionstring,patchstring,string}.tbl`
  (@ `0x6E028C`/`0x6E02B4`/`0x6E02F9`) via `0x525C98`/`0x525E27`.
- Unnamed/`#N` addressing sits in `0x524A30` (index ≥ 20000 →
  patchstring, ≥ 10000 → expansionstring — matches tbl.c's `#N`).

## Validation (29 real TBLs from build/glm2-tbl-real-verify/run-001/)

- Universe: 29 files sampled by TBL_REAL_VERIFY; 27 open under tbl.c's
  open contract (ITA/JPN patchstring rejected = damaged payload, as
  recorded). 60,809 active records; 57,173 named (key ∉ {"x","X",""}).
- **Home-slot identity: 57,157/57,157 well-formed named records satisfy
  `HashPJW_signed(key) % hash_size == stored HashValue`.** The 1.14b
  d2data/d2exp corpus alone: 49,764/49,764 = 100.000%.
- 16 non-matches, all in 1.14d patch_d2 patchstring files, all stale
  payload (same family as the rejected ITA/JPN files): 14 have a valid
  home that contradicts both the hash and (for 3) their own slot, and
  13/14 keys are garbage fragments absent from sibling languages
  (pinned verbatim in the test); 2 (`PoisLenplev`, eng+esp) have a
  corrupt home field (1,966,795 / 187,137 vs hash_size 1181).
- **End-to-end lookup: probing from the computed home with strcmp
  resolves 57,173/57,173 named keys** (sdbm resolved 0/57,174 on the
  same files). Findability never consults the stored home — proven by
  the synthetic test that corrupts it and still resolves every key.
- Reproduce: `python3 tests/glm_wave2/tbl_hash_re_test.py -v`
  (skips cleanly when the evidence dir is absent).

## PROPOSAL for runtime/src/tbl.c (that lane owns the file)

Replace `d2r_tbl_hash_name` (sdbm is refuted) and drop the
`node_hash(t, slot) != h` comparison in `d2r_tbl_lookup` (the stored
field is a home slot, not a hash; mismatches would skip findable
records):

```c
uint32_t d2r_tbl_hash_name(const char *key)
{
    uint32_t h = 0;
    if (key == NULL) return 0;
    while (*key) {
        h = (h << 4) + (uint32_t)(int)(signed char)*key++;
        if (h & 0xF0000000u) {
            h ^= (h & 0xF0000000u) >> 24;
            h &= 0x0FFFFFFFu;
        }
    }
    return h;
}
/* lookup: slot = d2r_tbl_hash_name(key) % t->hash_size;
 * probe (slot + i) % t->hash_size for i < t->hash_max_tries,
 * skip Active != 1, match strcmp(KeyOffset string, key). */
```

Snippet compile-checked with gcc and clang at
`-std=c11 -Wall -Wextra -Werror -pedantic` (scratch under build/) and
vector-compared against the Python reference. Keeping the stored
HashValue exposed as `home` metadata (u32, always < hash_size on
well-formed files) is worthwhile; matching on it is not.

## Status

DONE. Deliverables: this doc, tests/glm_wave2/tbl_hash_re_test.py
(14 checks: 9 algorithm/synthetic + 5 real-evidence, all green),
status + outbox notes. No git writes; no game bytes in tracked files
(algorithm, addresses and counts only); Ghidra scratch import of the
1.14d monolith deleted after the run.
