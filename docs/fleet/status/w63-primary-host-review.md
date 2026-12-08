# w63-primary-host-review

Review complete. W62 candidate BLOCKED on W63-B1: lifecycle-first guest stop zero
can be mislabeled as synthesized natural completion. Production files untouched.

READY TO COMMIT (review artifacts only, not candidate acceptance):
- docs/fleet/W63_PRIMARY_HOST_REVIEW.md
- docs/fleet/status/w63-primary-host-review.md
- docs/fleet/outbox/w63-primary-host-review.md

Private evidence: build/w63-primary-host-review/ (not a tracked deliverable).
Unchanged fixture: verify-umpkyqr1, 31 scenarios in each GCC/Clang/sanitizer lane.
Independent fixture: extra-ufor2va0, original 31 plus four probes in each lane;
three pass their contract and one confirms W63-B1, with normal checked cleanup.

Last verification / exact commands root can rerun:
```sh
nice -n 10 timeout 650 python3 build/w63-primary-host-review/verify.py > build/w63-primary-host-review/latest.log 2>&1
nice -n 10 timeout 650 python3 build/w63-primary-host-review/verify_extra.py > build/w63-primary-host-review/extra-latest.log 2>&1
nice -n 10 timeout 30 python3 build/w63-primary-host-review/audit.py > build/w63-primary-host-review/audit.log
nice -n 10 timeout 30 python3 tools/repo_guard.py tree > build/w63-primary-host-review/repo-guard.log 2>&1
```
Actual key output:
```text
SCENARIOS={"clang": 31, "gcc": 31, "san": 31}
SCENARIOS={"clang": 35, "gcc": 35, "san": 35}
ORIGIN explicit=0 synthesized_stop=1 expected=0
CONFIRMED W63-B1: lifecycle-first stop mislabeled synthesized natural completion
FROZEN_INPUT_HASHES=OK OUTPUT_HASHES=OK LIVE_DRIFT=[]
REVIEW_DOCUMENT_DRIFT=[]
PASS W63 evidence integrity; W63-B1 remains a confirmed acceptance blocker
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```
The independent verifier intentionally confirms the defect; exit 0 is evidence
integrity, not acceptance. Full hashes, limits and proposals are in the review.
No aggregates, boots, nested agents, schedules or production writes. Next: W62
owner repairs attribution and adds the deterministic regression; review new hashes.
