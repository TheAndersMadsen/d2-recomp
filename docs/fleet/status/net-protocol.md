# net-protocol — wave 10 (2026-10-07)

State: research/dissector deliverables complete; runtime interoperability blocked
on a working native game host/join and original-client control run. No live game
cross-play or sustained Battle.net compatibility claimed. No staging/commits.

## Findings

- Original 1.14b open-game join validator 0x53CD50 checks major version **14**,
  not patch letter; result 0x10 on mismatch. BNETDocs maps all 1.14 patches to 14.
- Local b/d images have identical 113 C>S sizes, 181 S>C sizes and Huffman lengths.
  This supports testing b↔d; it is not a gameplay compatibility certification.
- Mapped host state, local queues, server thread, send/receive paths and both
  handler tables. Naming priority requests and facts delivered through own outbox.
- Original framing includes the compressed header; original chat/save variable
  rules differ from pinned libd2. Parser uses measured 1.14b facts.
- Memo recommends same-version TCP/IP first; optional 1.14d retarget later.
  PvPGN catalogue support distinguished from gameplay, MCP 6113 from BNCS 6112,
  and current Warden/service policy explicitly unverified. No bypass work.
- Passive tool reads ordered payloads or classic IPv4 PCAP, with incremental
  framing, TCP reassembly, bounded Huffman decoding and explicit unsupported
  cases. Stock code lengths stay private and require hash-checked Game.exe.

## Last verified results

`nice -n 10 make test-net`

```text
Ran 32 tests in 0.038s
OK
```

`nice -n 10 python3 tools/net/verify_image.py priv/game/1.14b/PC/Game.exe --compare-114d priv/game/1.14d/Game.exe`

```text
1.14b SHA256: 0680e266b1fbbc8e7815b0a7c4f67267de38fd9063fceeae2da0306389a52178
cs: 113 packet sizes match at 0x72ec30
sc: 181 packet sizes match at 0x72e958
Huffman: 256 private lengths form a complete canonical tree at 0x707778
sc handler table: 174/175 nonnull targets in executable sections at 0x710f70
cs handler table: 91/103 nonnull targets in executable sections at 0x6e2010
Comparison image SHA256: 631066c1649c4ea9ffe48bf97e24c00bca1f7a6759c21150f1a79982589adaaf
1.14b/1.14d S>C sizes: identical
1.14b/1.14d C>S sizes: identical
1.14b/1.14d Huffman lengths: identical
PASS: static facts verified; no live interoperability claim
```

Synthetic CLI commands actually run:

```sh
net_run=$(mktemp -d build/net-protocol/synthetic-XXXXXX)
python3 tests/net/make_synthetic.py "$net_run"
python3 tools/net/dissect.py "$net_run/synthetic.pcap" --format pcap \
  --code-lengths "$net_run/synthetic-lengths.json" > "$net_run/events.jsonl"
```

Output/check (artifacts build/net-protocol/synthetic-XMU2gN):

```text
Synthetic only: 4 C>S packets, 1 S>C greeting, 1 frame, 2 decoded S>C packets
PASS: synthetic PCAP CLI: 8 records (7 packets, 1 frame)
```

`python3 tools/repo_guard.py tree`

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

`nice -n 10 timeout 300 make -j2 poc test runtime` — **exit 2**, not green.
Log: build/net-protocol/verify-bOuE5p/aggregate.log.

```text
FAIL tests/claude_wave4/kernel32_sync_test.c:365: i < sizeof k_contracts / sizeof k_contracts[0]
FAIL tests/claude_wave4/kernel32_sync_test.c:366: strcmp(tab[i].name, k_contracts[i].name) == 0
FAIL tests/claude_wave4/kernel32_sync_test.c:368: tab[i].nargs * 4 == (uint32_t)k_contracts[i].stack_bytes
FAIL tests/glm_wave1/files_adapter_test.c:278: ns == sizeof expected / sizeof expected[0]
PASS runtime/winshim
make: *** [Makefile:71: runtime] Error 2
```

Owners adapters/build-steward notified. Earlier run's winshim allocation failure
hung; only our identified test child was stopped. After the owner's mapped-buffer
edit the rerun passes winshim, but sync/files contract expectations remain stale.
No changes made outside owned paths to repair these failures.

## READY TO COMMIT

Owned files are complete and pass their isolated checks; aggregate exceptions
above remain explicitly outside this agent's ownership.

- docs/reversing/MULTIPLAYER.md
- metadata/net/packet_sizes_114b.json
- metadata/net/functions_114b.json
- tools/net/dissect.py
- tools/net/verify_image.py
- tools/net/README.md
- tests/net/test_dissect.py
- tests/net/make_synthetic.py
- docs/fleet/outbox/net-protocol.md
- docs/fleet/status/net-protocol.md

Re-run `make test-net`, image verifier above, synthetic CLI example and
`python3 tools/repo_guard.py tree`. Re-run aggregate after adapters repairs.
All private byte/table/decompile/disassembly output is confined to build/.

## Next / proposals

- boot-lead + net-winsock: obtain original b↔b and native host/join captures,
  both host directions; use this dissector before claiming multiplayer works.
- naming: incorporate proposed semantic labels into canonical owned metadata.
- indirect-targets: publish complete client/server handler targets and account for
  host/connect/receive entries not defined in the initial Ghidra database.
- adapters: repair the failing sync/files contract expectations.
- Runtime-check QServer backend selection: measured menu-host passes (0,1), which
  statically selects the select backend; do not assume every host uses NT/IOCP.
