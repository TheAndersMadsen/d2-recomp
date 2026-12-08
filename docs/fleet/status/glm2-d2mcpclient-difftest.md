# status — glm2-d2mcpclient-difftest (wave 44, bench; NEW family)

Lane: point the module-agnostic difftest harness at D2MCPClient.dll — the
Battle.net game-client protocol helper module, the EIGHTEENTH PE in the
differential corpus (the proven d2win-w1/fog-w1 selection recipe reused
unchanged). LANDED (finalize: the first instance late-flushed the doc +
test at `4239d78` but died before the status/outbox; this instance
verified every artifact from the build tree, re-proved the gates, trimmed
the doc to the <=70-line lane-doc budget, and wrote the missing reports).

1. **Corpus `d2mcpclient-w1`: 79 new rows** on the real D2MCPClient.dll
   1.14b PC-100x (sandbox reflink, sha256 `7d759347355e3f25…` == priv,
   49,212 B). Five strata, frozen pre-run, no priors: ord_leaf = ALL 38
   census-leaf ordinals; ord_call = 15 of the 25 banded non-leaf
   ordinals (pool 10 = the named widen2 pool); small 12; medium 6 (pool
   exhausted); nonleaf 8. Export facts: image base 0x6fa50000, ordinal
   base 10000, 63 slots ALL code-bearing, zero named exports, zero empty
   slots, zero aliases (63 unique VAs); census 180 functions / 18
   thunks / 59 leaves; zero BRANCHIND; 74 imports validated.
2. **Verdicts: 69 VERIFIED-IDENTICAL (87.3%) / 3 UNTRIAGED-LIVENESS
   (named) / 1 RECORD-ARTIFACT (named) / 6 DIVERGED (classified, named)
   / 0 UNSUPPORTED-OPS.** Per stratum: ord_leaf 38/38, ord_call 11/15,
   small 12/12, medium 5/6, nonleaf 3/8. Op-type coverage 100% (36/36
   distinct ops in VERIFIED rows). Mean pass coverage 84.2%; 64/79 run a
   seed to function end. Reruns run2/run3 == run1 exactly (79/79
   verdicts AND per-seed outcomes); the 80-pair doubled-budget probe
   (`--seeds 8 --prefix 40001`) keeps every non-pass row in its run1
   class.
3. **Zero unexplained DIVERGED.** The 6 DIVERGED rows are one named
   ORACLE-side artifact class (`EMU-REP-FLAG-LEAK`): first divergence is
   a `jb` at the MSVC inline block-copy tail `cmp edx,0xffff / rep
   movsb / jb` (byte-identical 81 FA / F3 A4 / 72 at all six sites,
   pinned in the real bytes by the suite); the harness's Unicorn oracle
   leaks a CF/AF-clearing write across a `rep movsb` iteration while
   Intel SDM Vol 2A defines REP MOVS as flag-preserving, so the
   SDM-faithful lifted TU correctly keeps the cmp's CF=1 and takes the
   branch — every downstream image difference is that one branch flip's
   fallout; zero lifted-semantics divergence. Sites+seeds pinned in
   provenance.json; replayed from saved oracle traces
   (`replay_oracle_trace.py`). The 3 UL rows are the budget-edge
   dead-flag class (`_strncpy 0x6fa55b00`, `_memset 0x6fa55df0`,
   `FUN_6fa54bd0` — the static-CRT body class); the 1 RA row
   (`FUN_6fa51df0` seed 0) is the FLAG_POLICY stale-record class.
4. **1.14d provenance pinned honestly.** `priv/game/1.14d/` ships no
   D2MCPClient.dll and both 1.14d patch installers' patch.lst (1153 +
   215 lines, 0 bad) carry ZERO D2MCPClient targets — a 1.14d install
   runs the base-install D2MCPClient.dll, the exact bytes verified here
   (the base-install carryover finding, now sixteen DLLs wide).

## Corpus after the lane

Combined corpus 3239 → **3318 unique rows** (3145 V / 47 VD / 80 UL /
35 RA / 9 classified D / 2 INC / 0 UO); D2MCPClient module corpus 0 →
**79 rows**. Concurrent-lane note: d2lang-w1 (+79) and d2sound-widen2
(+172) branched from the same 3239 base — the disjoint union (3569) is
the next canonical refresh's fold. Full tables:
`build/glm2-d2mcpclient-difftest/d2m1_tables.md`.

## Verification (all green, see outbox)

- `python3 tests/glm_wave2/d2mcpclient_difftest_test.py` → 21 tests OK
- `python3 tools/recomp/difftest/test_difftest.py` → harness OK (untouched)
- `make poc test runtime` → exit 0
- `python3 tools/repo_guard.py tree` → clean (sandbox bytes gitignored)

No git writes, no boot, priv/ read-only; run artifacts under
build/glm2-d2mcpclient-difftest/ (gitignored, unique per-run dirs). Tool
state == the frozen wave-44 chain (run `20180a04…`, compare `bc4146d6…`,
scale `3096995e…`, pcodelift `fc227259…`).

## EMU-REP-FLAG-LEAK comparator succession (root, 2026-10-09)

Rule commit 670fab46 (compare.repleak_witness + run.py --oracle-repleak
verified + pass-oracle-repleak rank 2.2 + ORACLE-REPLEAK canonical column):
the six named oracle-leak rows classify pass-oracle-repleak in the
succession reruns `d2m1-run4-repleak`/`d2m1-run5-repleak` (79 rows — 69 V +
6 ORACLE-REPLEAK + 3 UL + 1 RA + 0 DIVERGED; rerun x2 verdict-identical;
every other row keeps its run3 verdict). Witness frozen per-seed as data:
tail 81faffff0000f3a472, oracle CF=1 after the cmp -> CF=0 at the jb across
only-rep pre-states, lifted CF=1 (REP MOVS flag-preserving, SDM Vol 2A).
Canonical cites run4-repleak; DIVERGED drops 16 -> 10 corpus-wide.
