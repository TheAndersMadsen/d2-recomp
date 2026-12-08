# W45 TBL verify — `runtime/src/tbl.c` vs real language tables +
# authored collision/Unicode corpus

Lane: wave 45 `w45-tbl_verify`. Successor to wave 44
`glm2-tbl-real-verify` (`docs/fleet/TBL_REAL_VERIFY.md`); does NOT
repeat its full 29-file sweep. Delta delivered here:

1. the C reader now EXECUTED end-to-end (wave 44's tracked suite only
   pinned recorded evidence), gcc AND clang builds, `-Wall -Wextra
   -Werror -pedantic`, cross-checked against an independent Python
   parser written from `docs/research/formats.md` §6;
2. authored collision corpus incl. TRUE 32-bit sdbm collisions
   (wave 44 had none) and high-byte/Unicode cases;
3. budget-capped fresh extraction (6 files / 1.65 MiB) via the existing
   `tools/mpq.py` only; every file sha256-IDENTICAL to the wave-44
   run-001 manifest (no drift);
4. one documentation correction to wave-44 verdict 2 (below).

## HEADLINE (2026-10-08, runs run-20261008-090750 / -090916)

**24/24 tests green, two consecutive runs. All 6 sampled real tables
sha256-identical to run-001; 25,501 records total, every one byte-exact
between the C reader and the independent parser (gcc == clang output);
24,238 named keys, 0 hash-path hits — wave-44 verdict 2 (sdbm hash
REFUTED) re-confirmed; 1,159 records carry high-byte (non-ASCII)
content. New fact: wave-44's "stored HashValue < hash_size always"
does NOT extend to 1.14d patch tables — exactly 1 counterexample.
True string hash and header u16 CRC remain UNRESOLVED.**

## Sample (budget-capped; universe = 29 files, wave-44 swept them all)

| source | table | bytes | records | hash_size | max_tries | identity |
|---|---|---|---|---|---|---|
| d2data | eng\string.tbl | 390,570 | 5,391 | 5,393 | 5,192 | = run-001 |
| d2data | eng\BETA\string.tbl | 297,322 | 5,390 | 5,393 | 5,316 | = run-001 |
| d2exp | DEU\string.tbl | 412,193 | 5,322 | 5,323 | 5,208 | = run-001 |
| d2exp | JPN\string.tbl | 390,579 | 5,391 | 5,393 | 5,192 | = run-001 |
| d2exp | ENG\expansionstring.tbl | 173,234 | 2,818 | 2,819 | 2,453 | = run-001 |
| patch_d2_114d | ENG\patchstring.tbl | 53,008 | 1,179 | 1,181 | 1,179 | = run-001 |

All version 1; `DataStartOffset == 21 + 2*N + 17*H` (exact layout fit)
on all 6; header u16 CRCs recorded opaque in
`build/w45-tbl_verify/run-*/manifest.json` (`real_summary[].crc`).

## Findings

1. **Reader identity: CONFIRMED.** For every record of every real file
   (and every authored fixture): `d2r_tbl_at(n)` key/value bytes ==
   independent Python parse == C `lookup("#N")`; gcc binary output ==
   clang binary output byte-for-byte; `active_count` == active nodes;
   `node.Index == record position` on all 25,501 records. Known-string
   fact pinned: d2data `eng\string.tbl` is 390,570 bytes / 5,391
   records (the wave-44 headline table, sha256-verified first).
2. **Hash path: still REFUTED (verdict 2 re-confirmed).** 24,238 named
   real keys probed through tbl.c's sdbm path: 0 hits. The suite PINS
   this (test_sdbm_hash_path_refuted_on_real_files) — if it ever goes
   green, someone identified Blizzard's true hash and the docs must be
   updated consciously. Unresolved fields stay exposed honestly: true
   string hash and header CRC are NOT guessed anywhere in this lane.
3. **NEW — stored-HashValue bound refined.** Wave 44 reported "every
   node's stored u32 ALWAYS < hash_size (max 5392 = 5393-1)". My
   sha256-identical sample contradicts the generalization: patch_d2
   1.14d `ENG\patchstring.tbl` record 959 (slot 1063, key at raw
   KeyOffset 43,187 — a `PoisLen...` stats-style key) stores
   **1,966,795 >= hash_size 1,181**; all other fields of that node are
   coherent; it is the ONLY violation in 25,501 records. tbl.c never
   relies on the bound (named path compares full-u32 hash equality;
   `#N`/`at` never read the field) — so this is a correction to
   TBL_REAL_VERIFY.md verdict 2's side-claim, not a code defect. The
   "home slot" interpretation must be considered UNPROVEN for 1.14d
   patch repacks. Pinned exactly (test_stored_hash_home_slot_bound).
