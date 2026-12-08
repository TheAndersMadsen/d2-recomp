# glm2-d2s-real-verify — outbox (wave 44)

## FILES

- `tests/glm_wave2/d2s_real_verify_test.py` — new; stdlib unittest (5 tests)
  verifying `runtime/src/d2s.c` against the REAL wave-41 sealed saves.
  Walks `build/w41-targeted-gameplay/**` + `build/w43*/**` read-only; 4
  distinct seals by sha256 (15 copies, all hash-matched to a seal).
  Independent pure-Python header + rotl-checksum + `gf` bitstream stat parse
  (CSvBits from the run's real ItemStatCost.txt) cross-checked against the
  SHIPPED parser: the suite embeds a small C reader harness, compiles it per
  run into a unique `build/glm2-d2s-real-verify/run-*/` dir against
  `d2s.c` + `d2s_itemdb.c` (gcc AND clang, `-Wall -Wextra -Werror`), parses
  strict + reject-unknown with the run's five real tables, and asserts
  `d2r_d2s_verify` OK, C checksum == stored == Python, parse rc=0,
  byte-identical round trip, C stats == Python stats, version 96, HP stats
  6/7 = 14080 everywhere, XP 33 → 66 with the final save985 checksum
  1196849267; also equality with each run's recorded independent-stats.json.
  Writes a sha256 manifest (facts only, no bytes) into its run dir. SKIPs
  cleanly (exit 0, explicit message) when the evidence tree is absent.
- `docs/fleet/D2S_REAL_VERIFY.md` — evidence table (4 seals: sha256, cksum,
  XP, HP, vs facts), method, honesty notes, reproduction (90 lines).
- `docs/fleet/status/glm2-d2s-real-verify.md` — lane status.

## VERIFY

Real evidence present (`build/glm2-d2s-real-verify/run-50icw37g`, gcc +
clang, aarch64):

```text
$ python3 tests/glm_wave2/d2s_real_verify_test.py
test_all_copies_match_a_seal_by_hash ... ok
test_evidence_tree_present ... ok
test_python_header_and_checksum ... ok
test_python_stats_match_published_facts ... ok
test_shipped_parser_fidelity ... ok
Ran 5 tests in 0.9s — OK
```

Harness sample (final seal run-3 after, both compilers identical):
`STORED_CKSUM 1196849267 / COMPUTED_CKSUM 1196849267 / VERIFY_RC 0 /
PARSE_RC 0 ok / ROUNDTRIP_EQUAL 1 / STAT 6 14080 / STAT 7 14080 /
STAT 13 66`.

Negative control (private copy, HP fact 14080→14081): `FAILED (failures=5)`
— oracle binds. Skip-path control (evidence roots pointed at an absent
glob): `Ran 5 tests ... OK (skipped=5)`, exit 0.

```text
$ make poc   → exit 0
$ make test  → Ran 24 tests in 56.2s — OK (exit 0)
$ make runtime → green except FAIL runtime/dt1:
  dt1_test: runtime/src/dt1_test.c:647: test_v41_standard: Assertion
  `d2r_dt1_parse(&d, g.buf, g.len) == D2R_DT1_OK' failed.
  NOT this lane: runtime/src/dt1.c + dt1_test.c carry uncommitted
  glm2-dt1-v41 edits (mtime seconds before the run). d2s lanes PASS:
  d2s_test: 199 checks, 0 failures; d2s_itemdb_test: 119 checks, 0 failures.
$ python3 tools/repo_guard.py tree
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

## STATUS

done. All four sealed checksums VALIDATE in the shipped parser (including
save985's 1196849267) and match independent Python recomputation; 8/8
gcc+clang strict reject-unknown parses with byte-identical round trips;
parsed stats equal the published w41 facts (XP 33 → 66, HP 14080 unchanged)
and each run's recorded independent stats. No parser finding on real saves;
no production proposal. `make runtime` dt1 failure is another worker's
in-flight edit (verified by mtimes + git status), not this lane's change.

## PROPOSALS

- none for `d2s.c` / `d2s_itemdb.c` — the shipped parser is faithful on all
  four real seals (checksum, strict parse, byte-exact round trip).
- none for the Makefile — the suite is standalone by design (evidence lane;
  not wired into `make test`, matching the save-variant-matrix convention).

## NEXT

- When the w36–w41 XP-66 reload run is ever boot-owned and sealed, extend
  `EVIDENCE_ROOTS`-discovered seals automatically (suite already picks up
  any new `run-*/save-verification/*.d2s` without code changes).
- Optional: a dedupe manifest of the frozen/replay-input save copies is
  already written to `build/glm2-d2s-real-verify/run-*/manifest.json`; the
  boot lane could archive it at seal time.
