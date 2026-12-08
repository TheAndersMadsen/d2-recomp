# outbox — glm2-callee-stubs (wave 44, closure)

FILES:
- tools/recomp/difftest/ — NO code changes this launch: the stub
  capability was assessed complete and already committed (`1a05cba` in
  checkpoint `8c0f30b`): run.py `--stub ADDR=RET[=NAME]` (repeatable,
  parse_stubs, meta `stubs[]`, `stub_hits`), emu.py pinned-call oracle
  (EAX=RET, ECX=EDX=0, ring index not consumed, call still logged,
  noreturn/cleanup priority), lifted side via the stubs.bin "D2DP"
  trailer (image.py dump pins / harness.c pin_val), scale.py
  `select --nonleaf-float`, later `--callee-contract` (W47).
- tests/glm_wave2/callee_stubs_test.py — build-dir default moved from
  build/w45-difftest_recovery/ to build/glm2-callee-stubs/ (lane
  namespace; D2R_CALLEE_TEST_BUILD still overrides). 12 tests, unchanged
  semantics.
- docs/fleet/CALLEE_STUBS.md — restructured to the brief's ≤90 lines
  (exactly 90): trust model, CLI + semantics, selection integration,
  6-FISTP demo evidence incl. this launch's fresh rerun, limits, NEXT.
  W45/W47 history compressed to pointers (full records remain in
  W45_NONLEAF_TRIAGE.md / W47_DIFFTEST_X87.md).
- docs/fleet/status/glm2-callee-stubs.md, this outbox (new).
- (non-tracked) build/glm2-callee-stubs/demo-r2/** — fresh 3-regime
  rerun of the 6 non-leaf census FISTP functions from a reflink copy of
  the frozen wave-45 tree (inputs read-only; outputs unique per regime).

VERIFY:
- python3 tools/recomp/difftest/test_difftest.py
  -> Ran 23 tests in 1.814s — OK
- python3 tests/glm_wave2/difftest_scale_test.py
  -> Ran 6 tests in 0.008s — OK
- python3 tests/glm_wave2/difftest_recover_test.py
  -> Ran 12 tests in 0.007s — OK
- python3 tests/glm_wave2/gameexe_corpus_test.py
  -> Ran 12 tests in 0.010s — OK
- python3 tests/glm_wave2/gameexe_float_corpus_test.py
  -> Ran 12 tests in 0.129s — OK (the brief's "18" baseline is not
  present in the tree; the suite is at its landed 12, all green)
- python3 tests/glm_wave2/flag_policy_test.py
  -> Ran 19 tests in 0.002s — OK
- python3 tests/glm_wave2/callee_stubs_test.py
  -> Ran 12 tests in 2.725s — OK
- python3 tools/repo_guard.py tree
  -> repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
- demo (build/venv/bin/python build/glm2-callee-stubs/demo-r2/corpus-demo.py):
  default rc=1 stable=True {'pass': 3, 'fail': 1, 'untriaged-liveness': 2}
  pin0   rc=1 stable=True {'pass': 3, 'fail': 1, 'untriaged-liveness': 2}
  pin1   rc=1 stable=True {'pass': 3, 'fail': 1, 'untriaged-liveness': 2}
  verified non-leaf rows in ALL regimes, all 4 seeds:
  0x605080, 0x605f00, 0x61bce0; liveness 0x679190, 0x679250;
  honest fail 0x67a140 (seed 2 passes). rc=1 is correct — the failed
  row stands; no comparator change. Full tail in demo-summary.log.

STATUS: done. Callee stubbing is implemented, tested (12 dedicated
tests + 23 harness tests green), documented within the 90-line cap, and
demonstrated on real census functions: the 6 non-leaf FISTP functions
the float-corpus lane flagged now run end to end, with 3 of them
oracle-graded VERIFIED-IDENTICAL under seeded, pin=0 and pin=1 stub
regimes — "verified modulo stubs". The remaining rows are honestly
classified (2 budget-bound liveness, 1 fail with a W45-triaged cause).

PROPOSALS:
1. pcodelift lane (liveness/elision): `0x67a140`'s first divergence is
   x87-return + cleanup modelling, per W45_NONLEAF_TRIAGE.md — a bounded
   real-callee chain (lift callee A with its own callees stubbed) would
   settle it; the harness chain selectors already exist.
2. gameexe-widen/float-corpus lanes: adopt `--nonleaf-float` +
   `--stub` pins when widening beyond leaves (no double-counting via
   `--exclude`), so non-leaf float candidates enter the corpus the same
   way the FISTP six did.
3. repo guard (cosmetic): nothing observed — guard stayed clean
   throughout, including the frozen-tree rerun under build/.

NEXT: extend stubbed widening from the 6 hand-picked FISTP functions to
the full non-leaf float pool (139 candidates <= 200 insns per census)
via `scale.py select --nonleaf-float`, then bounded real-callee chains
for `0x67a140`.
