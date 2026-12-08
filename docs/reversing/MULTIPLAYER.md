# Multiplayer: 1.14b architecture, protocol and cross-play decision

Wave 10, net-protocol, 2026-10-07. Target: the user's Windows LoD 1.14b
`priv/game/1.14b/PC/Game.exe`, SHA256
`0680e266b1fbbc8e7815b0a7c4f67267de38fd9063fceeae2da0306389a52178`.

## Decision

Build native **TCP/IP multiplayer first**, preserving the translated game's
client/server logic and supplying real host sockets. Acceptance order:

1. Recompiled macOS host ↔ recompiled macOS client, then iPhone ↔ macOS.
2. Recompiled 1.14b ↔ original Windows 1.14b, testing both host directions.
3. Original 1.14b ↔ original 1.14d as a control, then recomp b ↔ original d.
4. Consider a separate, fully validated 1.14d recompilation target when demand
   justifies maintaining a second image, function map, asset set and regression
   corpus. Do not make retargeting a prerequisite for the first LAN release.

**1.14b versus 1.14d is not automatically a version-check failure.** The original
1.14b open-game validator compares the join packet's major-version field with
**14**, not a patch letter. BNETDocs assigns 14 to 1.14a/b/c/d. Our direct image
comparison also finds identical C>S sizes, S>C sizes and Huffman code lengths.
These establish protocol compatibility evidence, **not a completed cross-play
test**. Matching tables cannot establish identical simulation, save processing,
data files or all variable-length handlers. [V1, B3]

Classic Battle.net is outside the native release acceptance scope. An original
1.14d Windows client passing online authentication does not establish that a
different native ARM64 executable will satisfy executable verification, anti-cheat
or Blizzard's terms. No authentication or Warden bypass is proposed. A private
realm is a separate future server project, not something required by TCP/IP.

| Mode | Incremental work | Principal acceptance risk | Recommendation |
|---|---|---|---|
| recomp b ↔ recomp b TCP/IP | Sockets, threads/queues, native game boot, LAN UI and lifecycle | Both builds can share the same translation bug | First integration milestone |
| recomp b ↔ original b | Original-PC control and bidirectional captures; matching game data | Guest ABI, callback, timing, save and simulation differences | First cross-play commitment, after tests |
| recomp b ↔ original d | Controlled original/original comparison, then native comparison | Static wire agreement is insufficient for gameplay | Experimental until proven; no version spoofing |
| recomp d ↔ original d | Re-extract/lift/name/verify another owned executable and use its corresponding data | Second target's boot/import/semantic regressions; larger maintenance surface | Optional follow-up |
| Private realm | Login/chat, character database, game routing, persistence and matching D2GS | Operational burden; compatibility with a particular server, plus licensing review | Separate optional product |
| Blizzard classic Battle.net | Supported-client authorization and service compatibility would be needed | CheckRevision, changing anti-cheat, account/service terms | No supported native mode promised |

These are relative engineering costs, not time estimates. No gameplay latency,
native multiplayer, original-PC interoperability or sustained Battle.net session
was measured in this assignment.

Historical feasibility evidence exists: notaz's 2015 author release describes
Diablo II LoD 1.13d statically recompiled to ARM with ARM Wine; a contemporary
tester posted a multiplayer demonstration. This is a precedent for the approach,
not a test of our lifter, 1.14b, ARM64 or iOS. No package was downloaded. [H1, H2]

## Architecture verified in 1.14b

The Windows executable contains both client and server. Its host/connect state
at **0x4470E0** branches on connection type at **0x798698**:

- Types **0/1** initialize a server with mode 1/2 and initialize the local
  client in the corresponding queue mode. Fog's **0x6C0D10** skips WSAStartup
  and listener initialization for these modes. Single player is an in-process
  game server, not network traffic to a remote service.
- Types **6/8** (open-game host/TCP-IP host, respectively, corroborated by the
  reference Mac path) initialize the network server, set an eight-player limit,
  then initialize a network client pointed at the selected address. The host
  therefore also has a player-client connection.
