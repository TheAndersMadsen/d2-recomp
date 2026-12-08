# w41-exit-scope-docs

STATUS: done — core exit docs refreshed after root-verified wave 40 results.
Documentation only; no source/header edits, no completion percentage, no
activation or gameplay claims. Historical wave-35/38 evidence retained
unchanged; outstanding production blockers retained; active wave-41 owners are
marked as in progress and do not count as done. No applicable AGENTS.md was
found in the repository or owned ancestor paths.

READY TO COMMIT (root only):
- docs/fleet/COOPERATIVE_EXIT.md
- docs/fleet/PROCESS_EXIT_BOUNDARY.md
- docs/fleet/status/w41-exit-scope-docs.md
- docs/fleet/outbox/w41-exit-scope-docs.md

Changes:
- COOPERATIVE_EXIT.md: intro scoped to the wave-38 round; new "Wave 40
  verified update" section recording USER32 frozen-d9d363bw (11 normal + 11
  stopped + 11 legacy per compiler, shim legacy all checks, adapter legacy
  2288 checks, DRIFT []), CRT frozen-5bohrnxe (6 normal + 12 stop per
  compiler; 378011 property/ABI cases, 0 lifted comparisons, 34 proposed
  overrides), root bind_thunk race fix + TSan rerun frozen-irunkt35 (exit 0,
  400000 warm reads, no warning), and lifecycle composition run-15y6setn plus
  fresh root rerun run-scpflben (drift []). Blockers 1–4 rewritten to keep
  only the still-outstanding production registration/certificate/worker/app
  gaps; blocker 5 and all wave-38 sections untouched.
- PROCESS_EXIT_BOUNDARY.md: maintenance note; new "Wave 40 status update"
  mapping proposal items 1–3 (bounded opt-in implementation), item 5 (owner
  adapter + fresh run-scpflben), item 4 (still open; wave-41 owner active),
  and the dispatcher cold-cache race fix with retained pre-fix evidence;
  "Supported/Still blocked" updated to production non-opt-in adoption and the
  remaining audits. Probe, proposal and frozen-identity history untouched.

VERIFY (commands actually run by this worker; outputs pasted in the final
report and re-runnable by root):
- `python3 build/w41-exit-scope-docs/check_links.py` — every relative markdown
  link target in the two owned docs resolves; both in-file anchors resolve.
- `python3 tools/repo_guard.py tree` — clean, 0 violations.
- `git status --porcelain docs/fleet/COOPERATIVE_EXIT.md
  docs/fleet/PROCESS_EXIT_BOUNDARY.md docs/fleet/status/w41-exit-scope-docs.md
  docs/fleet/outbox/w41-exit-scope-docs.md` — only these four paths touched by
  this worker; inherited dirty edits elsewhere preserved (465 dirty paths
  pre-existing).

No git writes, installs, nested agents, schedules, shared aggregates, private
game bytes or derived code were used. Evidence cited is read from the actual
w40 reports and frozen run directories listed above.
