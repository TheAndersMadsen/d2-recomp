# outbox — glm2-difftest-recover (wave 44)

FILES:
- tools/ghidra/export_pcode.py (edit right: per-function `jumptables`
  emission, same `{pc, targets[], resolved}` schema as
  export_pcode_jsonl.py; resolved count in the completion print)
- tools/recomp/difftest/compare.py (edit right: `untriaged-liveness`
  outcome + `dead_flag_prefix` witness; RANK entry)
- tools/recomp/difftest/scale.py (edit right: `jumptables`/`calls`
  passthrough in prepare, UNTRIAGED-LIVENESS category + column order,
  note for the liveness rows)
- tests/glm_wave2/difftest_recover_test.py (new, owned)
- docs/reversing/DIFFTEST_SCALE.md (edit right: rewritten for 3 modules,
  78 fns / 312 seeds, recovery + classification sections, reproduction,
  provenance)
- docs/fleet/status/glm2-difftest-recover.md, docs/fleet/outbox/glm2-difftest-recover.md (owned)

VERIFY:
- python3 tools/recomp/difftest/test_difftest.py
  → Ran 23 tests in 1.531s — OK
- python3 tests/glm_wave2/difftest_scale_test.py
  → Ran 6 tests in 0.008s — OK
- python3 tests/glm_wave2/difftest_recover_test.py
  → Ran 12 tests in 0.007s — OK
- corpus (scale.py report, new totals):
  | dsetup | 39 | 1 | 40 |
  | storm | 20 | 0 | 20 |
  | stormcrypto | 18 | 0 | 18 |
  | **total** | **77** | **1** | **78 |
  77 VERIFIED-IDENTICAL / 1 UNTRIAGED-LIVENESS (__chkstk, PF/ZF) /
  0 DIVERGED / 0 UNSUPPORTED-OPS; FUN_0040abd0 pass (16 BRANCHIND sites
  resolved, 70 targets); op-type coverage 100% × 3 modules
- python3 tools/repo_guard.py tree → clean
- make poc test runtime → green (Python-only lane; no C touched)

STATUS: done. All three increments landed and verified end-to-end on the
real binaries (filtered exports only; no whole-binary dumps, no boot, no
git writes, priv/ read-only). The one non-verified row is a classified
comparator-policy case, not a lifter defect; no new lifter emit bug found
in 18 stormcrypto functions (including 913-op and 712-op bodies).

PROPOSALS:
1. run.py (run owners): add "untriaged-liveness" to the VERDICTS table
   (console/report column), record `first`/`triage` for the verdict the
   way lift-trap does (scale.py currently reconstructs the note from the
   seed "why"), and consider whether the exit code should treat
   untriaged-liveness as attention-needed-but-not-failed.
2. known.py (triage owners): a rule mapping verdict
   `untriaged-liveness` to a DT/HL id (currently dt="untriaged" — the
   classification lives in the verdict/category, not the root cause).
3. scale.py prepare currently recomputes meta imports per module; a
   `--meta` passthrough for stormcrypto reused the scale wave's
   storm_meta_raw.json (204/204 slots agree) — a shared-frozen-meta
   convention would avoid re-freezing per lane.
4. export_pcode.py emits `calls[]`? (No — only export_pcode_jsonl.py
   does; scale.py passes it through when present. Harmless, but the two
   exporters' schemas could be unified by whoever owns them next.)

NEXT: the strongest follow-on is widening the corpus along the same
machinery: (a) storm's remaining ~740 non-thunk functions via the same
filtered-export pipeline (the 60-smallest selection leaves most of the
module unverified), and (b) DSETUP's 155 unselected functions — both need
no new tooling, just Ghidra export slots and run time. Second: the two
extended-seed __chkstk fails (CF at the unwitnessed boundary) could get a
witness by comparing post-run final flags on a raised page budget.
