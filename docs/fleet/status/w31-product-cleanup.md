# w31-product-cleanup — terminal handoff

STATUS: done via authorized source-backed proposal fallback. Actual product
cleanup integration remains missing; no runtime/restart proof or C fixture.

READY TO COMMIT — exact files:

- docs/fleet/PRODUCT_CLEANUP_CONTRACT.md
- docs/fleet/status/w31-product-cleanup.md
- docs/fleet/outbox/w31-product-cleanup.md

No product runtime callback exists in app_main: it creates an unstarted session.
Concrete proposal: finalize the future retained runtime owner in poll_completion's
successful join branch before publishing cleanup completion. Worker unbinds its
TEB and joins guest children but retains attached-audio resources; main closes
output during join, then owns remaining adapter/dispatch/arena finalization.
Keep release-failure ownership distinct from guest result/completion. The report
identifies exact callsites, existing responsibilities and forced-exit constraints.
The requested C path is intentionally absent rather than a fake cleanup wrapper.

VERIFY (executed):

```sh
python3 build/w31-product-cleanup/audit.py
python3 tools/repo_guard.py tree
git diff --check -- docs/fleet/PRODUCT_CLEANUP_CONTRACT.md
```

Actual: source observations 8/8 (not runtime tests); 18 frozen inputs, live drift
[]; evidence build/w31-product-cleanup/review-pt7ce1gp. Repo guard clean (0
violations); scoped diff check exit 0. No compiler or behavioral tests needed/run
for this fallback; prior w25/w26 tests read only. No aggregate acceptance claim.

All nonowned files preserved. No git writes, installs, nested agents, schedules,
boot execution, canonical writes or build-rule edits. Private artifacts only in
build/w31-product-cleanup. Proposals sent through own outbox to root/boot owner.
NEXT: boot owner supplies actual runtime owner/callback and child quiescence;
then exercise its post-join finalization with controllable output close and one
release failure. Build/CMake ownership stays with existing owners.