4. **Collision handling: CONFIRMED.** Deterministic birthday search
   finds TRUE 32-bit sdbm collision pairs (distinct keys, identical
   hash); both keys resolve to their own values through full probes.
   Engineered home-slot chains at slots 15,0,1,2 of a 16-slot table
   resolve with wrap-around at depths 1..4; probe-budget boundaries
   (0/1/2/3/4 tries) each return exactly the right prefix of the
   chain; budget 0 kills named lookup but NOT `#N` addressing;
   duplicate keys resolve first-wins while `#11` still addresses the
   shadowed record.
5. **Unicode / high bytes: CONFIRMED.** `d2r_tbl_hash_name` is
   unsigned-char sdbm (0x80 -> 0x80, not sign-extended), verified
   through the real C for keys `caf\xe9`, `\xc3\xa9lite`, `\x80\x81\xff`;
   values round-trip byte-exact incl. an embedded NUL
   (`A\x00B`, ValueLength 4, returned length 3) and empty values
   (ValueLength 1, returned length 0); empty key (hash 0) is lookup-
   able. Real files add 1,159 non-ASCII records (DEU cp1252, JPN
   Shift-JIS) with byte-exact identity.
6. **Record-addressing semantics pinned.** A literal `#5` KEY in the
   table is shadowed by `#5` addressing (documented precedence);
   `#abc` / `##5` / `#4294967296` are NOT_FOUND even when present as
   literal keys; a node whose Index != record position makes named
   lookup report node.Index while `at(n)`/`#n` report n (tbl.c
   semantic split; real files always have Index == position); broken
   `Indices[]` entries (inactive / 0xFFFF slot) pass open — open
   validates active-node payloads only — and fail NOT_FOUND at lookup
   (idx_miss == 0 on real files, matching run-001).
7. **Malformed input: fails closed.** 8 authored corruptions (empty,
   header-20, indices cut, nodes cut, blob cut, HashTableSize 0,
   ValueLength 0, KeyOffset past EOF) all yield the documented error
   codes (TRUNCATED / BAD_TABLE), no crash, gcc build.
   MaxTries fact worth recording: real files set it BELOW hash_size
   (e.g. 5,192 < 5,393), not equal.

## Reproduce (unique per-run dir; one nice-10 compiler at a time)

    nice -n 10 python3 tests/glm_wave45/tbl_real_test.py -v
    # -> Ran 24 tests ... OK (two consecutive runs OK)
    python3 tools/repo_guard.py tree
    # -> repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)

The suite generates its own C harness under
`build/w45-tbl_verify/run-<utc>-<pid>/` (untracked build artifact),
compiles it against `runtime/src/tbl.c` with gcc then clang
(`nice -n 10`, serial), extracts the 6-file sample with `tools/mpq.py`
from the staged tomes + `priv/game/1.14d/patch_d2.mpq`, and writes
`manifest.json` with frozen input/output hashes
(tbl.c 885f7c2c..., tbl.h dc379d85..., mpq.py 76ef4f0b...; harness
gcc 0388ca9d... / clang a5639b88...). No Blizzard bytes in tracked
files; no runtime edits; no game strings pasted into docs.

## Honesty notes

- True string hash: UNRESOLVED (wave-44 verdict 2; ~200 candidates
  refuted). Header u16 CRC: UNRESOLVED (verdict 3; 105 candidates
  refuted). This lane adds zero hash/CRC speculation.
- Sample is 6 of 29 files chosen for language/format coverage under a
  3 MiB self-imposed cap; completeness claims live in wave-44's
  full sweep, not here.
- The stored-hash counterexample rests on the 1.14d patch_d2 repack
  payload; whether Blizzard's original writer ever emits such values
  is unknowable without the game binary.
- Suite skips cleanly (no false green) when the MPQs or a compiler are
  absent; on this machine nothing was skipped.

## Status

DONE within budget and ownership. tbl.c required NO changes — every
authored edge and every real record behaves per its documented
contract. Proposals for files I don't own are in my final report /
outbox.
