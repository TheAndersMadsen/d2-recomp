# w80-tcpip status

Updated 2026-10-12 05:55 UTC. Lane: Opus 5.5. Brief: docs/fleet/FLEET_WAVE80.md.

**State: DONE.** The first native TCP/IP session of the translated game ran
as recomp↔recomp 1.14b, two processes on Linux loopback inside an isolated
netns. Real Winsock was used with egress contained. Both heroes were in one
game and the teardown was clean. Full write-up:
`docs/fleet/TCPIP_SESSION.md`. Evidence: `build/w80-tcpip/session1/`.
Private probe: `build/w80-tcpip/probe-final/boot_probe`, SHA-256
`9f1748fe…bd4d88`.

## Last verified results (all re-run on the final sources)

- Session `session1`: both processes exited 6 (`stop`, clean teardown).
  - Host: `TEARDOWN quiesce=ok threads=6 parked=5 … winsock-reset live_before=3 … live_after=0 depth_after=0`.
  - Join: `quiesce=ok threads=4 parked=3 … live_before=1 … live_after=0`.
- `python3 -I tools/mp/wslog.py build/w80-tcpip/session1` printed `violations=0 ok=True`, with these results:
  - Host: `bind`/`listen 0.0.0.0:4000` rc 0. Join: `connect 127.0.0.1:4000` rc 0.
  - Join C>S `0x68` carries `game_version: 14`, class 1.
  - All streams dissect with rc 0 and 0 undecoded frames.
  - Both ends of all 3 TCP connections are byte-identical.
- Viewed frames:
  - Host: `14-jw10` "JoinSorc joined our world"; `16-host-party` lists JoinSorc; `18-host-partied` shows the party joined; `20` "JoinSorc dropped due to timeout".
  - Join: `09`/`10` show the joiner in the same camp; `11` shows the invite; `13` "You are now allied with FleetHero".
- `nice -n 10 make -j1 poc test runtime` printed `EXIT=0`, with 36 `PASS runtime/` lines, `boot_probe_test.py` (24 tests OK) and `winsock_test: all checks passed`. Log: `/tmp/w80-gates.log`.
- `tests/w80_tcpip/run_tests.py` printed `15 passed, 0 failed` for each of gcc, clang, gcc `--sanitize` and clang `--sanitize`.
- `tests/astra_wave10/winsock_verify.py` printed `3/3 PASS` with `source hash drift: none` for each of gcc, clang, gcc `--sanitize` and clang `--sanitize`.
- `python3 tools/repo_guard.py tree` reported clean (0 violations). `git diff --check` was clean.
- The frozen shared archive `build/game/libgame114b.a` is unchanged (`c4b27253…ccbea1`). No `priv/` original was touched.

## READY TO COMMIT

- `platform/host/boot_probe.c`
- `runtime/src/winsock_adapters.c`
- `runtime/include/d2r/winsock_adapters.h`
- `tests/w80_tcpip/README.md`
- `tests/w80_tcpip/run_tests.py`
- `tests/w80_tcpip/winsock_contain_test.c`
- `tests/w80_tcpip/probe_lanes.c`
- `tests/w80_tcpip/test_mp_tools.py`
- `tools/mp/run_tcpip.py`
- `tools/mp/send.py`
- `tools/mp/look.py`
- `tools/mp/ppm2png.py`
- `tools/mp/wslog.py`
- `tools/mp/build_probe.py`
- `docs/fleet/TCPIP_SESSION.md`
- `docs/fleet/status/w80-tcpip.md`
- `docs/fleet/outbox/w80-tcpip.md`

Verify commands for root:

```sh
for v in "--cc gcc" "--cc clang" "--cc gcc --sanitize" "--cc clang --sanitize"; do
  nice -n 10 python3 tests/w80_tcpip/run_tests.py $v | tail -1; done
for v in "--cc gcc" "--cc gcc --sanitize"; do
  nice -n 10 python3 tests/astra_wave10/winsock_verify.py $v | tail -1; done
python3 -I tools/mp/wslog.py build/w80-tcpip/session1 | tail -4      # re-dissects private logs
grep -h "^TEARDOWN\|^WINSOCK " build/w80-tcpip/session1/*/stdout.txt
sha256sum build/game/libgame114b.a build/w80-tcpip/probe-final/boot_probe
nice -n 10 make -j1 poc test runtime; python3 tools/repo_guard.py tree; git diff --check
```

## Notes for root

- The new `boot_probe` exit codes are 6 (`stop`, clean teardown) and 7
  (`stop`, teardown blocked). `run_boot.py` doesn't map them yet; it never
  sends `stop`.
- `run_tcpip.py` needs unprivileged user+net namespaces (`unshare -rn`) and
  `ip` from iproute2. `--no-netns` falls back to the adapter allowlist alone,
  and then hosting is impossible: the original Options screen refuses a
  local IP of `127.0.0.1`.
- The `build/w80-tcpip/` run trees hold reflinked 1.9 GB sandboxes, cheap
  under VDO. You may prune `explore1`, `smoke1`, `smoke2`, `smoke3`, their
  sandboxes and the `probe-a`/`probe-b`/`probe-c` builds. Keep
  `session1/{run.json,analysis,*/manifest.json,*/winsock.jsonl,*/sent.jsonl,*/shots,*/stdout.txt}`
  and `probe-final/build.json`.