- Type **9** is TCP/IP join: connect to the supplied host without creating the
  game server. The mapping of menu meanings is corroborated by the 1.14d Mac
  analysis; the 1.14b branch values and call chains are independently measured.

**0x529170** passes port **4000** to **0x6C0D10** plus receive-validation,
accept, disconnect and local-read callbacks. The latter selects the Fog listener
implementation. The socket owner independently measured bind/listen/accept
call sites, including listeners 0x6C45E0 and 0x6C4F40. [V2, V3, D1, W1]

There are **two Fog server I/O backends**. At the observed host-state call,
arguments `(0,1)` to 0x529170 forward a nonzero flag to 0x6C0D10, selecting
0x6C4F40 (the select-based backend). The alternative 0x6C4820/0x6C45E0 path
uses NT I/O completion ports and overlapped ReadFile/WriteFile on sockets.
Both exist; the presence or absence of asynchronous WS2 imports alone says
nothing about the KERNEL32 I/O path. Backend selection is a static call-path
finding here, pending runtime confirmation. This distinction was sent to
net-winsock and adapters. [V2, W1]

**0x44AA80** starts the open-server thread **0x448390** only for types 6/8.
That thread drains incoming queues through **0x52AA70**, advances games through
**0x52D660**, flushes/cleans through **0x52D7E0**, and sleeps. Single-player
paths call the same server work locally. On the client, **0x447B50** drains
system and gameplay queues into **0x457FC0** and **0x45AF40**. A BSD socket
adapter alone therefore does not prove native multiplayer: these worker threads,
critical sections, guest callbacks and game transitions must also run. [V2]

D2MOO independently documents the same separation: `CLIENT_Send` chooses
an in-process server queue in local mode and Winsock send otherwise;
`SERVER_Initialize` installs Fog callbacks on `GAME_PORT = 4000`. It is a
**1.10f** reference; its addresses and later handshake IDs must not be applied
directly to 1.14b. [M1, M2]

## Join, game creation and save exchange

The following describes roles and transitions, not an invented byte-for-byte
successful capture. The raw greeting and dispatch branches are measured in
1.14b; exact packet timing/interleaving remains for the loopback run. [V1, V2]

1. The network client establishes TCP to the host's port 4000. The server sends
   an uncompressed **S>C 0xAF** compression negotiation. Ordinary network mode
   advertises compression; the local queue path constructs a no-compression
   greeting. A passive reader must honor the advertised mode, not guess from a
   TCP read size. [V2, B1]
2. The creating local player uses **C>S 0x67**, a 46-byte create-game request.
   It includes game name/type, class, difficulty and character name. A joining
   player uses **C>S 0x68**, a 37-byte join request. TCP/IP/open games load local
   character data; realm games use the server callback/database path. They
   share gameplay packets but have different character-authority models. [V1,
   V2, B3, B4, M3]
3. In the non-realm branch, **0x53CD50** checks game ID, major version 14,
   room for a maximum of eight clients and character-name validity/uniqueness.
   A version mismatch yields result **0x10**. **0x53CE40** handles system
   requests and calls **0x52A080** to validate the join, then **0x52D490** to
   insert the client. With realm callbacks installed, save retrieval comes
   from the realm instead. [V1]
4. **C>S 0x6C** carries a chunk of local save data (total packet size
   `7 + unsigned byte at offset 1`). **0x6B** invokes join-act processing
   through **0x52DBE0**; it is not the save upload. **0x6A** is a distinct
   one-byte environment request. The original-game receive path and readiness
   ordering should be retained, including loading responses. [V1]
5. Gameplay then flows through the handler tables below. **C>S 0x6D** is a
   13-byte keepalive; **0x69** is the one-byte leave request. **S>C 0xB3**
   is the variable save-transfer message and **0xB4** carries a 32-bit result.
   Actual orderly save/exit and reconnect behavior are acceptance tests, not
   established by a socket echo test. [V1, V2, M3]

