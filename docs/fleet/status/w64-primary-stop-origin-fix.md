# w64-primary-stop-origin-fix

READY TO COMMIT — implementation complete; independent review pending.
Candidate uncommitted. W63-B1 repaired by latching earlier lifecycle publication.

Exact owned file list:

- platform/host/game_primary_host.c
- platform/host/game_primary_host.h
- tests/astra_wave62/primary_host_test.c
- tests/astra_wave62/primary_host_recipe.py
- docs/fleet/W64_PRIMARY_STOP_ORIGIN_FIX.md
- docs/fleet/status/w64-primary-stop-origin-fix.md
- docs/fleet/outbox/w64-primary-stop-origin-fix.md

Verification commands:

```sh
nice -n 10 timeout 650 python3 tests/astra_wave62/primary_host_recipe.py > build/w64-primary-stop-origin-fix/latest.log 2>&1
nice -n 10 timeout 30 python3 build/w64-primary-stop-origin-fix/audit.py > build/w64-primary-stop-origin-fix/audit.log
nice -n 10 timeout 220 python3 build/w64-primary-stop-origin-fix/negative.py > build/w64-primary-stop-origin-fix/negative.log 2>&1
nice -n 10 timeout 30 python3 tools/repo_guard.py tree > build/w64-primary-stop-origin-fix/repo-guard.log 2>&1
```

RUN=build/w64-primary-stop-origin-fix/verify-334qfw2j
INPUTS_SHA256=40dcfc27af902f3adcf7eb9c92d74d20166479b72f5c61dfbceac93d355645b0
OUTPUTS_SHA256=9fd124e980edc315360c9ecb3562fe6c4b00b41cf31ea68e6539c5a14f7a63d3
SCENARIOS={"gcc":34,"clang":34,"san":34}
FROZEN_INPUT_HASHES=OK GENERATED_HASHES=OK OUTPUT_HASHES=OK
LIVE_DRIFT=[]

Negative control fails old host as expected. Full report: ../W64_PRIMARY_STOP_ORIGIN_FIX.md.

```text
adc1084c6eafd33da1ea30c7ac6704d2abfc6e4133e6c96667826955e51fc713  platform/host/game_primary_host.c
0f4fe92cb102a15b600d5f1121885d4a92cd1a8f95e0a26bb4289a14e02f0048  platform/host/game_primary_host.h
ae6af12af74af2ea4f87ecbdc3f840d9ff0c66b4cf424890781a9b927fe80c2f  tests/astra_wave62/primary_host_test.c
9c4d15f2ce19429b2781d168e06a5f387bc79c4a9c9a04d6789d02860d109931  tests/astra_wave62/primary_host_recipe.py
```
