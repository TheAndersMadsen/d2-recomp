# w47-dcc16-provenance

Task: repair DCC16 fail-closed provenance and verification-budget handling.
STATUS: implementation done; coverage PARTIAL, 3 AGREE / 480 frames,
0 seeds, 0 disagreements, 14,402 pending of 14,405. No visual/gameplay claim.

READY TO COMMIT:
- tools/dcc16_verify.py
- tests/glm_wave46/dcc16_verify_test.py
- docs/fleet/W46_DCC16.md
- docs/fleet/W47_DCC16_PROVENANCE.md
- docs/fleet/status/w47-dcc16-provenance.md
- docs/fleet/outbox/w47-dcc16-provenance.md

Last verified:
- `PYTHONDONTWRITEBYTECODE=1 timeout 120s nice -n 10 python3 tests/glm_wave46/dcc16_verify_test.py -v`
  -> Ran 12 tests in 8.470s; OK. Output: build/w47-dcc16-provenance/tests-final.log.
- `PYTHONDONTWRITEBYTECODE=1 timeout 120s nice -n 10 python3 tools/dcc16_verify.py --out build/w47-dcc16-provenance/legacy-probe-U5WtGd7v --seed build/w46-dcc16_sweep/state.json --probe 0 --limit 3 --workers 2 --budget-s 60`
  -> exit 2, PARTIAL; 3 AGREE / 480 frames, 0 seeds, 14,402 pending;
  verify wall 3.66s, plan 0.61s. Re-run only with a NEW output directory.
- `PYTHONDONTWRITEBYTECODE=1 python3 tools/repo_guard.py tree`
  -> repo_guard: clean — no Blizzard binaries/assets tracked (0 violations).
- Compared original W46 seed bytes against preserved history: exact match.
  Probe manifest matches current sources (21 files), combined
  3d739218e99665acafbe8a0ec29ec11f385d994066b0900204b2083d025e96b2.

Root rerun: bounded 12-test command and repo_guard above. No aggregate builds,
boot, full sweep, git writes, installs or nested agents were performed.

All prior state schemas are historical only, including W46 promoted fullhash
rows. Matching schema-2 envelopes + fullhash + structural/census checks can
resume. Input seed/local JSON is preserved before overwrite, and explicit
rejection reasons are reported. Worker process groups are killed at deadline;
remaining files stay pending. The old W46 exhaustive current-source claim has
been withdrawn in the owned note; root owns reconciliation of other milestones.

NEXT: after authorization, resume a bounded slice from the preserved schema-2
probe state if its manifest still matches. Exact pending paths are in its report.
