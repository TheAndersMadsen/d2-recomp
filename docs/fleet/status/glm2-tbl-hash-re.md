# glm2-tbl-hash-re — wave 44

State: **DONE, READY TO COMMIT** (2026-10-08).

The true D2 string-TBL name hash is recovered from the 1.14d monolith and
PROVEN on real files: **HashPJW (signed bytes), home = h % HashTableSize**.

## Completed and verified

- Found the loader chain in `priv/game/1.14d/Game.exe` (read-only) via the
  `\StrTable\strtable.cpp` string anchor + `data\local\lng\%s\*.tbl`
  format strings; hash helper at 0x5249E0, lookup at 0x524C60 (addresses
  as facts in docs/fleet/TBL_HASH_RE.md; no disassembly in tracked files).
- Algorithm: h = (h<<4) + (signed char)c, fold h&0xF0000000 (XOR >>24,
  mask 0x0FFFFFFF); helper returns h % hash_size. Lookup: probe
  (slot+1)%size under HashMaxTries, Active==1, strcmp. Stored node
  HashValue = home slot, never read at lookup.
- Validation vs the 29 real TBLs (27 open): 57,157/57,157 well-formed
  named records match; 1.14b corpus 49,764/49,764 = 100%; the only 16
  exceptions are stale/corrupt 1.14d patch payload, characterized and
  pinned (14 verbatim keys + 2 corrupt-home `PoisLenplev` records).
  End-to-end: 57,173/57,173 named keys resolve by name (sdbm: 0/57,174).
- tests/glm_wave2/tbl_hash_re_test.py: 14 checks, OK (skips cleanly when
  build/glm2-tbl-real-verify/ is absent).
- PROPOSAL C snippet for runtime/src/tbl.c written, gcc+clang
  `-Wall -Wextra -Werror -pedantic` clean, vector-matched to Python.
- Ghidra scratch: 1.14d Game.exe import deleted from the agent project
  after the run; no git writes; no Blizzard bytes in tracked files.
