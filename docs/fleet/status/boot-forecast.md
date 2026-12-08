# boot-forecast — wave 10

Updated: 2026-10-07 16:04 UTC.

Current task: publish verified startup checklist and input/save look-ahead.
Read FLEET.md, FLEET_WAVE10.md and
fleet/README.md in order. Ownership limited to BOOT_FORECAST.md,
metadata/boot_forecast/**, and this agent's status/outbox.

Verified: Ghidra MCP lists `/Game.exe-11e940` with analysis_complete,
code_indexed and strings_indexed all true. Existing MENU_PATH.md uses an
older frozen 260/334 binding snapshot; it is a candidate inventory, not a
current adapter verdict. `metadata/names/`, BOOT_PROGRESS.md and boot-lead's
status were absent at the initial read. No git writes performed.

Latest independent native-driver run:

`nice -n 10 python3 tools/recomp/run_boot.py --plan entry --timeout 15 --install-data build/boot-lead/data114b --d2gfx native --out build/boot-forecast/probe-native-1`

Output: D2GFX table=7f800000 modes_patched=2; frames=239 presents=239,
800x600, source=d2gfx-native; 310/334 bound; 22,807,633 imports; timeout
15 seconds, rc=4 in idle message loop. Inspected losslessly converted PNG:
full main menu, v 1.14b. Input/click not yet proven.

Initial empty run: `nice -n 10 python3 tools/recomp/run_boot.py --plan entry --timeout 120 --out build/boot-forecast/probe-1`
Output: ExitProcess(0), mpq_load (#15), 25,760 imports, no frame.

Sandbox/registry requirements sent to boot-lead and adapters within the first
10 minutes. Requests also sent to lifter, seh, x87, win-ui, audio-adapters,
net-winsock and crt-native. Registry and string-table corrections verified
directly in Ghidra. BOOT_PROGRESS.md now reports boot-lead's menu success.

READY TO COMMIT: none yet; assembling forecast and verifier. `make -j2 poc
test runtime` running in an isolated source snapshot under
build/boot-forecast/checks-1/tree (no shared output writes).

Next: verify structured forecast, exact INI defaults and UI asset names;
first interactive transition through 0x4F70E0 remains the critical gate.
