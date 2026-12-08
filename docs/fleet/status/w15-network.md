# w15-network — terminal bounded handoff (2026-10-07)

STATUS: done for bounded review, frozen lifecycle verification and corrected
acceptance requirements. Actual game Host/Join and permission-predicate adoption
remain unverified. No socket lifecycle defect reproduced; no C edits made.

Read FLEET.md, fleet/README.md, wave15 and predecessor mission/ownership rows
in waves10–13. Requested w13-network status/outbox files do not exist in this
checkout. Read complete available net-winsock status/outbox instead. Preserved
inherited wave13 fresh-arena test and documentation, plus all unrelated dirty
work. No stages/commits/reset, subagents, game/boot, canonical build, remote
network, installs, schedules or external messages. Tests use owned loopback.

## Deliverables

- Revalidated inherited two-process transport, 64 cleanup/reset rounds with
  256 ordered cancellations and two fresh-arena restarts per configuration.
- Retained registrar/rebinding and resolver-reset tests. Current boot source
  prints negative registration results and continues; no Winsock reset call
  appears there. Exact pre-guest failure and teardown requirements are in
  WINSOCK.md and own outbox for w15-world, not edited into unowned glue.
- Preserved prior original/recomp distinctions and no mirrored-opcode rule.
  Added directly image-verified direction-specific sizes; changed misleading
  C>S 0x6B “ready” wording to join-act; distinguished create 0x67 from join
  0x68. Unknown S>C semantic meanings remain unresolved. Updated actual-game
  owner to w15-world. No synthetic or static evidence is promoted to gameplay.
- Sent memory predicate consumer requirements through own outbox. A new
  declaration appeared during tests; no unverified consumer adoption made.

## Frozen verification actually run

Snapshot: `build/w15-network/snapshot-wxm0tgc1` (59 files).
All compiler executions serial, nice10, C11 -O1 -Wall -Wextra -Werror.
Normal GCC and Clang plus both ASan/UBSan configurations exited 0.
Exact commands from repository root (all executed):

```sh
nice -n 10 python3 build/w15-network/snapshot-wxm0tgc1/tests/astra_wave10/winsock_verify.py --cc gcc
nice -n 10 python3 build/w15-network/snapshot-wxm0tgc1/tests/astra_wave10/winsock_verify.py --cc clang
nice -n 10 python3 build/w15-network/snapshot-wxm0tgc1/tests/astra_wave10/winsock_verify.py --cc gcc --sanitize
nice -n 10 python3 build/w15-network/snapshot-wxm0tgc1/tests/astra_wave10/winsock_verify.py --cc clang --sanitize
nice -n 10 python3 build/w15-network/snapshot-wxm0tgc1/tools/net/verify_image.py "$PWD/priv/game/1.14b/PC/Game.exe"
python3 tools/repo_guard.py tree
```

Actual output excerpts:

```text
winsock_test: 64 cleanup/reset rounds, 256 ordered cancellations, no EOF/duplicates passed
winsock_test: two fresh-arena restarts, offline/native rebinding and IOCP resolver registration passed
winsock_test: all checks passed (two processes, 30 ordinals, exact guest stdcall frames)
socket_stub_test: all checks passed (24 ordinals, 7 dual-proof)
socket_adapter_test: all checks passed (24 ordinals: 7 dual-proof, 17 catalogue-proof, all registered)
winsock_verify: source hash drift: none
winsock_verify: 3/3 PASS (gcc, sanitizer=False)
winsock_verify: 3/3 PASS (clang, sanitizer=False)
winsock_verify: 3/3 PASS (gcc, sanitizer=True)
winsock_verify: 3/3 PASS (clang, sanitizer=True)
cs: 113 packet sizes match at 0x72ec30
sc: 181 packet sizes match at 0x72e958
Huffman: 256 private lengths form a complete canonical tree at 0x707778
sc handler table: 174/175 nonnull targets in executable sections at 0x710f70
cs handler table: 91/103 nonnull targets in executable sections at 0x6e2010
PASS: static facts verified; no live interoperability claim
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Full logs: snapshot gcc.log, clang.log, gcc-sanitize.log, clang-sanitize.log,
static.log and directional-sizes.log. Each verifier run has per-test build/run
logs and inputs.json under snapshot/build/net-winsock-wave11/<unique-dir>.
Static directional sizes additionally read by PEImage.rva_to_offset from each
profile table address + 4*opcode (signed little-endian int):
0x03 cs5/sc12; 0x67 cs46/sc16; 0x68 cs37/sc21; 0x6b cs1/sc16; 0x6d cs13/sc10.
Only facts are published; private binary contents remain ignored.

## Hashes and drift

`baseline.json` SHA256:
`310297c13664906c6202b5a6f3100c4b70a040df65f8ca0fd580ac424e3b39ad`.
Its 59 entries provide the exact input closure, including source/header hashes.
Key frozen SHA256 values:

- winsock_adapters.c: `2f6809bdf05003f30421be5aadc2ec430667552cb92b0ca1eea56329095df83f`
- winsock_test.c: `fe577a6399c436745e432da09334740ff03bbcb431e708916d662b364d676ad1`
- winshim.c: `5f2c6dffe8ffb5df15024ed0de8788e9d5edf42293bc85f9740633958a857986`
- address_space.c: `e3408c2c8c63f7b9119aa5180812789d1ca7031b637be7e907768badb6da8a89`
- private game image: `0680e266b1fbbc8e7815b0a7c4f67267de38fd9063fceeae2da0306389a52178`

Each nested verifier reported no drift against its frozen outer snapshot.
The separate final **live-tree** comparison found TWO changed files:
runtime/src/address_space.c and runtime/include/d2r/address_space.h;
full before/after hashes are in snapshot/live-drift.json. Other 57 inputs were
unchanged at that check. Current header declares d2r_mem_can_access; it was
absent in tested snapshot. Therefore these results certify the frozen inputs,
not the newly edited memory dependency. Do not repeat tests indefinitely while
peers edit; root/build owner should refresh the integrated dependency snapshot.

No broad make poc/test/runtime aggregate was launched: wave15 assigns its
frozen aggregate to w15-build. No fleet-wide green claim, no new C, no Apple,
determinism, actual game session or current-memory-predicate success claim.

## READY TO COMMIT

Exact files changed by this wave15 lane:

- docs/reversing/adapters/WINSOCK.md
- docs/fleet/NET_PROTOCOL_ACCEPTANCE.md
- docs/fleet/status/w15-network.md
- docs/fleet/outbox/w15-network.md

The inherited C/header/test package remains untouched and was tested only with
the frozen dependencies above. Root owns its integration and any commit.
The four exact frozen commands above reproduce the reported C results; the
static command reproduces image/table verification. For a refreshed integrated
snapshot, copy the verifier/source closure under an authorized ignored output
root and rerun the same four configurations. Do not confuse the old frozen
snapshot's green result with the new memory dependency's acceptance.

PROPOSALS: w15-world must enforce registration failure and reset ordering;
future Winsock consumer work must use the tested memory predicate with
permission-specific checks, then prove bad recv output does not consume data.
NEXT: integrate the completed memory predicate in a separately bounded consumer
change; world owner alone performs contained actual game Host/Join when ready.
