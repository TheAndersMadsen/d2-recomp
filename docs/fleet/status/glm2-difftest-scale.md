# status — glm2-difftest-scale (wave 44)

2026-10-08. Differential-corpus scale-up lane (static-recomp track; no boot).

## Delivered

- `tools/recomp/difftest/scale.py` (new, in the difftest/ tree I hold edit
  rights over): module-agnostic corpus preparation (PE freeze, raw P-code
  JSON → JSONL, `imports[].iat` recomputed from the PE import directory,
  census + provenance) and verdict aggregation (report.json → corpus
  categories: VERIFIED-IDENTICAL / VERIFIED-PREFIX / DIVERGED /
  DIVERGED-FLAGS / UNSUPPORTED-OPS, per-module totals, triage notes,
  trapped op names).
- Corpus: **60 functions / 240 seeds over two real modules**, all four
  seed-verdict classes exercised. Totals: 58 VERIFIED-IDENTICAL (96.7%),
  1 DIVERGED (1.7%), 1 UNSUPPORTED-OPS (1.7%).
  - dsetup (DSETUP.dll): 40 functions = all 22 strictly-leaf bodies the
    module has + 18 smallest/targeted non-leaf; 38 pass.
  - storm (Storm.dll 1.14b PC-100x): 20 functions (15 leaf + 5 non-leaf)
    from a filtered 60-entry P-code export; 20 pass, 100% oracle
    instruction coverage on every function.
  - Op-type coverage 40/40 (dsetup) and 17/17 (storm) = 100% both
    modules; prior published baseline was 5 DSETUP leaf functions at
    97.6%.
- Diagnoses (mission item 4), details in DIFFTEST_SCALE.md:
  - `__chkstk` 0x00407e50 DIVERGED — **reference policy, not the
    lifter**: lifted code elides architecturally-dead intermediate
    SF/ZF/PF writes (LIFTER.md §11 liveness); final states pass on every
    completed seed (2/2 of a 12-seed rerun); only budget-bound seeds
    judged on the traced prefix diverge. Same family as the recorded
    wave-13 `0x688ec1` comparator-policy note. Reported, not fixed;
    known.py rule + prefix-masking policy proposed.
  - `FUN_0040abd0` UNSUPPORTED-OPS (`BRANCHIND` without table) —
    filtered-export limitation: `export_pcode.py` emits no
    `jumptables[]`; lifter dispatches unresolved indirect flow loudly by
    design. Export-side fix proposed.
- `tests/glm_wave2/difftest_scale_test.py`: 6 stdlib unittest methods on
  authored synthetic fixtures (JSONL conversion, meta IAT recompute vs an
  independently laid-out synthetic PE32, census leaf rule, category
  aggregation, multi-module merge, malformed-slot rejection). Fast
  (<0.1 s); the full corpus stays an opt-in command.
- `docs/reversing/DIFFTEST_SCALE.md`: corpus table, totals, methodology,
  exact reproduction commands, provenance hashes, limitations.

## Verification (real output)

- `python3 tools/recomp/difftest/test_difftest.py` → `Ran 23 tests ... OK`
- `python3 tests/glm_wave2/difftest_scale_test.py` → `Ran 6 tests ... OK`
- corpus totals (scale.py report): dsetup 38/1/1 of 40; storm 20/0/0 of
  20; total 58 VI / 1 DIVERGED / 1 UNSUPPORTED-OPS / 60.
- `python3 tools/repo_guard.py tree` → clean (Blizzard-derived bytes only
  under build/).

## Constraints honoured

No git writes; no boot; priv/ read-only (Storm.dll copied to build/ for
freezing); P-code JSON/JSONL only under build/; unique per-run workdirs
under build/glm2-difftest-scale/; Python stdlib only in new code;
`test_difftest.py` green after scale.py landed.
