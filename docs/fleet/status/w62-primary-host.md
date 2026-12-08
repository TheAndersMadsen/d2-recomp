# w62-primary-host — READY TO COMMIT

Task: implement W61 portable six-function primary owner using unchanged dependencies.
Status: done for closed authored media-free ordinary-return scope. No native gameplay.
Root alone commits; no git writes or existing production dependency changes.

Exact complete file list:
- platform/host/game_primary_host.c
- platform/host/game_primary_host.h
- tests/astra_wave62/primary_host_test.c
- tests/astra_wave62/primary_host_recipe.py
- docs/fleet/W62_PRIMARY_HOST.md
- docs/fleet/status/w62-primary-host.md
- docs/fleet/outbox/w62-primary-host.md

Re-run from repository root:
```sh
nice -n 10 timeout 650 python3 tests/astra_wave62/primary_host_recipe.py
nice -n 10 timeout 30 python3 tools/repo_guard.py tree
```
Each compiler lane: `PASS 31 production host scenarios; actual joins, retained retries, exactly-once release`.
Final recipe: `FROZEN_INPUT_HASHES=OK`, `LIVE_DRIFT=[]`.
Guard: `repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`.

Frozen evidence: build/w62-primary-host/verify-btzbnl4d/.
Audit command: `nice -n 10 timeout 30 python3 build/w62-primary-host/audit.py`.
Audit: SCENARIOS={"clang": 31, "gcc": 31, "san": 31}; frozen/generated/output hashes OK;
LIVE_DRIFT=[]; PASS W62 evidence integrity.
INPUTS_SHA256=c85184cae0ae4cf8500d340bf902daa41f9c7432d3b9a935b4e089add86c29aa.

Report documents caller ownership/exclusion limitations, why a real ExitProcess
import is required by current runtime validation, and unmodified Apple/child/media
blockers. Next: independent review; root/build owner decides opt-in registration.
