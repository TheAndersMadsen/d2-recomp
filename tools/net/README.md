# Passive Diablo II TCP/IP dissection

Python standard library only. The profile is measured **1.14b**, not an
unversioned amalgamation of community packet lists. See
[MULTIPLAYER.md](../../docs/reversing/MULTIPLAYER.md) for evidence and limits.

From the repository root:

```sh
python3 -m unittest discover -s tests/net -v
python3 tools/net/verify_image.py priv/game/1.14b/PC/Game.exe \
  --compare-114d priv/game/1.14d/Game.exe
```

Generate and dissect entirely synthetic traffic in a unique directory:

```sh
net_run=$(mktemp -d build/net-protocol/synthetic-XXXXXX)
python3 tests/net/make_synthetic.py "$net_run"
python3 tools/net/dissect.py "$net_run/synthetic.pcap" --format pcap \
  --code-lengths "$net_run/synthetic-lengths.json"
```

Expect eight JSON records: four C>S packets, a compression greeting, a
compressed-frame record and two S>C packets. This invented capture is a parser
fixture, **not** a valid game session or proof that a server accepted it. Its
identity Huffman code is intentionally unrelated to the game table.

For future loopback captures made by the fleet:

```sh
python3 tools/net/dissect.py build/net-protocol/YOUR-RUN/game.pcap \
  --format pcap --game-exe priv/game/1.14b/PC/Game.exe
python3 tools/net/dissect.py build/net-protocol/YOUR-RUN/client-stream.bin \
  --direction cs
python3 tools/net/dissect.py build/net-protocol/YOUR-RUN/server-stream.bin \
  --direction sc --game-exe priv/game/1.14b/PC/Game.exe
```

- Input `stream` means concatenated, ordered **TCP payload**, not Ethernet/IP
  headers and not arbitrary packet fragments. `--direction cs|sc` is required.
- Default S>C mode requires an 0xAF greeting and follows its compression flag.
  For a known-boundary excerpt use explicit `--sc-mode raw` or `huffman`; it
  cannot recover an unknown packet boundary. C>S is always raw.
- Without private code lengths, compressed frames are reported with
  `decoded:false`. With `--game-exe`, the exact 1.14b hash must match before
  reading the private Huffman table. No stock table is committed here.
- PCAP handles Ethernet with VLAN, Linux SLL/SLL2, raw IPv4 and IPv4 loopback;
  reorders TCP segments and removes consistent retransmissions. Gaps and
  conflicting overlaps fail. A new SYN on a reused four-tuple fails; split
  sessions first. No SYN means missing initial data cannot be ruled out.
- PCAPNG, IPv6, fragmented IPv4 and custom Huffman mode 0x81 are unsupported.
  Checksums are not validated. Input is bounded at 64 MiB, decompressed frames
  at 64 KiB. Export/split larger captures before use.
- Packet names are semantic labels, not an exhaustive field decoder. JSON
  omits payloads, chat, names, saves and credentials. It includes offsets and
  lengths; decompressed offsets have `offset_space:decompressed_stream` and
  identify the wire frame that completed the packet.
- Exit **0** means the selected streams framed completely; **2** means malformed,
  truncated, ambiguous or unsupported input. Earlier JSON before an error is
  partial output. No matching PCAP payload is also an error.

`Dissector.feed(bytes)` supports arbitrary chunk boundaries; call `finish()`
to detect truncation. No sockets, live capture, replay or packet injection are
implemented. Keep real captures, saves, tables and any game-derived output
under `build/net-protocol/` or `priv/`.
