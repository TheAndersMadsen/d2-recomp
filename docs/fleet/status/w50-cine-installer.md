FILES:
- platform/host/game_cine_session.c
- platform/host/game_cine_session.h
- tests/astra_wave50/cine_install_test.c
- tests/astra_wave50/cine_install_recipe.py
- docs/fleet/W50_CINE_INSTALL.md
- docs/fleet/status/w50-cine-installer.md
- outbox/w50-cine-installer.md
- Private evidence: build/w50-cine-installer/run-um9urn33/

VERIFY:
`python3 tests/astra_wave50/cine_install_recipe.py`
```text
FROZEN build/w50-cine-installer/run-um9urn33 (100 inputs)
gcc-compile: exit 0
gcc: exit 0
PASS RAW2+IAT: failure-stub cache replaced; 2 frames, exact pixels/guards, clock, stdcall/EAX
PASS precedence: later failure registrar wins; restoring audio routes restores provider
PASS lifecycle: required services, exclusive install, uninstall before decoder close, retry, partial registration
clang-compile: exit 0
clang: exit 0
PASS RAW2+IAT: failure-stub cache replaced; 2 frames, exact pixels/guards, clock, stdcall/EAX
PASS precedence: later failure registrar wins; restoring audio routes restores provider
PASS lifecycle: required services, exclusive install, uninstall before decoder close, retry, partial registration
san-compile: exit 0
san: exit 0
PASS RAW2+IAT: failure-stub cache replaced; 2 frames, exact pixels/guards, clock, stdcall/EAX
PASS precedence: later failure registrar wins; restoring audio routes restores provider
PASS lifecycle: required services, exclusive install, uninstall before decoder close, retry, partial registration
DRIFT []
PASS GCC + Clang + ASan/UBSan; authored installer only
```
Exact argv: build/w50-cine-installer/run-um9urn33/commands.json.
Frozen inputs: inputs.json and src/ in that run; drift.json is [].
One nice-10 compiler at a time; GCC/Clang C11 -Wall -Wextra -Werror,
Clang ASan/UBSan with leak detection. No SDL, real assets, boot, device,
hardware, gameplay or aggregate acceptance. RAW2 is an authored decoder seam.

STATUS: done — READY TO COMMIT the seven source/doc files listed above;
build evidence is ignored and must not be committed. All implementation is
within the assigned paths; inherited dirty edits preserved. No git writes,
nested agents, schedules or installs. Read docs/FLEET.md,
docs/fleet/README.md and docs/fleet/FLEET_WAVE50.md; the brief's shorter
fleet/README.md and FLEET_WAVE50.md paths do not exist. No reverse engineering
was performed. Audio coordination is in the explicitly owned root outbox path.

PROPOSALS:
- Runtime owner: a Bink-only route registrar would avoid the existing full
  audio registrar's DirectDraw/Smacker replacements. Existing API correctly
  expresses last-registration-wins ordering with documented host exclusivity;
  no adapter change is required for this explicit installer.
- Future host owner: fence producers; initialize dispatch/failure stubs first,
  install cine before native graphics registration; retain borrowed graphics,
  clock, arena and gate until checked close succeeds. No automatic activation.
- Focused recipe registration may be considered by the Makefile owner later;
  no Makefile change is part of this handoff.

NEXT: review the explicit registrar side effect and host ownership contract,
then integrate the bounded installer closure. Actual boot activation and real
movie/device acceptance remain separate work.
