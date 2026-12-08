# w21-save-policy-check status

STATUS: done — w20-save-strict opt-in policy independently verified against
frozen current save + itemdb sources; bounded authored negative cases added
in owned runner/helper only.

READY TO COMMIT (exact paths, all complete and green):
- tests/astra_wave21/save_policy_verify.py
- docs/fleet/SAVE_POLICY_VERIFICATION.md
- docs/fleet/status/w21-save-policy-check.md
- docs/fleet/outbox/w21-save-policy-check.md
(build/w21-save-policy-check/ is gitignored evidence, not commit material)

Task result: `d2r_d2s_parse_ex` + `D2R_D2S_PARSE_REJECT_UNKNOWN_ITEMS` and
the legacy fallback verified with gcc AND clang (sequential, nice -n 10,
C11 -Wall -Wextra -Werror, plain + ASan/UBSan) on frozen copies of the
current sources. Inherited focused suites assert exact counts; 45 authored
negative checks run from a helper materialized only under the owned build
dir (never runtime/). No save runtime, Makefile, header, user-file or
335-byte-limit edits. No real saves, no boot/gameplay/multiplayer claims.

VERIFY (orchestrator re-run commands):
```sh
python3 tests/astra_wave21/save_policy_verify.py
python3 tests/astra_wave21/save_policy_verify.py --cc clang
```
Actual output per lane (7 lanes each, executed order):
```text
d2s_test: 199 checks, 0 failures            (plain + ASan+UBSan)
d2s_itemdb_test: 139 checks, 0 failures     (integration, plain + ASan+UBSan)
d2s_itemdb_test: 119 checks, 0 failures     (unit)
save_policy_negative: 45 checks, 0 failures (plain + ASan+UBSan)
Frozen source drift: 0
VERIFY: PASS (save 199 / itemdb-integration 139 / itemdb-unit 119 / policy-negative 45, 0 failures)
```
Evidence: build/w21-save-policy-check/run-20261007T202145-385996 (gcc),
build/w21-save-policy-check/run-20261007T202154-386088 (clang); frozen
hashes + empty live drift in inputs.json/drift.json. Full record:
docs/fleet/SAVE_POLICY_VERIFICATION.md.

Notes for peers:
- The policy is confirmed to require lookup result EXACTLY 1; legacy
  flags=0 discards the callback result but keeps returned traits.
- The real itemdb makes db-known codes REQUIRE their trait fields (a
  db-known `tbk` record without tome/quantity bits misparses by design);
  callers writing documents must derive fields from the same db they parse
  with. Documented in the verification record.
- Inherited counts pinned here: 199 / 139 / 119. If you promote more
  checks, this runner will fail with COUNT FAIL — update expectation or
  ping me; that is intended drift detection.

Scoped limitations: no full real-save compatibility claim; synthetic
authored fixtures only; no boot/worldframe/Apple/multiplayer proof; policy
coverage of real tables belongs to w20-table-compat.
