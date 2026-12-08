# REALM SLICE 3 — dataProfile tightening + membership heartbeat + the D2Net join design (2026-10-15)

Third vertical slice of the realm-protocol multiplayer path, implementing
the "Next slice (proposal)" items 1-3 of `docs/realm/SLICE2.md` in full:

1. **dataProfile tightening** — the MPQ-set/version fields pinned, the
   1.14b-meets-1.14d policy decided (refuse-by-default; the upgrade path
   is the operator recompile the refusal names), and a compiled corpus
   hashed END-TO-END — a real excel_compile output when a run lane left
   one on the machine, else a synthetic fixture MARKED in its bytes.
2. **Membership heartbeat** — the realm↔gameserver lane gained the
   membership/heartbeat report (adoption §9 Q10): the registry's
   `players` count and the InGame presence bit (§1.7.3) now come from the
   hosting process's boundary instead of the mint-time increment.
3. **The join boundary meets D2Net** — `docs/realm/D2NET_JOIN.md` (the
   host-side gate design at the wave-80 winsock lane, adoption §5.2's
   real target) plus the skeleton gate (`d2net_join.py`) hooked into the
   loopback harness. Full winsock-lane integration is a later slice.

Item 4 (convertChar + ladder verification, §9 Q7) was NOT in this slice's
scope and stays deferred.

Clean-room per `docs/LEGAL.md`: the packet facts cited are the ones THIS
tree pins (TCPIP_SESSION.md's dissected wave-80 session; the excel_compile
registry). **No code or data was imported from d2o/diablo.red/D2MOO/
D2 Survivors.** Research-only round: no guest boots, no run numbers
consumed, `build/w82-run3/` untouched.

## What is implemented

