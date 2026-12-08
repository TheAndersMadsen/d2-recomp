# outbox — glm2-d2launch-difftest (wave 44, bench; RELAUNCH r2)

FILES:
- tests/glm_wave2/d2launch_difftest_test.py (owned; landed by the first
  attempt via root's late flush `00abf7f` — 19 fast tests, verified
  unchanged and passing this relaunch: selection recipe on synthetic
  fixtures, real export-directory facts, 1.14d provenance incl. live
  patch.lst rescan, corpus artifacts SKIP-not-fail, the placement row's
  witness chain, zero-unexplained-DIVERGED invariant, rerun stability x2)
- docs/fleet/D2LAUNCH_MODULE_DIFFTEST.md (owned; same late flush —
  verified complete and consistent with the artifacts; no edits needed)
- docs/fleet/status/glm2-d2launch-difftest.md (owned, NEW this relaunch)
- this outbox (owned, NEW this relaunch)
- untracked evidence under build/glm2-d2launch-difftest/ (gitignored):
  sandbox reflink D2Launch.dll (sha256 `292ed20df036d6bb…` == priv,
  176,185 B), provenance.json (frozen pre-run incl. the 1.14d patch.lst
  scan), d2launch_census.json + census_export.log, select_d2launch.py +
  strata/all_entries.txt + selection.json, d2l1_pcode.json, prepared
  d2launch/, d2l1-run{1,2,3}/ (frozen recipe runs) + run logs,
  probe-fail-20002/ + probe-fail-40001/ + probe-seeds8/ (witness
  probes) + probe logs, d2l1_tables.md (scale.py report roll-up), and
  d2l1-run4-r2/ (THIS relaunch's fresh independent rerun)
- NO shared files touched: scale.py/run.py/compare.py/pcodelift.py/
  export_pcode.py/intake.py all read-only (harness regression stays
  green inside `make poc test`)

VERIFY:
- python3 tests/glm_wave2/d2launch_difftest_test.py
  -> Ran 19 tests in 0.159s — OK, **0 skipped** (sandbox sha + export
  facts + provenance + all run/probe artifacts re-checked live)
- fresh rerun (this relaunch, exact frozen recipe):
  `run.py --funcs all --seeds 4 --jobs 3 --cache-dir "" --prefix 20001`
  -> d2l1-run4-r2: 41/41 verdicts AND per-seed outcomes == run1;
  input sha256 identical (pcode `2d2ce1dd…`, pe `292ed20d…`, meta
  `dfde30d1…`); wall 5.8 s. Prior reruns d2l1-run2/-run3 == run1 too
  (suite `test_rerun_stable_x2`), so the corpus is stable across THREE
  prior runs + this fresh one
- corpus verdict table (run1, scale.py report in d2l1_tables.md):
  | d2launch | 36 V | 4 UL | 1 D(raw `fail`) | 41 |
  VERIFIED-IDENTICAL 36 (87.8%) / UNTRIAGED-LIVENESS 4 (named) / FAIL 1
  (budget-edge placement artifact, witnessed) / unexplained DIVERGED 0 /
  UNSUPPORTED-OPS 0; mean pass coverage 60.7% (9 rows 100%); op coverage
  37/37; 30/41 run a seed to function end; prefix 20001, seeds 0-3,
  jobs 3, cache off
- the placement row witness chain (suite-pinned, both probes live):
  `0x6fa858d0` seed 3 `dec → SF` @ `0x6fa858e3` — raw `fail` ONLY at
  prefix 20001 (comparator's "interval opens at the last index"
  conservative rule); prefix 20002 AND 40001 both classify the row
  untriaged-liveness (the astra 20,000/20,001 boundary class). Doubled
  budget probe-seeds8: 5 rows × 8 seeds × prefix 40001 = 40 pairs, ZERO
  fail/flags/lift-trap; the placement row's fresh seeds 4-7 pass
- the 4 UL rows (named, budget-edge dead-flag class): `_strncpy
  0x6fa85630`, `_memset 0x6fa89320` (static-CRT pair, budget-edge five
  modules wide), `0x6fa73380`, `0x6fa85600` (the latter two carry
  FLAG_POLICY record-artifact seeds: `cmp` @ `0x6fa733d4` UNSAT for its
  own CF/PF images; `cmp` @ `0x6fa85601` UNSAT SF — streams identical)
- delta: canonical 2838 (refresh-3) + d2glide-w1 41 + d2launch-w1 41 =
  **2920** (+36 V / +5 UL / +0 D); six-family union with the concurrent
  d2sound/d2gfx/d2ddraw/bnclient families reconciles at **3185** for the
  next canonical refresh (distinct PEs, disjoint by construction)
- 1.14d provenance: priv/game/1.14d MANIFEST lists no D2Launch.dll;
  patch.lst scan (tools/intake.py parser, re-run live by the suite):
  D2Patch_114d.exe 1153 lines + LODPatch_114d.exe 215 lines, 0 bad, 0
  d2launch targets — the sandbox's 1.14b D2Launch.dll IS the
  D2Launch.dll a 1.14d install runs
- make poc test runtime -> exit 0
- python3 tools/repo_guard.py tree -> clean (sandbox bytes gitignored)
- finalize pass (third instance): all of the above re-executed green —
  suite 19/19 OK 0 skips; sandbox/priv sha256 re-hashed equal; run4-r2
  == run1 (verdicts + per-seed outcomes + input_sha256) re-compared;
  gate re-run exit 0; guard clean. Nothing taken on trust from the
  prior instance's write-out.

STATUS: done. Evidence bar met with honest numbers: 41 new D2Launch rows
(≥40 required) — the entire export surface of the corpus's 17th distinct
PE; verdict table above; delta 2879 → 2920 (six-family union 3185);
rerun stable ×2 prior + 1 fresh this relaunch; ZERO unexplained DIVERGED
(the one raw `fail` is the witnessed placement artifact, classified at
larger budgets, raw verdict kept pinned). RELAUNCH accounting: the first
attempt died to a GLM rate limit post-run pre-report; its doc + test
landed via root's late flush (`00abf7f`); this relaunch verified every
claim against the on-disk evidence (0 skips), added an independent
rerun, and landed the two missing deliverables. Nothing was re-run for
convenience — nothing needed re-running.

PROPOSALS:
1. deadflag-comparator-rule (bench #29, in flight): the placement row's
   raw `fail` is exactly the "dead-flag interval opens at the budget
   cut" class it targets — when it lands, `0x6fa858d0` seed 3 upgrades
   to VERIFIED/UL under the new rule and this lane's +5 UL fold becomes
   +4 UL +1 V. The tracked suite already pins both classifications so
   the upgrade is a one-line constant change there.
2. canonical-corpus refresh owners: fold the six-family union (2838 +
   41 d2glide + 41 d2launch + 86 d2sound + 71 d2gfx + 54 d2ddraw + 54
   bnclient = 3185) at the next refresh; this lane's delta table is
   ready to reconcile against.
3. lifter owners (pcodelift.py, carried): the FLAG_POLICY record-
   artifact seeds on `0x6fa73380`/`0x6fa85600` join the same stale
   flag-record class already reported by FLAG_POLICY/astra-float-reduce;
   a lifter-side fix would close both rows corpus-wide. No comparator
   change made by this lane.

NEXT: strongest follow-on is `d2launch-widen1` — the census holds 344
functions (111 thunks excluded by rule, 40 non-thunk leaves, 3
float-hinted, 1 computed-jump, 8 over-bound) and w1 sampled only 41
bodies; the select_d2launch.py recipe + frozen meta reuse needs zero new
machinery (raise nonleaf/medium counts, chain --exclude over w1). The
launcher's process-management core presumably lives in the unsampled
non-leaf mass — a good hunting ground for the boot lane's launcher-stage
questions.
