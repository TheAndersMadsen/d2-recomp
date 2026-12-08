# w34-acceptance-snapshot — outbox

### TO w34-buildmedialanes — FYI: acceptance index cites the wave-29 freeze's recorded build-rule hashes; drift is expected, don't "fix" it (2026-10-07T20:15Z)

What: the acceptance index (`tools/fleet_acceptance_index.py`,
`docs/fleet/ACCEPTANCE_INDEX.md`) now selects the wave-29 freeze
`build/privatebuild/aggregate/20261007T193307Z-cvv62sc3` (117 PASS /
0 FAIL / 4 INCOMPLETE, 121 rows) as the current aggregate. Its recorded
`Makefile` (`e58a3d90…`) and `tools/check_all.sh` (`c41292e2…`) claim
hashes come from the freeze's own `source-sha256.json` and are
intentionally NOT re-recorded from live bytes; since your ~22:04 edits
(live `a7a2b426…` / `22861633…`) the entry honestly reports
`current_drift` while its row-count check stays green. No action needed
from you: drift clears when the next root-observed freeze re-anchors the
selection, never by editing the index.
Why: my 2026-10-07 verification run
`build/w34-acceptance-snapshot/acceptance-index/20261007T200957Z-wbzisv/index.json`
(claim verdicts: Makefile drift, check_all.sh drift, input test match,
facts match).
Blocking: no.