| Module | Contents |
|---|---|
| `dataprofile.py` | **Tightened.** The frozen dataProfile gained the MPQ-set/version fields ADOPTION §6 owed: `{"policy","tables","bytes","mpq","version"}` with `PROFILE_MPQ_SET="lod-114d"`, `PROFILE_VERSION="1.14d"` (the canonical deployment — the 1.14d product target, PROVENANCE_114D's manifests; a deployment compiled from another set overrides at the call site). `VERSION_POLICY="refuse-by-default"` — the 1.14b-meets-1.14d decision. `mismatch_leg()` is the full profile gate (hash → policy → mpq → version, first failure wins; unreadable fields fail their leg); `gate_refusal()` renders the pinned `dataMismatch` refusal with the realm's mpq/version NAMED — the operator's recompile target, the import-prompt analog. There is no in-product upgrade. Corpus reality: `find_real_corpus()` probes the run-lane artifact paths where excel_compile output lands (its harness's BINS_DIR/OUT_DIR — read-only, in order) and returns a complete real corpus or None; `fixture_corpus()` builds the stand-in — 36 .bin tables whose every file opens with `FIXTURE_MARKER` ("synthetic fixture corpus - NOT game data"), deterministic per tag. |
| `membership.py` | **NEW.** The §9-Q10 report, our schema: lane frame `{"lane":"membership", game, seq, members:[{account,char}...]}` — FULL STATE from the hosting boundary (idempotent truth; a lost frame self-heals on the next), answered by `{"lane":"membership-ack", game, seq, players}` (the registry's mirror, closing the loop). `MembershipReporter` (host side): `join`/`leave` report admissions/departures the boundary OBSERVED (ticket validated + welcome sent — never a mint), `beat` re-reports on the heartbeat cadence; seq is per-game monotonic; thread-safe (the boundary thread mutates while a heartbeat thread beats); account-keyed — one live char per account, a same-account rejoin replaces the char in place (reconnect self-healing). `MembershipBoard` (realm side): applies in seq order (duplicate/late seq = `stale`, ignored not errored), mirrors the count into the registry via `on_apply`, and manages the InGame bit (`PRESENCE_IN_GAME`) — set on join, cleared on leave, other bits untouched. Cadence ours (§9 pins none): `HEARTBEAT_INTERVAL_S=5`, stale after `HEARTBEAT_STALE_S=15` (three missed beats) — REPORTED (`stale()`), not acted on: eviction belongs to §9 Q3's scale-out question. |
| `d2net_join.py` | **NEW (skeleton).** The D2Net join-boundary gate per the design doc: `JoinRequest` (token, peer, 0x68 join-info facts; `from_presentation` fills the wave-80-pinned `game_version 14`), `JoinDecision` (admitted/reason/grant), `D2NetJoinGate.evaluate` — join-info shape first (new gate-only reason `bad-join-info`), then the SAME `TicketValidator` (unknown/expired/replay/wrong-game passthrough; single-use stays in the one validator). Documented constants `D2NET_JOIN_OPCODE=0x68`, `D2NET_CREATE_OPCODE=0x67`. The 0x68 byte-level parse at the winsock intercept is the later slice (D2NET_JOIN.md §7). |
| `loopback.py` | **Wired.** (a) The hello gate is the FULL profile gate — `mismatch_leg` + `gate_refusal`, so a version/mpq mismatch refuses with the recompile target named. (b) The mint NO LONGER touches `entry.players` (createGame starts at 0; a minted ticket is a promise, not a member) — `open_game_socket` binds the co-located host reporter to the grant's game and REPORTS the admission; `close_game` reports the leave. The registry count and presence follow the boundary's word; lane reports land in the `transcript` (the wave-80 traffic-log precedent, tag `"lane"`). (c) `join_gate=` installs the D2Net gate at the game boundary (`_admit`: gate first, bare validator unchanged when None); `co_located_host=False` builds a PURE realm for the hosted topology. |
| `hosting.py` | **Wired.** P1 (realm): `co_located_host=False`; its serve loop now pumps the lane — membership reports apply to the board (registry mirror via `on_apply`) and an applied report is ACKED with what the registry now holds. P2 (gamehost): the boundary is the membership SOURCE — `GameHost` reports join on admission and leave on disconnect; reports/heartbeats queue through `read_lane`, the lane port's ONE owner thread (FramePort is single-threaded; the traffic log's seq stays contiguous no matter which thread reported), and the loop drains-until-empty AFTER shutdown so a report queued up to the last moment still crosses. Membership acks are recorded; the status JSON gained `registry_acks`/`registry_players_seen` — the closed loop proving the count crossed the process split. `--beat-interval` bounds the test (the pinned default is the constant). |
| `messages.py` | `DATA_PROFILE_KEYS` grew to the frozen five (`mpq`, `version`); hello validation requires both as non-empty strings. Still 47 (socket, direction, opcode) rows — membership/d2net frames are SERVER-PRIVATE lane frames, never client-registry opcodes (asserted). |

Tests: `tests/realm/{membership,d2net_join}_test.py` NEW; `dataprofile_test`
gained the pin/gate/corpus-reality suites; `loopback_test` gained the
membership-from-boundary suite and the version/mpq gate legs;
`twoprocess_test` asserts the membership loop on the real lane.
Stdlib `unittest`, `*_test.py` collection pattern, unchanged runners.

**Count at slice close: 225 passed + 4 skipped (229 total), 0 failures.**
Per-suite: d2net_join 14; d2s_meta 13; datahash 8; dataprofile 17+1 skip;
framing 16+1 skip; loopback 33; membership 18; messages 40+1 skip;
session 26; snapshot 19+1 skip; tickets 12; twoprocess 1; wire 8. Every
pinned opcode row still round-trips encode → JSON wire → decode.

## The dataProfile decision (proposal item 1)

