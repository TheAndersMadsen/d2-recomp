# w80-tcpip tests

These tests cover the native TCP/IP integration described in
`docs/fleet/TCPIP_SESSION.md`. All fixtures are authored. The tests need no
game file, no network peer and no private input. Run all four variants:

```sh
nice -n 10 python3 tests/w80_tcpip/run_tests.py --cc gcc
nice -n 10 python3 tests/w80_tcpip/run_tests.py --cc clang
nice -n 10 python3 tests/w80_tcpip/run_tests.py --cc gcc --sanitize
nice -n 10 python3 tests/w80_tcpip/run_tests.py --cc clang --sanitize
```

Each run compiles serially into its own `build/w80-tcpip/tests/<cc>-<mode>-*`
directory, with `-Wall -Wextra -Werror`. The sanitizer variant adds ASan,
UBSan and leak detection with `-fno-sanitize-recover=all`. The directory is
removed after a passing run and kept after a failure. Every run ends with:

```text
w80_tcpip: 15 passed, 0 failed (<cc>, <plain|sanitize>)
```

## Files

### `winsock_contain_test.c`

Exercises the real `runtime/src/winsock_adapters.c` over real loopback
sockets.

- **Allowlist parsing:** canonical text, the 16-rule cap and `none`.
- **Registration:** an invalid `D2R_WINSOCK_ALLOW` makes it fail; the
  default is `127.0.0.0/8`; an explicit list overrides the environment.
- **Refusals before any host syscall:**
  - UDP connect to the game's diagnostic destination `24.105.29.30:7`;
  - addressed `sendto`;
  - TCP connect outside the list;
  - an accepted peer outside the list, which is closed rather than adopted.
- **Resolver:**
  - answers dotted literals and `localhost`;
  - answers the machine's own name and `""` from allowed interface
    addresses;
  - refuses other names;
  - escapes guest strings in the log.
- **JSON-lines traffic log:**
  - contiguous `seq` and whole lines;
  - lifecycle, option and FIONBIO events;
  - payload hex and the `peek` flag;
  - block events;
  - WSAEWOULDBLOCK counted in the `reset` summary.

### `probe_lanes.c` and `run_tests.py`

`run_tests.py` links the real `platform/host/boot_probe.c` with
`probe_lanes.c` lane tables. The adapters get run_boot's `-D` lane renames
and the production core is linked as is. It then runs `--preflight-only` on
an authored PE32 that imports the 24 WS2_32 ordinals of 1.14b.

These cases pass:

- Production order in real mode prints `set_mode rc=0`, `socket_stub rc=24`,
  `winsock rc=30`, `order=ok`, and binds 24/24 imports to the winsock lane.
- Real mode can come from the environment, with `D2R_WINSOCK_ALLOW`.
- Default offline mode keeps the legacy behaviour.
- `--winsock-allow none` is accepted.
- A build that links no winsock source still links through the weak
  references and runs offline.

These cases fail **before any guest entry**:

- an invalid `D2R_WINSOCK_ALLOW` or `D2R_WINSOCK_MODE` (exit 1);
- reversed lane order in real mode (exit 1, `OVERRIDE` line plus
  `order=socket_stub-after-winsock`);
- a failing winsock registrar, in any mode (exit 1);
- `--winsock real` with no linked lane (exit 1);
- an invalid `--winsock-allow` (exit 2);
- a read-only `--winsock-log-fd` (exit 2).

### `test_mp_tools.py`

Stdlib `unittest` coverage of `tools/mp`:

- `wslog.py`:
  - stream rebuild across split receives, with MSG_PEEK excluded;
  - client/server pairing by 4-tuple;
  - dissector integration on a raw-mode stream;
  - join version 14;
  - escaped-endpoint violation, while a refused connect is not a violation;
  - truncated stream and mismatched ends;
  - non-contiguous `seq` rejected.
- `ppm2png.py`: round trip and rejected bad input.
- `send.py`:
  - an undelivered send without a reader is still audited;
  - a delivered send reaches a live reader;
  - multi-line and oversized payloads are rejected.

## Not covered

The import-boundary teardown gate and the live two-process game session are
verified only by the real runs recorded in `docs/fleet/TCPIP_SESSION.md`
(the `TEARDOWN` lines), not by a synthetic test.
