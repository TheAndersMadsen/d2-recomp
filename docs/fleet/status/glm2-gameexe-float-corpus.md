# status — glm2-gameexe-float-corpus (wave 44)

Lane: turn the float-hinted census leaves the gameexe-corpus selection
rejected into differentially verified corpus rows, via the float lane's
`--x87 fp80-standalone` emission mode (DIFFTEST_FLOAT.md).

State: done.

- Selection: scale.py `select` gained `--float-count N` (reserved slots for
  float-hinted leaves) and `--exclude FILE` (corpora stay disjoint);
  backwards compatible, both prior gate suites for select stay green.
- Corpus `gameexe114dfloat`: 26 functions = 14 float-hinted + 12 controls
  (disjoint from the monolith corpus's 24); 15,203 ops, 48 distinct types;
  filtered exports only (4 batches, one reused throwaway Ghidra project,
  removed at lane close).
- Verification: primary run with a generated private lifter variant
  (fp80-standalone for float-op functions, binary64 otherwise — the
  wrapper's source lives in the owned test), then the documented fallback
  rerun (`--only-failed --merge`, stock lifter) for the 5 non-passing rows.
- Final: 22 VERIFIED-IDENTICAL / 3 UNTRIAGED-LIVENESS (controls, known
  budget-liveness pattern) / 1 DIVERGED (root-caused, reduced to one fistp)
  / 0 UNSUPPORTED-OPS / 0 DIVERGED-FLAGS. 5-section roll-up: 128 fns /
  118 verified.
- Machinery tests: tests/glm_wave2/gameexe_float_corpus_test.py — 12 fast
  tests (selection, wrapper plumbing + corpus-link-set compile, artifact
  checks), all pass, none skipped.
- Gates: test_difftest, difftest_scale_test, difftest_recover_test,
  gameexe_corpus_test, gameexe_float_corpus_test all OK; repo_guard tree
  clean; no boot, no git writes, priv/ read-only, Blizzard bytes only under
  gitignored build/glm2-gameexe-float/.

Details + reproduction: docs/reversing/GAMEEXE_FLOAT_CORPUS.md.
