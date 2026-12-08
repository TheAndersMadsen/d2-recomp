# outbox — glm2-flag-policy (wave 44)

FILES:
- tools/recomp/difftest/run.py (owned; record-time flag
  self-consistency: `flag_spec` (capstone -> plain operand data),
  `flag_image_check` (closed conservative ISA-theorem checker ->
  sat/unsat/uncovered), `flag_artifact` (stream-identical traced pair +
  first differing flag image UNSAT on the lifted record, oracle SAT),
  `record-artifact` verdict (RANK 2.5, own VERDICTS column, excluded
  from failure buckets, dt="" — classified, not untriaged),
  `<workdir>/artifact-log.jsonl` writer; also: untriaged-liveness added
  to the VERDICTS display table (pre-existing display gap, additive))
- tests/glm_wave2/flag_policy_test.py (owned, new; 19 fast tests)
- docs/fleet/FLAG_POLICY.md (owned, 78 lines), status file, this outbox
- build/glm2-flag-policy/{rerun.sh,rollup.py,run-pristine.py} + per-round
  workdirs (untracked scratch: base vs flag reruns of all five rounds)
- compare.py NOT touched (read-only per brief); scale.py NOT touched

VERIFY:
- python3 tests/glm_wave2/flag_policy_test.py
  -> Ran 19 tests in 0.002s — OK
- all twelve difftest-adjacent suites (tails):
  test_difftest 23 -> OK; difftest_scale -> OK; difftest_recover -> OK;
  gameexe_corpus -> OK; gameexe_widen -> OK; gameexe_widen2 -> OK
  (skipped=1, pre-existing); compare_fixes -> OK; gameexe_widen3 -> OK;
  gameexe_float_corpus -> OK; fist_recognizer 6 pass 0 fail;
  fisttp_shapes 5 pass 0 fail; callee_stubs -> OK
- controlled corpus rerun (same frozen inputs + wrappers; ONLY run.py
  differs; python3 build/glm2-flag-policy/rollup.py base|flag):
  base:  338 rows: fail=8  pass=309 untriaged-liveness=21
  flag:  338 rows: fail=1  pass=309 record-artifact=4 untriaged-liveness=24
  the 8 fresh DIVERGED rows: widen1 0x4b7180 + widen2 0x674920 + widen3
  0x47f8c0/0x4f7850 -> record-artifact; widen2 0x6082e0/0x512930 +
  widen3 0x607480 -> untriaged-liveness (each with one proven-artifact
  seed); float 0x69d0be stays a real fail (fistp STORE divergence — not
  the flag class). Frozen roll-up context: widen1 0x604fe0 (9th frozen
  DIVERGED, DT-010) already passes today under the fresh fp80 wrapper
  (upstream sw-exact fix) — frozen 9 DIVERGED -> 1.
- artifact log example (build/glm2-flag-policy/widen3/flag-run1/
  artifact-log.jsonl): {"key": "0x0047f8c0", "seed": 0, "producer":
  4716740, "mnemonic": "xor", "why": "lifted flag record after
  0x0047f8c4 (xor) is UNSAT for its own operand images: CF: image
  requires 0, record claims 1; OF: requires 0 claims 1; ZF: requires 1
  claims 0; PF: requires 1 claims 0"}
- python3 tools/repo_guard.py tree
  -> repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)

STATUS: done. Policy verified against a pristine-run.py control on the
same frozen inputs: the flag-image class (7 of the 9 frozen DIVERGED
rows) reclassifies out of DIVERGED with the verified count UNCHANGED
(309) — no comparator weakening; the artifact classification is a
proof (UNSAT for the record's own operand images), not a policy
loosening. Honest correction to the brief: of the 9 frozen rows, 7 are
the flag-record class; 0x604fe0 was a real fp80 bug fixed upstream
(passes now), and float 0x69d0be is a real fistp STORE divergence that
correctly stays DIVERGED.

PROPOSALS:
1. scale.py (difftest-scale/recover lane): add "RECORD-ARTIFACT" to the
   `order` list in cmd_report (exact diff: line ~517, insert
   "RECORD-ARTIFACT" after "UNTRIAGED-LIVENESS") so the summary table
   shows the new category column instead of dropping it.
2. run.py owners after me: `--verdicts` default (FAILING) intentionally
   excludes record-artifact from --only-failed re-tests; a lifter-change
   regression sweep wanting to re-test artifacts can pass
   `--verdicts fail,flags,lift-trap,lift-error,compile-error,
   driver-error,record-artifact` explicitly (documented in
   FLAG_POLICY.md; no code change needed).
3. float lane: 0x0069d0be seed-0 mem [0x0fff0004] expected 0x00 got
   0xff after a fistp @ 0x69d0cf — a real STORE divergence, correctly
   NOT classified; it is the remaining honest DIVERGED row.
4. (carried) priv/manifest.json Game.exe stale sha256 — still open.

NEXT: after the scale.py order fix lands, regenerate widen3_tables.md-
style corpus tables so RECORD-ARTIFACT appears as a column; optionally
extend the covered set (inc/dec, adc/sbb with a CF operand image) the
same way if future corpora surface uncovered producers.