Join-request offsets, counted from the opcode, are **+1 u32 cookie/hash,
+5 u16 game ID/token, +7 u8 class, +8 u32 major version, +12 eight bytes of
version-specific game fields, +20 u8 locale, +21 char[16] name**. Labels for
cookie/token differ between references; widths and offsets are what matter.
The dissector reports class/version/locale and omits names and tokens. [B3, L1]

BNETDocs' older realm accept-sequence page describes the order greeting → join
→ accepted → environment entry. Its example compressed bytes are not
decompressed opcodes. It is not sufficient documentation of TCP/IP character
upload and must not be treated as a complete 1.14b session script. [B5]

## Framing and compression

All packet sizes include the opcode. Multi-byte game fields are little-endian.
TCP may split or coalesce any message; receive-call boundaries are never game
message boundaries. C>S is an opcode stream. S>C starts with raw 0xAF and then
uses either raw packets or framed Huffman chunks according to negotiation. [V1,
V2, B1, B2]

For a compressed frame, let `h` be its first byte:

- `h < 0xF0`: total wire-frame length is `h`; header length is 1.
- `h >= 0xF0`: wait for byte `l`; total length is `((h & 15) << 8) | l`;
  header length is 2.
- The length **includes the header**. Decompress only the remaining bytes.
  Decompressed data is an opcode stream and can contain multiple packets.
  Buffer incomplete packets separately from incomplete wire frames.

This is confirmed by original **0x528D40**, which adds one/two to compressed
payload length, and agrees with BNETDocs and MephisTools. [V2, B2, P1]

The fixed Huffman alphabet contains 256 byte symbols. Codes are canonical,
assigned in descending code-length order, stable by symbol within a length;
bits are consumed MSB first, with zero padding to a byte boundary. The private
1.14b code-length table is at **0x707778**; it is identical to the observed
1.14d table at **0x7076C0**. No copy of that table is committed. `--game-exe`
reads it only after matching the measured image hash. Custom negotiation mode
0x81 is recognized but deliberately unsupported by this initial dissector. [V1,
L2, B1]

The complete **113 C>S** and **181 S>C** size facts are in
`metadata/net/packet_sizes_114b.json`: positive = fixed total length,
zero = unsupported/unused, minus one = variable. Size arrays are not handler
arrays: S>C sizes extend through 0xB4 while gameplay handlers stop at 0xAE.
Selected variable rules measured at 0x529300/0x529600:

| Direction / IDs | Total size rule |
|---|---|
| C>S 0x14 / 0x15 | Three-byte header, two NUL strings, one trailer-length byte, that many trailer bytes |
| C>S 0x6C | `7 + u8@1` |
| C>S 0x66; S>C 0xAE | `3 + u16le@1`, opaque data envelope |
| S>C 0x16 / 0x5B | `u16le@1` |
| S>C 0x26 | Ten-byte header plus two NUL strings |
| S>C 0x3E | `u8@1` |
| S>C 0x94 | `3 * (u8@1 + 2)` |
| S>C 0x9C / 0x9D | `u8@2` |
| S>C 0xA6 | `u16le@2` |
| S>C 0xA8 / 0xAA | `u8@6` |
| S>C 0xAC | `u8@12` |
| S>C 0xAF | 2 when mode is zero, otherwise `mode + 1` |
| S>C 0xB3 | `7 + u8@1` |

The passive parser rejects malformed lengths and overlarge opaque envelopes;
it does not reproduce the game's permissive/error-path behavior. C>S 0xFF is
a special 16-byte internal control outside the normal size table. Warden/data
envelopes remain opaque; no challenge execution or replies are implemented.

### Reference discrepancies that affect implementation

The pinned libd2 sources are valuable leads, not substitutes for target evidence:

- `net/src/sc.zig`'s `frameInto` uses a payload-only length. Original 1.14b,
  BNETDocs and MephisTools use a header-inclusive compressed-frame length.
