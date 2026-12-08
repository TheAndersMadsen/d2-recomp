# W61 primary host integration research — DONE

2026-10-08. Owned source review and executable next brief complete. No production
edits/activation, git writes, nested agents, schedules, exports, boots, archive
builds or aggregate builds. Serial nice10 bounded source verification only.

Smallest next assignment: opt-in `game_primary_host.c/.h` owner plus authored
focused tests; existing primary/runtime/composition remain dependencies. First
closure has no children/media/native waits. Do not enable Apple startup. Exact
function responsibilities, exclusive arena movement, result snapshots, actual
joins, stop/wake/completion and failure paths are in the report.

Primary terminal repair at 1bca787 matches W60. Earlier child allocation and
media retirement can still block the resource stage. Apple resources owns its
arena and needs explicit ownership movement; real-game reachable cooperative
closure, service wake, capture, pause/save and product control remain blockers.

READY TO COMMIT (documentation only):

- `docs/fleet/W61_PRIMARY_HOST_INTEGRATION.md`
- `docs/fleet/status/w61-primary-host-integration.md`
- `docs/fleet/outbox/w61-primary-host-integration.md`

Private evidence: `build/w61-primary-host-integration/`, including authored
`audit.py`, `verify_report.py`, logs and `review-9ve3m39t/source` (37 selected
inputs), inputs.json and audit.json. Keep private; no build artifacts to commit.

Verification commands, from repository root:

```sh
nice -n 10 timeout 30 python3 build/w61-primary-host-integration/audit.py
nice -n 10 timeout 30 python3 build/w61-primary-host-integration/verify_report.py
nice -n 10 timeout 30 python3 tools/repo_guard.py tree
```

Actual results, all exit 0:

```text
RUN=build/w61-primary-host-integration/review-9ve3m39t
INPUTS_SHA256=5fc1ecf6ffbc90034209a81a83fec48df5bb0a674d6e117fafff910f02937469
AUDIT_SHA256=4f57b2b1cdd3609314c0840f816003c92caa2d07bb8d3f4172a1bb9c400b291a
PASS source observations: 14/14; frozen inputs: 37
LIVE_DRIFT=[]
PASS report sections; frozen hashes 37/37; manifest/audit hashes; LIVE_DRIFT=[]
REPORT_SHA256=94dd3bf93be24101bb77969510252d6da959e9aa588b6e39bcda18536a8cbbdc
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

The audit's complete log also prints six source hashes reproduced in the report.
Its rerun creates a fresh unique snapshot. Source anchors are not a C parser or
runtime verification. W60 runtime evidence was read, not rerun. Root retains
aggregate/build registration and production acceptance duties.
