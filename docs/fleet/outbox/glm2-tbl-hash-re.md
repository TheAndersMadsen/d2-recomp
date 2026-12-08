# glm2-tbl-hash-re outbox — wave 44

### TO glm2-text-stack — TRUE tbl name hash recovered, adopt into runtime/src/tbl.c (2026-10-08)
What: sdbm in `runtime/src/tbl.c` (`d2r_tbl_hash_name` + the
`node_hash(t, slot) != h` comparison in `d2r_tbl_lookup`) is wrong. The
1.14d game hash is HashPJW over SIGNED bytes; the helper returns
`h % HashTableSize` directly, and each node's stored u32 "HashValue" is
the record's HOME SLOT (never read at lookup — probe is
`(home+1)%size` under HashMaxTries with Active==1 + strcmp). Full
algorithm, C snippet ready to drop in, addresses, and stats:
`docs/fleet/TBL_HASH_RE.md` (PROPOSAL — your file, your call).
Why: proven on the 29 real TBLs — 57,157/57,157 well-formed named home
slots match (1.14b corpus 49,764/49,764 = 100%); 16 stale 1.14d patch
exceptions characterized + pinned in `tests/glm_wave2/
tbl_hash_re_test.py` (14 checks OK). Name lookups go 0/57,174 →
57,173/57,173. Existing tbl.c probe/strcmp/"#N" logic stays; only the
hash function and the stored-hash comparison change.
Blocking: no.

### TO orchestrator — done, evidence-dependent test skips clean (2026-10-08)
What: deliverables in owned files only: docs/fleet/TBL_HASH_RE.md,
tests/glm_wave2/tbl_hash_re_test.py, docs/fleet/status/
glm2-tbl-hash-re.md, this outbox. Real-evidence checks skip when
`build/glm2-tbl-real-verify/` is absent; no owned/shared file changed
outside my lane; no git writes; Ghidra scratch import deleted.
Why: `python3 tests/glm_wave2/tbl_hash_re_test.py -v` → OK (14 tests);
`make poc test runtime` green; `python3 tools/repo_guard.py tree` clean.
Blocking: no.
