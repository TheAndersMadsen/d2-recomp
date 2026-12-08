# REALM SLICE 2 — char surface + ticket reality (2026-10-15)

Second vertical slice of the realm-protocol multiplayer path, implementing
the "Next slice (proposal)" section of `docs/realm/SLICE1.md` in full — its
four items:

1. **Char surface** — .d2s blob storage + blob-derived metadata (adoption
   §6, §9 Q7); chars[]/charSelected.char become pinned-by-adoption; the
   skipped tests got real coverage.
2. **Ticket reality** — mint/validate across TWO OS processes over a real
   loopback lane (the wave-80 lane's Python-side analog; adoption §5.2's
   D2Net-join-boundary gate), replacing the harness's in-memory
   single-use ticket; expiry + the reconnect mapping (§9 Q2).
3. **dataHash policy** — table set/order over `excel_compile.c` output,
   hello gate wired into a hosting process (§9 Q9).
4. **dataProfile + client identity** — ours frozen; realm-side refusal UX
   confirmed.

Clean-room per `docs/LEGAL.md`: the format facts used are the ones THIS
tree already pins (`runtime/include/d2r/d2s.h`, `docs/research/formats.md`
§8, the offsets `tools/fleet/run_postmortem.py` verified against the oracle
`runtime/src/d2s.c` and real fleet saves). **No code or data was imported
from d2o/diablo.red/D2MOO/D2 Survivors.** Research-only round: no guest
boots, no run numbers consumed, `build/w82-run3/` untouched.

## What is implemented

