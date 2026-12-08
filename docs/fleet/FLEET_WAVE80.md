# Fleet wave 80 (2026-10-12, root: Claude Opus 5.5)

User goal: Diablo II LoD running natively on the user's iPhone and macOS with
working multiplayer, with no shipped emulation. The baseline is RECOMP_STATE.md
at `bdb6364a`:
- Linux arm64 boot of the retained 1.14b image reaches the world;
- walking, NPC, inventory, save/reload, Blood Moor crossing, combat (w41) and
  the waypoint grid all work;
- live FIFO input exists;
- real Winsock adapters (`runtime/src/winsock_adapters.c`) are unit-tested but
  have never been wired into a game session.

Rules: docs/FLEET.md (root alone commits, workers never git-write) and
docs/fleet/README.md (status/outbox protocol). Do not overwrite the frozen
shared archive `build/game/libgame114b.a`
(SHA256 `c4b27253…ccbea1`). Use private bounded builds as in
`build/live-input-resume/build.json`.

| Lane | Model | Owns | Acceptance |
|---|---|---|---|
| **w80-tcpip** | Opus 5.5 xhigh | platform/host/boot_probe.c; runtime/src/winsock_adapters.c + runtime/include/d2r/winsock_adapters.h; tests/w80_tcpip/**; tools/mp/**; docs/fleet/TCPIP_SESSION.md; build/w80-tcpip/** | First native TCP/IP session: two OS processes (host + join) on loopback with real Winsock and egress contained to loopback. Both heroes in the same game, shown in viewed frames and adapter traffic logs. Clean teardown; tests gcc/clang + sanitizers; `make -j1 poc test runtime` green. |
| **w80-moor** | Opus 5.5 high | build/w80-moor/** (new runs; never overwrite build/live-input-resume/run1); docs/fleet/MOOR_ADAPTIVE.md | Adaptive live-input play from the documented seed11 Blood Moor baseline: a monster killed with an XP change viewed, then Cold Plains reached (automap label), its waypoint activated, and waypoint travel back to camp. Each claim needs a viewed frame and an audited send log. No source edits. |
| **w80-apple** | GLM-5.3-Flash high | platform/apple/** (CMake/scripts/docs inside it); docs/platform/MAC_FIRST_RUN.md; build/w80-apple/** | Exact first-run procedure for the user's Mac and iPhone: tools, signing, where the private generated game C comes from, build, launch, MPQ provisioning. Prove on Linux that the Apple CMake graph builds with the REAL generated translated-game shards (host compiler) and links its primary host. Every gap listed with an owner. |

Root runs the 10-minute scheduler ticks: it verifies READY TO COMMIT lists,
commits, and keeps RECOMP_STATE.md "Active jobs" current. A tick that sees
these lanes running must not launch duplicates.
