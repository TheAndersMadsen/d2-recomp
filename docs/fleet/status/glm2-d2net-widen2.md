# status — glm2-d2net-widen2 (wave 44, bench)

Lane: D2Net census closure — the second D2Net selection takes EVERY
non-thunk census body the w1 lane (glm2-d2net-difftest) left
unselected, closing the module's census end-to-end (the
d2sound-widen2 precedent, D2Net edition). Same recipe + gates as the
predecessor; zero new tooling. LANDED.

1. **Corpus `d2net-w2`: 73 new rows** on the real D2Net.dll 1.14b
   PC-100x (fresh reflink sandbox, sha256 `b2bf278c4f13d457…` ==
   priv, 53,302 B). Two strata, frozen pre-run, no eligibility filter:
   leaf_rest = ALL 3 remaining census leaves; nonleaf_rest = ALL 70
   remaining census non-leaves. Census reused read-only from the w1
   artifacts (sha256-asserted); fresh filtered export from a NEW
   persistent Ghidra project `d2net114b-w2b` (isolation — no shared
   project locks): 73 fns / 18,372 ops / 36 distinct ops / 34
   BRANCHIND (32 resolved). w1 (63) ∪ w2 (73) = 136 = every non-thunk
   census body; disjoint, asserted by the suite.
2. **Verdicts: 71 VERIFIED-IDENTICAL (97.3%) / 2 UNTRIAGED-LIVENESS
   (named) / 0 RECORD-ARTIFACT / 0 DIVERGED / 0 UNSUPPORTED-OPS.** Per
   stratum: nonleaf_rest 70/70 (the entire non-leaf remainder),
   leaf_rest 1/3. Op coverage 36/36 distinct ops in VERIFIED rows
   (module union with w1 = 38). Mean pass coverage 67.2% (24 rows at
   100%); all 71 passing rows run a seed to function end; biggest
   verified row `0x6fc349e2` (809 B, 1,844 ops).
3. **The 2 non-pass rows are one body twice**: `0x6fc327c0` /
   `0x6fc34250`, the duplicated 664-byte CRT jump-table dispatcher
   (identical streams, 82 differing bytes = displacement/jump-table
   fields only — proven live from the sandbox bytes by the suite).
   Budget-edge dead-flag class only (LIFTER.md §11): each body's
   completed seeds verify identical; the 16-pair doubled-budget probe
   (`--seeds 8 --prefix 40001`) leaves ZERO seed in any semantic class.
   Reruns run2/run3 reproduce run1 exactly (73/73 verdicts AND
   per-seed outcomes).
4. **Hard rows all verified 4/4**: both float-hinted bodies (the hint
   was conservative — zero FP p-code ops in these bodies), the 2
   unresolved-BRANCHIND row `0x6fc34008`, both CALLOTHER
   (LOCK-spinlock) rows, the DLL entry point, and the static-CRT
   `__exit`/`_malloc`/`__global_unwind2`/`__local_unwind2` family.

## Corpus after the lane

Canonical combined corpus 3760 → **3833 unique rows** (3635 VERIFIED /
48 VERIFIED-DEADFLAG / 95 UNTRIAGED-LIVENESS / 38 RECORD-ARTIFACT / 11
classified DIVERGED / 2 INCONCLUSIVE / 4 UNSUPPORTED-OPS); D2Net
module corpus 63 → **136 rows — census CLOSED**; family count 40 → 41
pending the canonical-refresh fold-in. Full tables:
`build/glm2-d2net-widen2/d2n2_tables.md`.

## Verification (all green, see outbox)

- `python3 tests/glm_wave2/d2net_widen2_test.py` → 16 tests OK
  (SKIP-not-fail proven: 14 skips, 0 failures with artifacts absent)
- `python3 tools/recomp/difftest/test_difftest.py` → harness OK
  (untouched, 23 tests)
- `make poc test runtime` → exit 0
- `python3 tools/repo_guard.py tree` → clean (sandbox bytes gitignored)

No git writes, no boot, no sockets (data-plane module only); priv/ and
the w1 lane's artifacts read-only; run artifacts under
build/glm2-d2net-widen2/ (gitignored, unique per-run dirs). Tool state
== the frozen wave-44 chain every family ran under (run `20180a04…`,
compare `bc4146d6…`, scale `3096995e…`, pcodelift `fc227259…`,
export_pcode `a30aa813…`).
