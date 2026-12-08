# status — glm2-text-stack (wave 44)

Date: 2026-10-08
Lane: string-TBL minimal reader per formats.md §6 (menu text foundation).

Delivered:
- runtime/include/d2r/tbl.h — string-TBL reader API (open/lookup/at/
  count/hash_name/errstr), sdbm key hash, "#N" record addressing, house
  dcc/d2s error convention, borrowed-buffer zero-allocation handle.
- runtime/src/tbl.c — decoder: 21-byte header, Indices[], 17-byte nodes,
  linear probing under HashMaxTries, open-time validation of the full
  payload of every active node (u64-safe geometry math), bounds-checked
  everywhere, fuzz-clean.
- runtime/src/tbl_test.c — 612 authored-fixture checks (no Blizzard
  bytes): empty/N-string tables, genuine sdbm collision pair, duplicates,
  stored-hash mismatch, inactive nodes, probe wrap/budget exhaustion,
  truncation at every byte offset, per-byte garble sweep, header
  round-trips, NULL args, LNG evidence (SKIP when priv/ absent).
- docs/fleet/TEXT_STACK.md — format-as-implemented, API, test matrix,
  path to on-menu text, REMAINS list.

Evidence:
- make runtime: PASS runtime/tbl (612 checks) + all sibling tests green.
- gcc AND clang -Wall -Wextra -Werror clean; both direct runs identical.
- ASan/UBSan build clean (build/glm2-text-stack/, gitignored).
- python3 tools/repo_guard.py tree: clean (0 violations).
- priv/game/1.14d/D2.LNG (READ-ONLY): MZ/PE32 resource-only language DLL,
  1536 B, sections .rsrc/.reloc, no exports — NOT a string TBL; facts in
  TEXT_STACK.md, no game bytes tracked.

Adaptation note: no pre-existing tbl module found in runtime/src (grep),
so the new-module lane stood as briefed. Error codes match the dcc.h/d2s.h
house style (OK=0 + sequential enum) rather than the brief's "negative
codes" wording — consistency with siblings won.

Honest limits: CRC is exposed but not validated (algorithm not in
formats.md); fixtures are authored because real TBLs are inside
unextracted MPQs; font .tbl/unicode tables out of scope (REMAINS).
