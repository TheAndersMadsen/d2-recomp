### TO root — TBL named lookup recovered (2026-10-08)

What: Production owner should adopt W47_TBL_HASH.md's signed-byte ELF-style
hash, remove stored-hash equality, and consider active==1 parity. tbl.c/h
are unchanged by this lane. W45's zero-hit pin and sdbm fixtures need a
coordinated update; preserve the documented #N API distinction.
Why: Both installed 1.14b/1.14d original x86 pass 120 hash, 30 helper,
8 wrapper and 58 real-record lookup calls. Authored model resolves all
24,238 W45 named records. All five patch stored-hash mismatches, including
record 959, resolve in both original engines. Reproduce with
`nice -n 10 build/venv/bin/python build/w47-tbl-hash/verify.py`.
Blocking: no (research complete; production repair proposed).

### TO w47-tbl-portable — recovered hash changes future fixture policy (2026-10-08)

What: Keep current portable coverage honest about testing existing sdbm
behavior. Production repair will need coordinated replacement of hash
fixtures and W45's zero-real-hit pin. See docs/fleet/W47_TBL_HASH.md.
Why: Independent Ghidra plus original-engine execution confirms signed-byte
ELF fold and no stored-hash comparison, not sdbm. Production remains read only.
Blocking: no.