- `net/src/cs.zig` starts chat strings after four bytes and sizes 0x6C using
  u16. Original 1.14b uses a three-byte header plus a trailing count for chat,
  and **u8** for 0x6C. Our tests include a nonzero second save-header byte to
  distinguish u8 from u16.
- That source calls 0x6C a variable NPC/skill packet, while the original
  system handler and D2MOO identify save upload. Some references call the
  0xAE envelope compressed data; do not conflate this opcode with the transport
  frame after an 0xAF/1 greeting.

These are disagreements with the checked-out revision, not claims about every
upstream revision or every mode of later Blizzard servers. [V1, V2, L1, M3]

## Function and handler map

All addresses here are **Windows 1.14b preferred-image VAs** (base 0x400000).
They are facts for naming/lifting, not host function pointers. Proposed semantic
labels live in `metadata/net/functions_114b.json`; naming owns canonical names
and indirect-targets owns complete handler-target publication. Ghidra's inferred
parameter lists are not an ABI contract.

| Role | VA / evidence |
|---|---|
| Host/connect state | 0x4470E0; uncovered entry in initial database [V2] |
| Client init; connect thread; receive thread | 0x5281E0; 0x528120; 0x528540 [V2] |
| Client raw socket send | 0x528810 → WS2 ordinal 19 [V2] |
| Client send routing | 0x528860 → local server queue 0x529060 or socket wrapper [V2] |
| Client stream splitter; local packet enqueue | 0x528340; 0x5288C0 [V2] |
| Server send, compression and local routing | 0x528D40 → 0x4069C0 → Fog send 0x6C1930 [V2] |
| Compression / decompression | 0x4069C0 / 0x406A70 [V1] |
| Server initializer / Fog initializer | 0x529170 / 0x6C0D10 [V2] |
| S>C size reader / table | 0x529300 / 0x72E958, 181 × 4 bytes [V1] |
| C>S size reader / table | 0x529600 / 0x72EC30, 113 × 4 bytes [V1] |
| Client gameplay dispatcher / table | 0x45AF40 / 0x710F70, 175 × 12 bytes [V2] |
| Client system dispatcher | 0x457FC0, switch covering control IDs [V2] |
| Server queue drain / system dispatcher | 0x52AA70 / 0x53CE40 [V1, V2] |
| Server gameplay preprocessing / dispatcher | 0x53D120 / 0x54B550 [V1] |
| Server gameplay table | 0x6E2010, 103 × 8 bytes, indices 1..0x66 used [V1] |
| Open join version check / join / join act | 0x53CD50 / 0x52D490 / 0x52DBE0 [V1] |

Client table fields: primary handler +0, expected packet size +4, secondary
handler +8 (used by 0x45B1D0). There are 174 nonnull primary entries. Server
table fields: handler +0, currently unnamed field +4; 91 nonnull handlers.
Do not infer a packet-size field from its eight-byte stride. C>S 0x67..0x70
system commands use a separate switch, not that gameplay table. [V1, V2]

The original thread-entry labels 0x528120/0x528540 and host state 0x4470E0 were
not defined functions in the initial shared Ghidra database. Read-only
disassembly/callback references prove the entry addresses; indirect-targets and
net-winsock were notified so those paths can enter the lifting inventory.

## Battle.net, Warden and private realms

Separate three things: the D2GS major version, BNCS executable/version
verification, and anti-cheat. Sharing D2GS major version 14 does not satisfy
the other two.

The classic online service's documented support path is to patch the original
client to **1.14d**. Blizzard's support URL redirected to a largely empty support
shell during this research, so it is not fresh proof of current gateway policy.
The first-party project `d2-clientless` documents 1.14d online validation but
explicitly limits itself to a short session and does no anti-cheat work. Therefore
we use 1.14d as the online compatibility baseline, **not** as a claim that all
2026 gateways were tested or that any alternative executable is supported. [O1,
O2]

