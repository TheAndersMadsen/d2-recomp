# Net protocol acceptance: local same-version Host/Join captures

Procedure for a **future** local, same-version game Host/Join capture run.
As of this wave15 review, no actual-game capture is supplied in this handoff.
Protocol evidence is the predecessor's 32 offline parser tests plus static
image facts (see `docs/reversing/MULTIPLAYER.md`). This file
defines what a capture run must show before any "host/join works" statement.

Scope limits: fixture checks only on the agent side — nobody runs the game,
`boot_probe`, or any remote network as part of this procedure's preparation.
Only w15-world may execute actual game sessions or canonical builds. An
original-game baseline requires a separately available original-client control
environment; its absence must be recorded, not replaced by synthetic packets.

## Existing tools (no new tooling required)

| Purpose | Tool |
| --- | --- |
| Parser/CLI under test | `tools/net/dissect.py` (CLI semantics: `tools/net/README.md`) |
| Static image/table facts + hash gate | `tools/net/verify_image.py` |
| Synthetic fixture generator | `tests/net/make_synthetic.py` |
| Offline parser tests | `make test-net` (`tests/net/`) |
| Evidence and known limits | `docs/reversing/MULTIPLAYER.md` |
| Tracked-tree hygiene | `python3 tools/repo_guard.py tree` |

## Step 1 — fixture gate (before any capture, same day)

```sh
mkdir -p build/priv/net-protocol
net_run=$(mktemp -d build/priv/net-protocol/run-XXXXXX)
nice -n 10 make test-net
python3 tests/net/make_synthetic.py "$net_run"
python3 tools/net/dissect.py "$net_run/synthetic.pcap" --format pcap \
  --code-lengths "$net_run/synthetic-lengths.json"
```

Pass: record the actual test count and exit status (wave12 baseline:
`Ran 32 tests ... OK`); dissection exits 0 with 8 records
(4 C>S, greeting, frame, 2 S>C). If this gate is red, fix or skip the capture
run — a capture dissected by a failing parser proves nothing.

## Step 2 — static facts + hash freeze (per run)

```sh
nice -n 10 python3 tools/net/verify_image.py "$game_exe"
```

Set `game_exe` to the existing private 1.14b image (new private material goes
under `build/priv/`). Pass: `PASS: static facts verified`; record the printed
image SHA256, runtime source hashes, native executable hash, compiler and
registrar/mode logs with the run. The optional `--compare-114d` check is a
separate static comparison, not a same-version capture prerequisite.
If the hash differs, stop — packet tables and
Huffman lengths are image-specific and every downstream check is void.

## Step 3 — capture (executed by the session/boot owner)

- Label each run by implementation as well as version: original↔original
  1.14b is a baseline only; recomp↔recomp 1.14b is the native integration
  proof; recomp↔original 1.14b is a separate interoperability check. Record
  unavailable runs as NOT RUN. Do not use one class to certify another.
- Use two owned local processes, TCP/IP port 4000, Join address 127.0.0.1.
  Isolate both processes and their resolver traffic to loopback before enabling
  real mode: the inherited Fog diagnostic has an external UDP destination.
  See `docs/reversing/adapters/WINSOCK.md` for registrar order and teardown; no remote service tests.
- Capture from session start through host creation, remote join, visible world
  entry, movement, keepalives and orderly leave. Distinguish the creating
  player's C>S `0x67` from the joining player's C>S `0x68`. C>S `0x6B`
  invokes join-act processing; its presence alone is not proof of readiness.
  C>S `0x6C` is save upload when used by the observed branch; C>S `0x6D`
  is keepalive. Record actual ordering and responses instead of prescribing
  an unmeasured byte sequence. Use a bounded duration recorded in the run
  manifest. Swap the host role in a separate run when claiming both roles.
- Export classic PCAP (not PCAPNG; no IPv6/fragmented IPv4). Keep everything
  under `build/priv/net-protocol/<run>/` — captures are private, never committed.
- Note SYN presence. A capture without SYN cannot rule out lost initial bytes.

## Step 4 — acceptance checks (all must pass)

```sh
python3 tools/net/dissect.py "$net_run/loopback.pcap" \
  --format pcap --game-exe "$game_exe" > "$net_run/events.jsonl"
```

1. Exit **0** on the whole capture; no `DecodeError`, no opaque/undecoded
   frames while the hash-gated game table is supplied (`decoded:false` records
   fail acceptance — they mean the Huffman decode did not happen).
2. On the remote join connection, observe S>C `0xAF` greeting, C>S `0x68`
   with `game_version: 14`, actual S>C responses, C>S `0x6B` join-act,
   movement and C>S `0x6D` keepalives. Honor the greeting's compression mode.
   Record save upload when present and explain its absence from branch evidence.
   Record response opcodes, fields and their evidence separately: the size
   tables do not identify a successful join response. Correlate them with
   successful guest world entry and both clients' visible state. An unknown
   response meaning remains unresolved even when the entire stream parses.
3. Correlate an observed client action with the corresponding remote-client
   state change and direction-specific S>C update, using timestamps and
   documented fields where understood. C>S and S>C have distinct packet
   tables: do not require `RunToLocation`, `0x6B`, or `0x6D` to appear
   unchanged in S>C. An unidentified update is an unresolved semantic check,
   not grounds to invent an opcode mapping or claim gameplay acceptance.
4. Reproducibility: rerunning the same dissection yields byte-identical
   JSONL; running the Step 1 fixture gate the same day is green.
5. `python3 tools/repo_guard.py tree` stays clean afterwards.

## Local primary evidence for direction-specific checks

Wave15 reran `tools/net/verify_image.py` against the existing private 1.14b
image SHA256 `0680e266b1fbbc8e7815b0a7c4f67267de38fd9063fceeae2da0306389a52178`:
113 C>S sizes at `0x72EC30` and 181 S>C sizes at `0x72E958` match the
tracked profile. Direct reads of that image give C>S/S>C sizes respectively:
`0x03`: 5/12, `0x67`: 46/16, `0x68`: 37/21, `0x6B`: 1/16,
`0x6D`: 13/10. These facts rule out treating these direction-specific packet
layouts as interchangeable. They do not establish S>C semantic names or
request/response pairing. The existing static branch analysis in
`docs/reversing/MULTIPLAYER.md` supplies the create/join/join-act distinctions;
`tools/net/dissect.py:describe` extracts the C>S join version at offset +8.
A parser label or synthetic fixture cannot establish live gameplay semantics.
Frozen command output and hashes are recorded in `docs/fleet/status/w15-network.md`.

## Claim rules

- Allowed only with the matching run: "original↔original 1.14b baseline
  completed ...", "recomp↔recomp 1.14b Host/Join completed ...", or
  "recomp↔original 1.14b interoperability completed ...". Cite the private
  run path, peer build hashes, host role, duration, packet counts and observed
  sequence. Synthetic Winsock transport success is a separate lower-level gate.
- Not allowed without further separate evidence: cross-version play, Battle.net
  or realm interoperability, Warden statements, determinism, or any claim about
  the recompiled build (that needs its own capture through recomp transport).
- Commit only measured facts (counts, opcodes, hashes, exit codes) to docs;
  new payloads, names, saves and captures stay private under `build/priv/`.
- Protocol semantic uncertainty found during dissection (unknown opcode,
  unexpected length rule) is escalated to root/naming with the raw event
  record path in a private artifact — not payloads in tracked outboxes, and
  not guessed around in the parser or this procedure.
