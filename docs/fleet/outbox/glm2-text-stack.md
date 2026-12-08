# outbox — glm2-text-stack (wave 44)

FILES:
- runtime/include/d2r/tbl.h — string-TBL minimal reader API: 21-byte
  header struct (CRC opaque, NodesNumber, HashTableSize, Version,
  DataStartOffset, HashMaxTries, FileSize), Indices[]/node views,
  d2r_tbl_open (borrows the caller buffer, no allocation), d2r_tbl_lookup
  (sdbm hash + linear probe under HashMaxTries, or "#N" record addressing
  for unnamed x/X keys), d2r_tbl_at (record-order iteration via Indices),
  d2r_tbl_count (declared records), d2r_tbl_hash_name (sdbm, test-facing),
  d2r_tbl_errstr. House dcc.h/d2s.h error enum (OK=0 + sequential).
- runtime/src/tbl.c — implementation: u64-safe geometry check, open-time
  validation of every active node's key (NUL in range) and value
  (ValueOffset+ValueLength <= len, ValueLength INCLUDES the NUL), probe
  skipping inactive nodes and stored-hash mismatches (first match wins =
  duplicate semantics), bounds-checked field readers, fuzz-clean.
- runtime/src/tbl_test.c — 612 checks, authored fixtures only (real TBLs
  are inside unextracted MPQs): sdbm vectors + hardcoded birthday-searched
  collision pair (cxvridqv/bylpjlui -> 849966033), empty/N-string tables,
  duplicate keys, stored-hash mismatch, inactive nodes, raw probe fixture
  (wrap-around, budget exhaustion, zero budget), header round-trips,
  truncation at every byte offset (all -> TRUNCATED), per-byte garble
  sweep, NULL args, LNG evidence block (SKIP when priv/ absent; prints
  numeric/PE facts only, never game bytes).
- docs/fleet/TEXT_STACK.md — 89-line brief: format as implemented, API,
  test matrix, LNG facts, 5-step path to on-menu text, REMAINS list.
- docs/fleet/status/glm2-text-stack.md, docs/fleet/outbox/glm2-text-stack.md.
- artifacts (gitignored): build/glm2-text-stack/ (both-compiler builds,
  ASan/UBSan build + run, draft iterations).

VERIFY:
- make runtime -> `PASS runtime/tbl` (`runtime tbl: PASS (612 checks)`);
  all sibling runtime tests still green (26 PASS lines).
- gcc AND clang -std=c11 -Wall -Wextra -Werror clean; direct runs of both
  binaries byte-identical output.
- ASan+UBSan build: runtime tbl: PASS (612 checks), no reports.
- make poc test runtime: green (no FAIL lines).
- python3 tools/repo_guard.py tree -> "clean — no Blizzard binaries/assets
  tracked (0 violations)".

STATUS: done (string-TBL minimal reader complete per formats.md §6
checklist; font TBL + real-MPQ TBL verification explicitly out of scope,
documented in REMAINS).

PROPOSALS:
- None blocking. Future Makefile niceties (not needed now): DEPS_tbl is
  empty — the generic rule already links tbl.c + address_space.c.
- For the real-TBL successor: extract data\local\lng\ENG\*.tbl from
  d2exp.mpq under priv/ (mpq.c exists) and add byte-exact golden tests;
  confirm the u16 CRC algorithm then.

NEXT: font .tbl decoder ("Woo!\x01" header, 14-byte glyph records -> DC6
frame + advance) is the next text-stack module; it composes with dc6.c and
this reader to close the menu-text loop (TEXT_STACK.md § path to on-menu
text, steps 3-5).
