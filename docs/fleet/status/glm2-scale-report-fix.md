# status — glm2-scale-report-fix (wave 44)

Lane: scale.py cmd_report succession fix (widen4 PROPOSAL 1) — add
"RECORD-ARTIFACT" to the summary `order` list so round-4+ roll-up tables
carry the column instead of silently dropping the category.

State: done, all gates green.

- tools/recomp/difftest/scale.py — "RECORD-ARTIFACT" inserted after
  "UNTRIAGED-LIVENESS" in cmd_report's `order` (~line 517); explicit
  `"record-artifact": "RECORD-ARTIFACT"` in CATEGORY (was riding the
  `.upper()` fallback); module docstring documents the mapping
  (FLAG_POLICY.md cross-ref).
- tests/glm_wave2/scale_report_test.py — new, 4 fast tests: a
  record-artifact row gets its summary column + detail category; column
  order liveness < record-artifact < diverged; absent rows add no
  column (rounds 1–3 tables unchanged); record-artifact + triage facts
  render. Authored fixtures only; scratch under
  build/glm2-scale-report/test/.
- Verified on the real round-4 corpus: the six-module roll-up now shows
  `gameexe114d-widen4 | 86 | 9 | 1 | 0 | 0 | 96` — the 1 RECORD-ARTIFACT
  (0x00666e00, seed 1) widen4 previously had to count out-of-band.
  Total row: 390 / 30 / 1 / 9 / 4 / 434.
- Gates: 12 difftest-adjacent suites + test_difftest.py +
  test_context.py OK; `make poc test runtime` exit 0;
  `tools/repo_guard.py tree` clean.
- docs/fleet/outbox/glm2-scale-report-fix.md — full report.

No boot, no git writes, priv/ read-only, Python stdlib only.