Blizzard Community Manager Marcoose announced classic-realm maintenance and a
ladder reset on June 12, 2026. This is primary evidence of 2026 service operation;
it does not specify accepted executable hashes or current Warden challenges.
[O5]

Blizzard's anti-cheating agreement describes scans of game RAM/code, attached
code and process information. Its EULA restricts unauthorized modifications and
protocol emulation/redirection and permits memory monitoring. The practical
inference is that native ARM64 code/layout cannot be assumed equivalent to the
original Windows executable under Warden-style checks. This remains a technical
and contractual obstacle even with correct gameplay packets. The timing and
current deployment of checks were not measured here; a successful brief join
would not prove sustained acceptance. Applicability to this private project and
distribution requires legal review, not an engineering assertion of permission.
[O2, O3, O4]

**PvPGN has explicit 1.14d version records.** Its current configuration contains
`D2XP_114D` and `D2DV_114D`, alongside a/b/c under IX86 version byte 0x0E.
This proves authentication configuration support, not that an arbitrary old
D2GS can run a 1.14d game correctly. PvPGN is GPL; no implementation code was
copied. Only configuration facts and documentation were inspected. [P2, P3]

PvPGN separates BNCS login/chat from MCP/d2cs: its realm configuration specifies
**6113** as the default MCP port. The combined `realmd` below uses a different
deployment model on 6112; do not call 6112 the universal realm endpoint. [P4, D2]

The MIT `d2-dedicated-server` project separately documents a 1.14d game server
and a `realmd` covering login/chat, character selection and create/join, with
game traffic on 4000 and realm traffic on 6112. It also offers older engines
and explicit protocol adaptation. Its Wine Windows hosting and modified Mac
i386 hosting are useful external oracle/reference options, **not native ARM64
components that this project can ship**. No deployment or compatibility run was
performed here. [D1, D2]

## Dissector and acceptance commands

`tools/net/dissect.py` is a stdlib-only passive parser of ordered stream exports
or classic PCAP. It handles IPv4 TCP reordering, retransmissions, one sequence
wrap, Ethernet/VLAN, Linux cooked and loopback/raw link types. It rejects gaps,
conflicting overlap, reused sessions, truncation and unsupported link protocols.
PCAPNG, IPv6, IPv4 fragmentation and custom Huffman negotiation are unsupported.
Checksums are not validated because local captures may contain offload artifacts.
Captures without SYN are marked; an absent SYN cannot prove no initial bytes
were lost. There is no live capture, connection or packet-injection feature.

With no Huffman table, compressed frames are reported as **opaque**, not silently
called decoded packets. With `--game-exe`, lengths are read privately from the
measured image; `--code-lengths` is for private/synthetic tables. Output omits
packet bodies, chat, character names and authentication material. A nonzero exit
means any earlier JSON output is only a partial parse.

```sh
nice -n 10 python3 -m unittest discover -s tests/net -v
nice -n 10 python3 tools/net/verify_image.py priv/game/1.14b/PC/Game.exe \
  --compare-114d priv/game/1.14d/Game.exe
python3 tools/net/dissect.py build/net-protocol/YOUR-RUN/loopback.pcap \
  --format pcap --game-exe priv/game/1.14b/PC/Game.exe
python3 tools/repo_guard.py tree
nice -n 10 make -j2 poc test runtime
```

For a fully synthetic runnable CLI example see `tools/net/README.md`. Unit tests
cover every fixed packet size and every split boundary, the documented variable
formats, independent synthetic Huffman vectors, frame boundaries, and PCAP/TCP
failure cases. They establish parser behavior, not acceptance by Diablo II.

