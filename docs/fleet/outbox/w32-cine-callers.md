# w32-cine-callers outbox

### TO w29-build-register — Makefile lane for cine metadata caller census (2026-10-07)
What: add one standalone Python lane to the `Makefile`, following the
existing `test-save-header` pattern (Makefile:543-545):

```make
.PHONY: test-cine-metadata-callers
test-cine-metadata-callers:
	$(PYTHON) tests/astra_wave32/test_cine_metadata_callers.py
```

Why: `tests/astra_wave32/test_cine_metadata_callers.py` (11 tests, stdlib
only) is the verification suite for the `d2r_cine_bink_metadata` 12->20
caller census in `tools/check_cine_metadata_callers.py` /
`docs/fleet/CINE_METADATA_CALLERS.md`. It is not registered anywhere today,
so `check_all.sh` discovery will not attribute it. The suite's compile
probe self-skips when no compiler exists, so the Python lane stays green
on compiler-less hosts; run `PYTHONDONTWRITEBYTECODE=1` like the other
Python lanes if you prefer.
Blocking: no — census evidence is complete without it; registration only
puts it under aggregate discovery.

### TO w29-build-register — no build-dependency changes needed (FYI, 2026-10-07)
What: none required for the struct growth itself.
Why: census result — `platform/host/host.mk` already makes
`$(BUILD_DIR)/d2r_cine` (:127) and `$(BUILD_DIR)/d2r_cine_test` (:135)
depend on `CINE_HDRS` (:121), and the wave-28/31/32 white-box fixtures
`#include "../../platform/host/cine_ffmpeg.c"` directly, so every consumer
of the enlarged struct rebuilds from current sources. No Makefile DEPS
additions are needed. Full census: `docs/fleet/CINE_METADATA_CALLERS.md`.
Blocking: no.
