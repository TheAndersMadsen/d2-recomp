# Fleet wave 81 (2026-10-12, root: GLM-5.3-Flash orchestrator)

Launched by this thread's first tick after the scheduler handover. Two
GLM-5.3-Flash analysis lanes, deliberately read-only with respect to source:
they must not touch any wave-80-owned file (see docs/fleet/FLEET_WAVE80.md).
Workers never git-write; root verifies READY TO COMMIT lists and commits.

| Lane | Model | Task id suffix | Owns | Acceptance |
|---|---|---|---|---|
| **w81-flagpolicy** | GLM-5.3-Flash high | `glm-w81-flagpolicy-r1` | docs/fleet/FLAG_POLICY_DIVERGENCE.md; docs/fleet/status/w81-flagpolicy.md; docs/fleet/outbox/w81-flagpolicy.md; build/w81-flagpolicy/** | Root-cause the single classified DIVERGED corpus row (d2client-widen6, D2Client `0x6fb9d08d`, memory-form FLAG_POLICY gap): exact failing rule, command evidence, blast radius across retained families, fix sketch as a proposal. No source edits. `tools/repo_guard.py tree` clean; canonical corpus test stays 38 OK. |
| **w81-untriaged** | GLM-5.3-Flash high | `glm-w81-untriaged-r1` | docs/fleet/UNTRIAGED_TRIAGE_W81.md; docs/fleet/status/w81-untriaged.md; docs/fleet/outbox/w81-untriaged.md; build/w81-untriaged/** | Bounded triage (≤40 rows, one family cluster) of the 217 UNTRIAGED rows in docs/fleet/CANONICAL_CORPUS_REPORT.md with per-row classification and evidence; real-divergence suspects flagged at top. No source edits, no corpus-report edits. `tools/repo_guard.py tree` clean; canonical corpus test stays 38 OK. |
| **w81-moorpost** | GLM-5.3-Flash high | `glm-w81-moorpost-r1` | docs/fleet/MOOR_RUN2_ANALYSIS.md; docs/fleet/status/w81-moorpost.md; docs/fleet/outbox/w81-moorpost.md; build/w81-moorpost/** | Analyze the timed-out w80-moor run2 (build/w80-moor/run2/, read-only): leg-by-leg progress from paths.txt/sent.jsonl, frame observations, stalled-point conclusion, concrete run3 plan targeting the Cold Plains waypoint. Successor to the silent w80-moor lane; does NOT edit MOOR_ADAPTIVE.md or any w80 files. |

Wave 80 lanes (w80-tcpip, w80-moor, w80-apple) remain children of thread
ffb754f8; monitor via `docs/fleet/status/w80-*.md` and
`docs/fleet/outbox/w80-*.md`. Do not launch duplicates.