Next real acceptance run: freeze image/MPQ hashes and isolated character saves;
record original b↔b, original b↔d, recomp b↔b, then iPhone↔macOS with both host
directions. Capture start through join, movement visible on both clients, combat,
item transfer, level/act change, leave/save and reconnect. Compare packet IDs,
sizes, transitions and final character/world outcomes. Keep captures and save
files under private `build/`/`priv/`; commit only measured facts. Coordinate with
boot-lead for game entry, net-winsock for native transport and apple-shell for
Local Network permission/lifecycle. These runs remain blocked on the fleet's
working native game host/join and an original-client control environment.

## Evidence and sources

**V1 — original 1.14b read-only analysis and image checks.** Commands actually
run: `ghidra-agent list_project_binaries`, `list_xrefs` on 0x72EC30, 0x72E958,
0x707778, and `decompile_function` on the mapped size/compression/join/dispatch
functions. Private outputs: `build/net-protocol/table-xrefs.json`,
`net-decompile-{1,7,8,9}.json`. The project reported analysis, code indexing and
string indexing complete. Reproduce targeted reads, saving outputs only in build:

```sh
~/.local/bin/ghidra-agent decompile_function \
  '{"binary_name":"/Game.exe-11e940","name_or_address":["0x529300","0x529600","0x53cd50","0x53ce40","0x54b550"],"include_xrefs":true}' \
  > build/net-protocol/YOUR-RUN/protocol-evidence.json
```

Run `list_project_binaries` again if the program name has changed. The
`verify_image.py` command independently verifies the documented packet sizes,
valid Huffman tree and handler-pointer section membership without Ghidra.
The observed comparison image at `priv/game/1.14d/Game.exe` has SHA256
`631066c1649c4ea9ffe48bf97e24c00bca1f7a6759c21150f1a79982589adaaf`;
the equality claim is specifically for this local image, not an unchecked
manifest entry or every regional executable.

**V2 — original control/transport paths.** Same read-only command family;
`build/net-protocol/net-decompile-{2,3,5,6,7,9,10,11}.json` and
`host-init-disasm.json`. For the latter, command actually run:
`ghidra-agent disassemble` with address 0x447080 and count 100.
Only semantic facts, names, addresses and packet sizes were promoted to this doc.

**V3/W1 — fleet socket owner.** Read
`docs/fleet/outbox/net-winsock.md`, entry “confirmed listener and client call
sites”; private evidence `build/net-winsock/ghidra-{socket-setup,call-paths}.json`.
Integration documentation: `docs/reversing/adapters/WINSOCK.md` when published.

Reference revisions verified with `git -C reference/NAME rev-parse HEAD`
(read-only, no git writes):