* **Fields** (ADOPTION §6's "the dataProfile naming the MPQ set +
  version", finally pinned): `mpq` = the MPQ-set identity the corpus was
  compiled from; `version` = the patch_d2 version that set pins. The
  canonical deployment's values are the 1.14d product target
  (`lod-114d` / `1.14d`); they move WITH a deployment, never silently.
* **The 1.14b-meets-1.14d policy** (`VERSION_POLICY`): refuse by default.
  Hash equality would refuse it anyway (different sources → different
  .bin bytes); the identity legs are belt and braces — a profile that
  NAMES a foreign set can never ride a coincidental hash match, and an
  old client that sends no mpq/version fails its leg (the realm refuses
  what it cannot read).
* **The upgrade path is deliberately operator-shaped**: the refusal names
  the realm's corpus on screen (`gate_refusal`) → the operator recompiles
  the client corpus against the realm's MPQ set (the excel_compile
  pipeline) → hash and profile agree → admission. No auto-upgrade, no
  import flow, no negotiation; a realm that moves MPQ sets fails every
  stale client CLOSED (the RECOMP_STATE provenance caveat, made into a
  gate).
* **The corpus is real end-to-end, honestly**: `find_real_corpus()` probes
  the artifact paths excel_compile's acceptance harness writes
  (`build/glm2-txtbin/acceptance-run`, then `build/glm2-txt-bin/
  run-001/bins`) and hashes the first COMPLETE one. On this box no run
  lane has left a corpus (the build trees were cleaned per the storage
  policy), so the end-to-end path runs on the MARKED fixture — every
  fixture byte self-identifies as synthetic, and committing real compiled
  tables would violate the no-Blizzard-bytes rule anyway. The real-corpus
  test ships `skipUnless(find_real_corpus())`: plant a run lane's output
  at the artifact paths and it hashes through the gate unmodified.

## The membership heartbeat (proposal item 2)

Registry truth moved from the mint to the boundary:

* **Before (slice 2):** `createGame` incremented `players` at mint — the
  realm guessing; a minted-but-never-admitted ticket counted.
* **Now (slice 3):** the mint touches nothing. The hosting boundary
  reports the admission after the welcome is sent; the realm applies the
  report (players → 1, InGame bit set) and acks with what the registry
  holds. `close_game` reports the leave (players → 0, bit cleared).
* **Cross-process proof** (`twoprocess_test.py`): P2's boundary reports
  over the lane; P1's registry mirrors it and acks; P2 records the acks —
  the test asserts `1 in registry_players_seen`, a count only the
  BOUNDARY could know (the mint in P1 wrote zero). The membership frames
  are visible in both lane traffic logs (`membership`, `membership-ack`
  opcodes), seq contiguous per the wave-80 precedent.
* **Shape**: full-state reports (not deltas) — idempotent, self-healing,
  trivially testable; seq-ordered application with stale-seq rejection;
  cadence 5 s beats / 15 s stale, ours, constants in one place. Stale
  views are REPORTED, not evicted (scale-out is §9 Q3, still open).

## The D2Net join boundary (proposal item 3)

`docs/realm/D2NET_JOIN.md` is the design: the gate lives at the wave-80
host's accept/first-packet layer (the intercept the winsock adapters
already own), reads the 0x68 join packet's facts (game_version 14 — the
dissected wave-80 pin), validates the ticket through the one validator,
and closes a refused join before D2Game ever sees the peer. Pre-join
refusal carries no close code (never a session); teardown codes 4005/1006
map onto the quiescing teardown's truth. The slice-3 skeleton pins the
semantics and proves the harness hook (`join_gate=`: same walk admitted;
forged/replayed/wrong-version refused before any join state; a refused
join never reports membership). The owed integration — the real 0x68 byte
parse, the lane-side presentation carrier, close-code emission through the
real shim, `GameEntry.host` address routing — is written down in
D2NET_JOIN.md §7 so the next slice starts from a list, not a question.

## Pinned vs TODO (delta from SLICE2.md)