| Module | Contents |
|---|---|
| `d2s_meta.py` | **NEW.** The shared .d2s header-metadata reader: strict validate (magic 0xAA55AA55, version 96, declared size == actual, rotate-left checksum — mirroring `d2r_d2s_verify`'s refusals) + `D2sMeta` (name/class/level, hardcore=0x04/died=0x08/expansion=0x20 status bits, created/saved). `synthetic_save()` builds 765-byte header-only carrier blobs from the documented facts for tests/harness — NOT game-loadable saves (no stats/skills/items bodies). This is the shared parser `run_postmortem.py` and `wp_check.py` can adopt later; no second decoder was written — the offsets now have one home. |
| `tickets.py` | **NEW.** Real ticket grants: `TicketGrant` bound to (game, account, char) with issued/ttl; 32-lowercase-hex opaque tokens (`secrets`, 16 bytes — URL-safe without percent-encoding); `TicketAuthority` (realm side: mint + deliver to the gameserver channel inside mint) and `TicketValidator` (the game boundary: unknown/expired/replay/wrong-game refusals, single-use consumption). `TicketRefused` subclasses `PermissionError` so harness rewinds stay uniform. |
| `wire.py` | **NEW.** `FramePort`: the framing layer over real loopback TCP sockets (clean-close = None between frames; truncated tail = `FramingError`; idle = `TimeoutError`), `TrafficLog`: one JSON object per frame per direction (dir/kind/bytes/hex-prefix/opcode) — the wave-80 per-call traffic-log precedent one level up, with contiguous `seq` from 0. `listen_local()` binds 127.0.0.1 only. |
| `dataprofile.py` | **NEW.** The frozen dataHash policy: FNV-1a-32 over the COMPILED .bin tables (excel_compile.c output) in `k_schemas[]` order — 36 registry entries, alphabetical with the three armor-alias entries (misc/weapons) appended, exactly as the C array pins them. `hash_corpus_dir()` computes (hash, profile) over a corpus directory; an incomplete corpus refuses AT THE SOURCE (`CorpusError`), never at hello. `PROFILE_POLICY = "compiled-bin-v1"`. |
| `hosting.py` | **NEW.** The realm as a HOSTING process (`python3 -m realm.hosting realm|gamehost`): the cross-process ticket lane over three loopback TCP connections, the wired hello gate, and the negative legs (see below). |
| `messages.py` | chars[]/charSelected.char elements pinned by ADOPTION §6 (`CHAR_ELEMENT_FIELDS`: name, cls, level, hardcore, expansion, ladder — `cls` validated against the 7 pinned class codes); `gameTicket.ticket` format pinned (32-hex, `TICKET_TOKEN_RE`); `hello.data` = OUR frozen dataProfile (`{"policy","tables","bytes"}`, policy string enforced). Samples updated; still 47 (socket, direction, opcode) rows. |
| `session.py` | hello sends the frozen zero-count dataProfile by default; client identity FROZEN as `d2recomp` (override knob kept for tests); new `create_char`/`delete_char` client requests (§1.7.3). |
| `loopback.py` | `CharRecord` holds the .d2s BLOB and derives its wire element via `d2s_meta` (a broken blob is refused at construction); createChar builds a carrier blob from the request flags and deleteChar removes it (convertChar deferred, §9 Q7); ticket mint/validate routed through `tickets.py` (co-located delivery = direct call; `ticket_deliver` overrides for the hosted topology); game welcome `cls` now derives from the ticket's selected character's blob (no longer a literal); injectable `clock` for deterministic expiry tests. |

Tests: `tests/realm/{d2s_meta,tickets,wire,dataprofile,twoprocess}_test.py`
NEW + slice-1 suites updated. Stdlib `unittest`, glm_wave2 style, runnable
standalone, via `python3 -m unittest discover -s tests/realm -p
"*_test.py"`; `*_test.py` remains a default pytest collection pattern
(pytest is not installed in this environment — slice 1 verified that
runner; the naming is unchanged).

**Count at slice close: 177 passed + 3 skipped (180 total), 0 failures.**
Per-suite: d2s_meta 13; datahash 8; dataprofile 8; framing 16+1 skip;
loopback 26; messages 40+1 skip; session 26; snapshot 19+1 skip; tickets
12; twoprocess 1; wire 8. Every pinned opcode row still round-trips
encode → JSON wire → decode (one subTest per registry row).

## The cross-process ticket flow (proposal item 2)

`tests/realm/twoprocess_test.py` spawns P1 (`realm`) and P2 (`gamehost`)
as separate OS processes wired by three real loopback TCP connections:

    P1 "realm"                          P2 "gamehost"
    realm socket <------------+--------- client RealmSession walk
    (hello GATE, §1.7.1)      |         hello -> login -> select ->
                              |         createGame -> gameTicket
    gameserver lane <---------+--------- {"lane":"host"} registration;
    (server-private)          |         {"lane":"ticket"} deliveries feed
                              |         P2's TicketValidator
                              |
                              |         game socket: the client resolves
                              |         messages.game_socket_url() and
                              |         presents ?ticket=<token> against
                              |         P2's own listener

* **Ordering guarantee** (ADOPTION §5.2): `authority.mint` delivers the
  grant on the lane BEFORE the client's gameTicket reply leaves P1 — a
  presentation can never outrun the delivery that authorizes it. The
  token minted in P1 reaches P2 ONLY via the lane; a minted-but-undelivered
  token is indistinguishable from a forgery at the boundary (unit-tested).
* **The boundary**: P2's game server validates BEFORE anything else
  crosses (ADOPTION §5.2's join-boundary gate). Proven in-process: the
  real token is admitted (client machine reaches IN_GAME on the pinned
  welcome `{you, game, cls, seed}`); a forged token and a replayed one are
  refused with machine-readable reasons (`unknown` / `replay`).
* **Expiry** (§9 Q2): TTL from mint (`tickets.TICKET_TTL_S = 60`, ours —
  the spec pins none); expired-on-first-use refused at the boundary
  (`reason: "expired"`), deterministically clock-tested in the harness.
* **Reconnect mapping** (§9 Q2, our adopted answer): EVERY join — first or
  reconnect — mints a FRESH ticket (d2o's refetch rule, ADOPTION §5.4);
  consumed tokens refuse replay; the realm remembers membership via the
  registry. D2's own rejoin/ghost flow is corpus-side and untouched.
* **Traffic logs**: both processes keep wave-80-style JSONL frame logs
  (contiguous seq; the gameTicket opcode visible on the wire; the lane
  delivery named) — the TCPIP_SESSION.md precedent.
* The realm↔gameserver channel is OUR design (§9 Q2 left it open): a
  server-private framing lane, frames `{"lane":"host", game}` →
  `{"lane":"hosted"}`, then per mint `{"lane":"ticket", grant, cls, game,
  seed}` (the welcome context, since cls is blob-derived realm-side).
  Lane frames are NOT opcodes in the client registry.
* The game-socket presentation stands in for the WebSocket handshake's
  `?ticket=` query: the client resolves the pinned URL form and sends
  `{"t":"open", ticket}` as the connection's first frame. Still our
  framing shim (§9 Q13); no WS endpoint is chartered.

## Char surface (proposal item 1)

Chars are .d2s BLOBS (ADOPTION §6 — the compatibility differentiator
BUNDLES §1.8 item 7 documents from the negative side). The blob is the
character; the wire element is derived FROM it:

```json
{"name": "chara", "cls": "pal", "level": 1,
 "hardcore": false, "expansion": true, "ladder": false}
```

* Derived from the blob: name (16 B @0x14), class (0 Amazon..6 Assassin
  @0x28; wire codes `ama sor nec pal bar dru ass`), level (@0x2B),
  hardcore (status bit2), expansion (status bit5), died (bit3, server-side
  only). Provenance: `d2s.h`, `formats.md` §8, run_postmortem's
  oracle-verified offsets — one home now (`d2s_meta.py`).
* Not derivable: `ladder` — NO .d2s status bit is pinned anywhere in this
  tree, so it travels as the realm-side creation-intent flag (the pinned
  createChar request carries it). TODO §9 Q7 stands for the bit itself.
* `convertChar` is deferred (§9 Q7: status-flag rewrite semantics need
  verification; the checksum-rewrite machinery exists in d2s.c).
* Synthetic-carrier honesty: harness/test blobs are header-only carriers
  from the documented facts — explicitly NOT game-loadable saves; real
  blobs come from the game's own writer. No Blizzard bytes in tracked
  files (`.d2s` is repo-guard-blocked anyway).
* The blob is validated strictly on intake (magic/version/size/checksum) —
  the realm only ever stores files the game's own verify shape accepts.

## dataHash policy + dataProfile + identity (proposal items 3+4)

* **Policy** (§9 Q9): hash the COMPILED corpus (what the game consumes,
  not .txt formatting), tables = the 36 `k_schemas[]` entries in array
  order, hash = FNV-1a-32 over their concatenation (slice 1's `data_hash`,
  now with the call-site policy finally pinned). A hosting process
  computes it with `hash_corpus_dir()`; a partial corpus refuses at the
  source. Changing table set/order/source changes `PROFILE_POLICY`.
* **The gate is real**: P1's hello check uses the policy hash over its
  corpus; P2 computes the same over its side. The negative leg — a
  different corpus — is answered `dataMismatch` and the client machine
  dies FAILED, proven across the real socket.
* **dataProfile** (§9 Q9/§1.4): ours is `{"policy": "compiled-bin-v1",
  "tables": N, "bytes": M}` — informational (the gate is hash equality;
  the profile makes a mismatch diagnosable), schema-enforced at the
  envelope layer.
* **Client identity**: frozen `"d2recomp"` (session.py; d2o sends the
  documented `"d2web"`).
* **Refusal UX** (§9 Q9): hash mismatch → `dataMismatch` error envelope →
  session FAILED (connect-stage errors are fatal, slice-1 machine rule).
  The fix is an OPERATOR action — recompile against the realm's MPQ set
  until the hashes agree; that is the import-prompt analog, and there is
  deliberately no in-product import flow at this slice.

## Pinned vs TODO (delta from SLICE1.md)

**Newly pinned (adoption-level, under test):** the chars/charSelected
element schema (ADOPTION §6) incl. the 7 class codes; the ticket token
format (32-hex) + single-use + TTL + fresh-per-join refetch (§9 Q2
answers); the realm↔gameserver lane shapes; the dataHash table
set/order/source (`compiled-bin-v1`); the hello.data dataProfile schema;
the client identity `d2recomp`; the .d2s header metadata reader and its
status-bit semantics.

**Still TODO (unchanged honesty):**

| Where | Field | Note |
|---|---|---|
| framing | carrier header (kind @+0, u32 LE len @+1..4) | our WS shim; replaced when a network endpoint is chartered (§9 Q13) — the TCP lane rides it as-is |
| snapshot | record byte +15; hp rounding; subtile fractions | §9 Q1/Q5 |
| messages | realm `welcome` payload | "'held as the connect() result" — content unpinned |
| messages | `channel`/`channels`/`ladder`/presence-push payloads; game-socket error codes; `badCredentials`-family codes | only `dataMismatch`/`serverBusy` named |
| messages | client→server game commands | §1.7.4 open-set verbs, no pinned envelope |
| d2s_meta | the ladder bit in the .d2s status byte; `convertChar` rewrite | §9 Q7 — verification owed |
| session | hello.client for OTHER clients | ours is frozen; the override knob remains |
| hosting | registry `host` address routing | the lane records hosting, but GameEntry.host is still the co-located literal — real address routing belongs with the D2Net join boundary (Track A) |
| tickets | TICKET_TTL_S value | ours (60 s); revisit with real RTT data |

## Un-skipped tests ledger

Slice 1 closed at 115 passed + 6 skipped. Slice 2:

* `messages_test.test_chars_element_schema` → real coverage
  (`AdoptionPinnedFieldTests`: element shape, class-code validation,
  required keys — plus the harness's blob lifecycle tests).
* `messages_test.test_ticket_token_format` → real coverage (32-hex
  acceptance + six rejected shapes; the harness asserts tokens on the
  wire).
* `messages_test.test_hello_data_profile_content` → real coverage (our
  frozen profile schema + policy-string enforcement + missing-key
  rejection).
* Still skipped (3): framing carrier-header layout (our shim, §9 Q13),
  snapshot record +15 (§9 Q1), realm welcome payload (§1.7.1).

## Not in slice 2 (the honest boundaries)

No WebSocket endpoint (the TCP lane is the framing shim over loopback —
containment question still §9 Q13); no account store/scrypt (§7);
`convertChar`; game-socket client commands; snapshot encoder over live
game state (Track A pins); presence/chat/ladder payloads; the login queue
(machine branch is under test, slice-1 note stands); scale-out topology —
the lane proves ONE realm and ONE game host; per-game headless processes
(§9 Q3) need the hosting questions answered first.

## Next slice (proposal)

1. **dataProfile tightening**: pin the MPQ-set/version fields of the
   dataProfile and the 1.14b-meets-1.14d policy (refuse-by-default is
   wired; decide the upgrade path), and hash a REAL compiled corpus
   (excel_compile output from a run lane) end-to-end.
2. **Membership heartbeat**: extend the realm↔gameserver lane with the
   membership/heartbeat report (§9 Q10) so the registry's `players` count
   and the InGame presence bit come from the hosting process instead of
   the mint-time increment.
3. **The join boundary meets D2Net**: design the host-side gate at the
   wave-80 winsock lane (adoption §5.2's real target) — ticket check
   refusing a guest's join BEFORE D2Game sees it, with the close-code
   semantics (4005/1006) attached to the quiescing teardown.
4. **convertChar + ladder verification**: verify the status-flag
   semantics (§9 Q7) against the oracle, then ship convertChar as a
   checksummed blob rewrite.

## Reproduction (repository root)

```sh
python3 -m unittest discover -s tests/realm -p "*_test.py"   # 177+3 skip
python3 tests/realm/twoprocess_test.py                       # the lane, alone
for m in datahash dataprofile d2s_meta tickets framing snapshot \
         messages session loopback wire; do
  (cd tools && python3 -m realm.$m); done                    # self-checks
python3 tools/repo_guard.py tree                             # clean
```
