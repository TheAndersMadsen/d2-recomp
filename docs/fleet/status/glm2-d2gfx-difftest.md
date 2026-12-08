# status — glm2-d2gfx-difftest (wave-44 bench)

Lane: point the module-agnostic difftest harness at D2gfx.dll (the
graphics module — cel rendering, palette, drawing primitives; directly
adjacent to the landed render vertical). FOURTEENTH module family,
12th PE in the corpus.

- Provenance FIRST: sandbox D2gfx.dll is a reflink of
  priv/game/1.14b/PC-100x/D2gfx.dll, sha256
  `e0368aa137784da3897b000605bbbcc059b324ece0c39d1157349ead20e3b7e5`
  (81,974 B, sandbox == priv). A 1.14d install ships no D2gfx.dll of its
  own: no MANIFEST row and zero patch.lst targets in BOTH 1.14d patch
  installers (tools/intake.py scan: classic 1153 + LoD 215 lines, 0
  bad) — the base-install 1.14b PC-100x bytes are what a 1.14d install
  runs (carryover finding re-proven).
- Selection frozen pre-run (select_d2gfx.py, the d2win-w1 recipe + the
  no-float extension): 71 unique bodies — ord_leaf ALL 24 census-leaf
  ordinals, ord_call 15 banded non-leaf, small 12 + medium 12 leaves,
  nonleaf 8. 83 export slots ALL code-bearing (zero named, zero empty),
  82 unique VAs (1 alias); ordinals 10030/10033 census-missing
  (excluded), 1 float-hinted + 9 computed-jump ordinals excluded.
- Prepared 71 / 16,025 ops / 38 distinct ops; 3 BRANCHIND resolved;
  92 imports.
- RESULT (run1, seeds 4, prefix 20001): **68 VERIFIED-IDENTICAL (95.8%)
  / 2 UNTRIAGED-LIVENESS (named) / 1 RECORD-ARTIFACT (named) /
  0 DIVERGED / 0 UNSUPPORTED-OPS.** Ordinal surface 39/39 verified
  (24/24 leaf + 15/15 call). Mean pass coverage 74.9%, 28 rows at 100%,
  op coverage 38/38, 58/71 run a seed to function end. Non-pass rows:
  0x6faa2570 (nonleaf; all 4 seeds record-artifact, `sub` producer at
  its OWN entry), _memset 0x6faaac30 (small; prefix dead-flag class,
  all 4 seeds), 0x6faa1720 (medium; seeds 0/1, 20,001-insn prefix).
- Probe (24 seed-pairs, seeds 8 / prefix 40001): zero fail/flags/
  lift-trap anywhere; 0x6faa2570 resolves all 8 seeds into the prefix
  class (record -> untriaged placement drift, the d2cmp/d2gdi
  precedent); 0x6faa1720's new seed 5 lands a record naming `xor` @
  0x6faa1736.
- Rerun stable x2: d2f1-run2 + d2f1-run3 == run1 on all 71 verdicts AND
  per-seed outcomes (suite-asserted).
- Delta vs the combined corpus: canonical 2678 + fog-w1 96 +
  d2client-widen2 64 = 2838 before -> **2909 after** (2775 V / 47 VD /
  54 UL / 29 RA / 2 classified D / 2 INC / 0 UO). D2gfx corpus 0 -> 71.
- Harness untouched: run.py `20180a04…`, compare.py `bc4146d6…`,
  scale.py `3096995e…`, pcodelift.py `fc227259…`, export_pcode.py
  `a30aa813…` — the frozen wave-44 state throughout.
- Gates: tests/glm_wave2/d2gfx_difftest_test.py 19/19 OK;
  `make poc test runtime` exit 0; `python3 tools/repo_guard.py tree`
  clean.

Files: tests/glm_wave2/d2gfx_difftest_test.py,
docs/fleet/D2GFX_MODULE_DIFFTEST.md (70 lines), this status,
docs/fleet/outbox/glm2-d2gfx-difftest.md. Scratch (untracked,
regenerable): build/glm2-d2gfx-difftest/** — no game bytes tracked.