**Newly pinned (adoption-level, under test):** the dataProfile's
mpq/version fields and their canonical values; the 1.14b-meets-1.14d
refuse-by-default policy and the operator-recompile upgrade path; the
membership/heartbeat report schema, seq rule, ack, cadence (5 s/15 s),
and account-keyed membership; the registry count + InGame bit as the
HOST's word; the D2Net gate's interface, check order, reason vocabulary
(+ `bad-join-info`), and 0x67/0x68/game-version-14 packet constants; the
corpus-fixture marking convention.

**Still TODO (unchanged honesty):**

| Where | Field | Note |
|---|---|---|
| framing | carrier header (kind @+0, u32 LE len @+1..4) | our WS shim; replaced when a network endpoint is chartered (§9 Q13) |
| snapshot | record byte +15; hp rounding; subtile fractions | §9 Q1/Q5 |
| messages | realm `welcome` payload | "'held as the connect() result" — content unpinned |
| messages | `channel`/`channels`/`ladder`/presence-push payloads; game-socket error codes; `badCredentials`-family codes | only `dataMismatch`/`serverBusy` named |
| messages | client→server game commands | §1.7.4 open-set verbs, no pinned envelope |
| d2s_meta | the ladder bit in the .d2s status byte; `convertChar` rewrite | §9 Q7 — SLICE2 proposal item 4, not in this slice |
| session | hello.client for OTHER clients | ours is frozen; the override knob remains |
| hosting | registry `host` address routing | unblocked by D2NET_JOIN.md §7 item 2 — the next slice's list |
| membership | stale-view eviction | reported, not acted on (§9 Q3's scale-out question) |
| tickets | TICKET_TTL_S value | ours (60 s); revisit with real RTT data |
| d2net_join | the real 0x68 byte parse + lane presentation carrier + close-code emission | D2NET_JOIN.md §7, the next slice's items 1-3 |

## Test ledger

Slice 2 closed at 177 passed + 3 skipped. Slice 3:

* NEW suites: `membership_test` (18: wire round-trip + 9 malformed
  refusals, reporter seq/thread-safety, board apply/stale/presence/ack/
  staleness, lane-kinds-never-opcodes), `d2net_join_test` (14: constants,
  gate order/short-circuits, reason passthrough, harness hook).
* `dataprofile_test` +9 (pins, gate legs, refusal target, fixture
  marking/determinism, real-corpus finder, fixture end-to-end through the
  hello gate; +1 conditional skip for the REAL corpus, absent on this
  box).
* `loopback_test` +5 (mint no longer increments; admission/leave move the
  registry and the bit; heartbeat lane frames; two-member report; hello
  version/mpq legs refuse with the target named).
* `twoprocess_test` asserts the membership loop on the real lane
  (registry acks + lane-log opcodes).
* Skipped (4): the three slice-2 TODOs (framing carrier header, snapshot
  +15, realm welcome payload) + the real-corpus end-to-end when no run
  lane artifact exists.

## Not in slice 3 (the honest boundaries)

No winsock-lane integration of the gate (D2NET_JOIN.md §7's list);
`convertChar`/ladder verification (the SLICE2 proposal's item 4 — verify
against the oracle first); presence PUSH to clients (`userUpdate` emission
— the board holds the flags, the lobby wire surface is a later slice);
multi-game hosting (one reporter per game exists; the harness serves one);
scale-out/stale eviction (§9 Q3); no WebSocket endpoint, no account store
(§7), no game-socket client commands — all unchanged from slice 2.

## Reproduction (repository root)

```sh
python3 -m unittest discover -s tests/realm -p "*_test.py"   # 225+4 skip
python3 tests/realm/twoprocess_test.py                       # the lane, alone
for m in datahash dataprofile d2s_meta tickets framing snapshot \
         messages session loopback wire membership d2net_join; do
  (cd tools && python3 -m realm.$m); done                    # self-checks
python3 tools/repo_guard.py tree                             # clean
```
