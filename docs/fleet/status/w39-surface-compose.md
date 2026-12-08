# w39-surface-compose

STATUS: implementation and focused frozen verification done; acceptance partial
pending owner registration of the new test in the strict metadata caller census.
No production activation. READY TO COMMIT after that coordination prerequisite;
root alone commits. Existing provider/owner sources and inherited files unchanged.

FILES:
- platform/host/cine_surface_provider_bridge.c
- platform/host/cine_surface_provider_bridge.h
- tests/astra_wave39/cine_surface_provider_bridge_test.c
- docs/fleet/CINE_SURFACE_PROVIDER_BRIDGE.md
- docs/fleet/status/w39-surface-compose.md
- docs/fleet/outbox/w39-surface-compose.md

VERIFY (actual executed commands):
```sh
ulimit -c 0
python3 build/w39-surface-compose/verify.py
```
Final output directory: `build/w39-surface-compose/verify-ko5xt0sk`.
Actual output (absolute directory prefix abbreviated here):
```text
frozen: build/w39-surface-compose/verify-ko5xt0sk
gcc authored composition: PASS frames=2 IAT/provider/decoder-bridge/owner pixels and guards
composition: PASS unlocked/stale/context/address/pitch/reallocation/callback-failure/pin-release/teardown
gcc real composition: PASS frames=184 IAT/provider/FFmpeg/owner pixels and guards
composition: PASS unlocked/stale/context/address/pitch/reallocation/callback-failure/pin-release/teardown
clang authored composition: PASS frames=2 IAT/provider/decoder-bridge/owner pixels and guards
composition: PASS unlocked/stale/context/address/pitch/reallocation/callback-failure/pin-release/teardown
clang real composition: PASS frames=184 IAT/provider/FFmpeg/owner pixels and guards
composition: PASS unlocked/stale/context/address/pitch/reallocation/callback-failure/pin-release/teardown
san authored composition: PASS frames=2 IAT/provider/decoder-bridge/owner pixels and guards
composition: PASS unlocked/stale/context/address/pitch/reallocation/callback-failure/pin-release/teardown
san real composition: PASS frames=184 IAT/provider/FFmpeg/owner pixels and guards
composition: PASS unlocked/stale/context/address/pitch/reallocation/callback-failure/pin-release/teardown
input drift: []
```

The frozen directory contains `src/`, `manifest.json`, `commands.json`, compiler
logs and per-lane execution logs; `results.log` concatenates the latter with lane
labels. C11 -Wall -Wextra -Werror; sequential nice-10 GCC/Clang and Clang
ASan+UBSan with leak detection, authored2 and real184. The earlier
`verify-yyrnol_n` passed but was superseded to hold the external gate explicitly
around binding creation/open/destruction. Final closure drift checked empty.
Portable source/freezing/compiler commands are in CINE_SURFACE_PROVIDER_BRIDGE.md.

Re-run the exact retained executables without changing the frozen closure:
```sh
for cc in gcc clang san; do
  for lane in authored real; do
    ASAN_OPTIONS=detect_leaks=1 timeout 60s nice -n 10 \
      "build/w39-surface-compose/verify-ko5xt0sk/$lane-$cc" \
      "build/w39-surface-compose/verify-ko5xt0sk/$lane"
  done
done
```
For rebuild review use the documented fresh snapshot recipe, or the exact compiler
argument lists in `commands.json` with new output names. Do not overwrite seals.

Additional commands actually run:
```sh
python3 tools/check_cine_metadata_callers.py --quiet
python3 tools/repo_guard.py tree
```
Output:
```text
warn  platform/host/cine_decoder_bridge.c:41: positional {0} placeholder: mode becomes 0 (a known mode), not the contract unknown UINT32_MAX; must be overwritten by d2r_cine_get_bink_metadata before any field is read
warn  tests/astra_wave31/cine_decoder_bridge_test.c:41: positional {0} placeholder: mode becomes 0 (a known mode), not the contract unknown UINT32_MAX; must be overwritten by d2r_cine_get_bink_metadata before any field is read
error tests/astra_wave39/cine_surface_provider_bridge_test.c:31: unregistered d2r_cine_bink_metadata reference: add to CENSUS in tools/check_cine_metadata_callers.py and to docs/fleet/CINE_METADATA_CALLERS.md, or remove the reference
cine metadata callers: 131 findings, 2 warnings, 1 errors — FAIL
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

PROPOSALS: w39-caller-ci registers the new explicit-mode authored decoder fixture
in its CENSUS and docs. Request is in own outbox; no unowned edit performed.
Build registration remains a future opt-in proposal, not automatic activation.

NEXT: root coordinates census addition, then reviews this frozen composition.
Native graphics lock publication, graphics-format evidence and shared arena gate
adoption remain absent. No aggregate, game translation, boot, installation, git
write, nested agent or schedule was run. Real-media green establishes isolated
FFmpeg/provider/owner composition only, not vendor parity or whole-tree health.