- **M1/M2/M3:** [D2MOO Client.cpp](https://github.com/ThePhrozenKeep/D2MOO/blob/5596f5cb6c5251a0a07c6637d26458b06099d516/source/D2Net/src/Client.cpp),
  [Server.cpp](https://github.com/ThePhrozenKeep/D2MOO/blob/5596f5cb6c5251a0a07c6637d26458b06099d516/source/D2Net/src/Server.cpp),
  [CCmd.cpp](https://github.com/ThePhrozenKeep/D2MOO/blob/5596f5cb6c5251a0a07c6637d26458b06099d516/source/D2Game/src/GAME/CCmd.cpp)
  and [packet structs](https://github.com/ThePhrozenKeep/D2MOO/blob/5596f5cb6c5251a0a07c6637d26458b06099d516/source/D2CommonDefinitions/include/D2PacketDef.h).
  MIT, 1.10f. Local revision `5596f5cb6c5251a0a07c6637d26458b06099d516`.
- **L1/L2:** [libd2 C>S facts](https://github.com/jaenster/libd2/blob/54340748a14327ea5e0b6326add2d0ad179fa3d1/packages/net/src/cs.zig),
  [S>C facts](https://github.com/jaenster/libd2/blob/54340748a14327ea5e0b6326add2d0ad179fa3d1/packages/net/src/sc.zig),
  [Huffman specification](https://github.com/jaenster/libd2/blob/54340748a14327ea5e0b6326add2d0ad179fa3d1/packages/util/src/huffman.zig).
  MIT source, 1.14d. Local revision `54340748a14327ea5e0b6326add2d0ad179fa3d1`.
  Original game tables embedded in reference sources were not copied into ours.
- **D1/D2:** [Mac TCP/IP host analysis](https://github.com/jaenster/d2-dedicated-server/blob/904b9d07499e772a6974f7931aaf2294a8c4c060/docs/mac-tcpip-host-path.md),
  [project modes](https://github.com/jaenster/d2-dedicated-server/blob/904b9d07499e772a6974f7931aaf2294a8c4c060/README.md),
  [D2Net implementation](https://github.com/jaenster/d2-dedicated-server/blob/904b9d07499e772a6974f7931aaf2294a8c4c060/packages/d2net/d2net.zig).
  MIT; local revision `904b9d07499e772a6974f7931aaf2294a8c4c060`.
- **P1:** [MephisTools framing](https://github.com/MephisTools/diablo2-protocol/blob/master/lib/utils/compression.js),
  inspected locally at `GetPacketSize`; subtracts one/two bytes from total frame
  length. MIT source, corroboration only; no compression tables copied.
- **P2/P3:** [PvPGN version configuration](https://github.com/pvpgn/pvpgn-server/blob/master/conf/versioncheck.json.in)
  and [version-check documentation](https://github.com/pvpgn/pvpgn-server/blob/master/docs/versioncheck.md),
  fetched 2026-10-07. Private fetched config:
  `build/net-protocol/pvpgn-versioncheck.txt`; JSON inspection printed the four
  1.14 patch records for each D2 product. Configuration may change after this date.
- **B1/B2:** BNETDocs [compression negotiation](https://bnetdocs.org/packet/245/d2gs-startlogon)
  and [protocol headers](https://bnetdocs.org/document/16/protocol-headers).
  Includes comments noting different deployed compression modes; obey greeting.
- **B3/B4/B5:** BNETDocs [join fields and version mapping](https://bnetdocs.org/packet/131/d2gs-gamelogon),
  [create-game fields](https://bnetdocs.org/packet/524/d2gs-gamecreate),
  [realm accept sequence](https://bnetdocs.org/document/28/diablo-ii-game-server-accept-sequence).
  Community research, cross-checked against the target where stated.
- **O1:** [Blizzard patch support URL](https://us.battle.net/support/en/article/13867),
  checked 2026-10-07; redirected and did not expose usable patch-policy text.
- **O2:** [d2-clientless author documentation](https://github.com/jaenster/d2-clientless/blob/main/README.md),
  checked 2026-10-07: 1.14d online test claim, short session limitation, and
  explicit exclusion of anti-cheat work. Independent project claim, not our test.
- **O3/O4:** Blizzard [anti-cheating agreement](https://www.blizzard.com/legal/cd5930c0-2784-420c-a23d-1e0d6ff8599b/anti-cheating-vereinbarung)
  and [EULA](https://www.blizzard.com/en-us/legal/simple/bfbbb648-bcc6-4b78-a5c7-e2fe20c135df/blizzard-end-user-license-agreement),
  checked 2026-10-07. These support the risk assessment, not a legal conclusion.
- **O5:** [Blizzard classic maintenance announcement](https://us.forums.blizzard.com/en/d2r/t/d2-classic-ladder-reset-and-maintenance-downtime/176666),
  June 12, 2026, checked 2026-10-07.
- **P4:** [PvPGN realm defaults](https://github.com/pvpgn/pvpgn-server/blob/9cd173f4e02ba3d9f8f15a67ca308b5eb78723e4/conf/realm.conf.in),
  inspected 2026-10-07; default 6113, configurable endpoint.
- **H1/H2:** [notaz author release](https://repo.openpandora.org/?app=package.diablo2&p=2&page=detail)
  and [firsthand tester post 14](https://pyra-handheld.com/boards/threads/diablo-2.76632/),
  both checked 2026-10-07. The linked video was not independently replayed here.
