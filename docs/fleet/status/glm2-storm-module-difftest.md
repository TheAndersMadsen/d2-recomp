# status — glm2-storm-module-difftest (wave 44, bench #24)

Lane: point the module-agnostic difftest harness at a SECOND module —
Storm.dll — beyond the single Game.exe corpus (difftest-recover precedent;
SStr ordinals were proven there once). LANDED.

1. **Corpus `storm-widen1`: 62 new rows** on the real Storm.dll 1.14b
   PC-100x (sandbox reflink, sha256 `602dcd199e9f…` == priv). Five
   strata, frozen pre-run, disjoint from both priors (the 60-smallest
   `storm` selection + 18 `stormcrypto` ordinals = 78 entries):
   ord_leaf = ALL 15 census-leaf code-bearing ordinals outside 501–518;
   ord_call = 15 banded non-leaf ordinals; small 12 / medium 12 leaves;
   nonleaf 8. Census: 825 functions / 346 code-bearing ordinals / zero
   named exports (base 101).
2. **Verdicts: 55 VERIFIED-IDENTICAL (88.7%) / 5 UNTRIAGED-LIVENESS
   (named) / 1 RECORD-ARTIFACT (policy-proven, ord 494) / 1 DIVERGED
   (explained, ord 492) / 0 UNSUPPORTED-OPS.** Op-type coverage 100%
   (45/45 distinct ops in VERIFIED rows). Reruns run2/run3 reproduce
   run1 exactly (62/62 verdicts AND per-seed outcomes).
3. **The DIVERGED row is classified, not unexplained.** ord 492
   `0x6ffcd5a0`, `shr` @ `0x6ffcd5c1` (PF/SF claim 1, oracle 0):
   12-seed diagnosis shows seeds 1/4 are policy-proven UNSAT records at
   the SAME producer (FLAG_POLICY.md theorem), seeds 0/5/6/7 repeat the
   same-site flag-image-only mismatch with a byte-identical observable
   stream, 6/12 complete clean — the stale lifted flag-record class,
   with the corpus 4-seed window landing on seeds where the policy's
   conservative guards do not fire (the `__chkstk` boundary precedent).
   Zero pc/register/write/call differences on any seed.
4. **1.14d provenance pinned honestly.** `priv/game/1.14d/` ships no
   Storm.dll and both 1.14d patch installers' patch.lst (1153 + 215
   lines, 0 bad) carry ZERO Storm targets — a 1.14d install runs the
   base-install Storm.dll, the exact bytes verified here.

## Corpus after the lane

Storm module corpus 38 → **100 rows** (93 VERIFIED / 5 UNTRIAGED-LIVENESS
/ 1 RECORD-ARTIFACT / 1 classified DIVERGED); combined roll-up with the
530-row Game.exe corpus and dsetup: 670 rows. Full tables:
`build/glm2-storm-module-difftest/stormw1_tables.md`.

## Verification (all green, see outbox)

- `python3 tests/glm_wave2/storm_difftest_test.py` → 16 tests OK
- `python3 tools/recomp/difftest/test_difftest.py` → harness OK (untouched)
- `make poc test runtime` → exit 0
- `python3 tools/repo_guard.py tree` → clean (sandbox bytes gitignored)

No git writes, no boot, priv/ read-only; run artifacts under
build/glm2-storm-module-difftest/ (gitignored, unique per-run dirs).

## shr-record-repair lifter succession (root, 2026-10-09)

pcodelift.find_shr_of_fixes widened to the FULL five-flag shr record: SF/ZF/PF
emitted result-based for count != 0 (forced stores — the difftest compares final
flag state), const-count candidates accepted, CF + the OF fallback arms kept
(pcodelift 7610c85f). Oracle-replay experiment (seeds 0/1 of 0x6ffcd5a0) proved
the oracle was result-based all along (ECX=0x20007338 count=24 -> 0x20,
PF=0/SF=0). Succession runs `stormw1-run4-srec`/`-run5-srec` (62 rows — 57 V +
5 UL + 0 VD/RA/DIVERGED; rerun x2): the 0x6ffcd5a0 DIVERGED row and the
0x6ffcd600 RECORD-ARTIFACT row both verify pass outright; every other row keeps
its frozen verdict; the ver-1 generation's four flag-policy VD conversions are
SUBSUMED. Lifter regression suites green (463 fp80 + 1496 regression samples).
Canonical cites run4-srec; DIVERGED 9 -> 8 corpus-wide.
