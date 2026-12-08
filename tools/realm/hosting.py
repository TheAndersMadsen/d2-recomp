#!/usr/bin/env python3
"""hosting.py — the realm as a HOSTING process (realm slice 2).

The slice-2 proposal's items 2+3 landed here: the ticket flow crosses TWO
real OS processes over loopback TCP (the wave-80 lane's Python-side analog —
plain stream sockets on 127.0.0.1, the containment domain
`D2R_WINSOCK_ALLOW` already scopes; TCPIP_SESSION.md), and the hello gate
is enforced by the hosting realm with the dataHash computed under the
frozen policy (dataprofile.py) — dataMismatch on mismatch, §1.7.1.

Topology (ADOPTION §9 Q2's realm↔gameserver channel, our design):

    P1 "realm"                          P2 "gamehost"
    -----------------------             -----------------------------
    realm socket <------------+--------- client RealmSession walk
    (protocol, gated)         |         (hello -> login -> select ->
                              |          createGame -> gameTicket)
    gameserver lane <---------+--------- {"lane":"host"} registration
    (server-private; the      |         {"lane":"ticket"} deliveries ->
    grant crosses processes   |         TicketValidator (the boundary)
    ONLY here)                |
                              |         game socket <--- the client opens
    (P1 never sees a ticket   |         ?ticket=<token> against P2's own
    again after delivery)     |         listener; validation happens HERE

    Ticket ordering: the realm delivers the grant on the lane BEFORE the
    client's gameTicket reply leaves (authority.mint delivers first), so a
    presentation can never outrun the delivery that authorizes it — the
    §5.2 boundary holds across the process split.

    Slice 7: the lane hosts EVERY boundary — `--hosts N` registrations
    (one per game, sequential, before any client traffic) on the ONE
    listener; each mint routes to its OWN game's port, and every
    boundary's membership reports feed the ONE registry (the gatehost
    processes of slice 4+6 are the second-registrant shape).

Wire shapes on the lane (server-private, never opcodes in the client
registry): {"lane":"host", game} -> {"lane":"hosted"}; then per mint
{"lane":"ticket", grant, cls, game, seed} — the welcome context the game
server answers §1.7.4 with (cls is blob-derived realm-side); and per
slice 3 (§9 Q10) the membership direction, host->realm: full-state
{"lane":"membership", game, seq, members:[...]} reports + heartbeats from
the boundary that admitted the peers, acked with
{"lane":"membership-ack", game, seq, players} — the registry's players
count and the InGame presence bit are the HOST's word now (membership.py).

The game-socket presentation stands in for the WebSocket handshake's
?ticket= query (§1.7.4; our carrier is the framing shim, ADOPTION §9 Q13):
the client resolves the pinned URL with messages.game_socket_url() and
sends {"t":"open", ticket} as the connection's first frame; the game server
validates it BEFORE anything else crosses.

Run:  python3 -m realm.hosting realm   --realm-log L --lane-log L
                                      [--corpus-dir DIR] [--account N ...]
      python3 -m realm.hosting gamehost --realm-port P --lane-port P
                                       --game-log L --lane-log L
                                       --gameserver-log L --corpus-dir DIR
                                       --corpus-mismatch-dir DIR
                                       [--beat-interval S]
Both exit 0 on success; gamehost prints one JSON status line on stdout.
Stdlib only; no imports from any d2o artifact (clean-room, docs/LEGAL.md).
"""
from __future__ import annotations

import argparse
import json
import queue
import socket
import sys
import threading
import time
from pathlib import Path
from urllib.parse import parse_qs, urlsplit

from . import membership, tickets
from .dataprofile import hash_corpus_dir
from .framing import FRAME_KIND_TEXT, Frame
from .loopback import LoopbackRealm
from .messages import (GAME, S2C, encode_message, error_rejects,
                       game_socket_url)
from .session import RealmSession, SessionState
from .wire import FramePort, TrafficLog, listen_local

SOCKET_TIMEOUT = 15.0     # per-frame budget; the test harness bounds overall
IDLE_POLL_S = 0.05        # shim poll quantum
LANE_POLL_S = 0.1         # lane-owner poll: keeps the report queue draining


# ---------------------------------------------------------------------------
# P1: the realm process
# ---------------------------------------------------------------------------

class _SocketEnd:
    """Adapts one FramePort to the `_End` surface LoopbackRealm's wire
    expects (recv_frames/send_frame/open), so the in-memory harness serves
    a REAL socket unchanged."""

    def __init__(self, port: FramePort) -> None:
        self.port = port
        self.open = True

    def recv_frames(self) -> list[Frame]:
        if not self.open:
            return []
        try:
            frame = self.port.recv_frame(timeout=IDLE_POLL_S)
        except TimeoutError:
            return []
        except (ConnectionError, OSError, ValueError):
            self.open = False
            return []
        if frame is None:
            self.open = False
            return []
        return [frame]

    def send_frame(self, frame: Frame) -> None:
        if not self.open:
            raise ConnectionError("realm client left")
        self.port.send_frame(frame)

    def close(self) -> None:
        self.open = False
        self.port.close()


def run_realm_process(args: argparse.Namespace) -> int:
    lane_log = TrafficLog(args.lane_log)
    lane_ports: dict[str, FramePort] = {}   # game -> its boundary's lane

    def deliver(grant: tickets.TicketGrant) -> None:
        """realm↔gameserver channel, cross-process form: the grant plus the
        welcome context (cls from the character's own blob, the game entry,
        the seed). Called inside authority.mint, so the grant reaches the
        game boundary BEFORE the client's gameTicket reply leaves.

        Slice 7 routing: with SEVERAL registrations the delivery goes to
        the grant's OWN game's boundary (a g1 mint reaches g1's validator
        ONLY — no other process ever holds it, so a cross-game
        presentation is `unknown` there). With the single-boundary
        topology (the slice-2 default) that one boundary is the lane's
        only addressee: every mint feeds it, and an off-game grant is
        THAT gate's `wrong-game` refusal — the boundary's vocabulary
        keeps its teeth (the slice-4 fault leg pins it)."""
        char_meta = next(c.meta for c in realm.chars[grant.account]
                         if c.name == grant.char)
        port = lane_ports.get(grant.game)
        if port is None and len(lane_ports) == 1:
            port = next(iter(lane_ports.values()))
        if port is None:
            raise RuntimeError(
                f"no lane host registered for game {grant.game!r}: the "
                f"mint has nowhere to be delivered (register a boundary "
                f"for every hosted game)")
        port.send_frame(Frame.from_json({
            "lane": "ticket", "grant": grant.to_wire(),
            "cls": char_meta.class_code,
            "game": realm.games[grant.game].envelope(),
            "seed": realm.seed}))
    # A PURE realm: the host is ANOTHER process (P2), so no co-located
    # reporter is wired — membership crosses the lane like tickets do.
    # Slice 4: the mint budget is a CLI knob (the expiry fault legs run a
    # short one; the pinned default is tickets.TICKET_TTL_S).
    realm = LoopbackRealm(ticket_deliver=deliver, co_located_host=False,
                          ticket_ttl=args.ticket_ttl)
    realm.add_account(args.account, args.password, (args.char,))
    if args.corpus_dir:
        # The hosting process gates hello with the REAL policy hash over
        # its compiled corpus (dataprofile.py; slice-2 proposal item 3).
        realm.data_hash, realm.data_profile = \
            hash_corpus_dir(args.corpus_dir)

    def pump_lanes() -> None:
        """Inbound lane traffic from EVERY registered boundary (slice 7):
        each host's membership/heartbeat reports move the registry's
        players count and InGame bit; an applied report is acked on the
        SAME port. One owner thread — the realm's serve loop owns every
        lane port, as it owned the single port before — so the shared
        traffic log's seq stays contiguous and deliveries never
        interleave with acks mid-frame."""
        for game, port in list(lane_ports.items()):
            try:
                frame = port.recv_frame(timeout=IDLE_POLL_S)
            except TimeoutError:
                continue
            except (ConnectionError, OSError, ValueError):
                continue      # a boundary died; the realm serves the rest
            if frame is None:
                continue      # lane EOF: that game is unhosted now
            try:
                msg = frame.json()
                report = membership.MembershipReport.from_wire(msg)
            except (ValueError, membership.MembershipError):
                continue
            outcome = realm.membership.apply(report)
            if outcome["applied"]:
                port.send_frame(Frame.from_json(
                    realm.membership.ack(report)))

    realm_log = TrafficLog(args.realm_log)
    lane_listener = listen_local()
    realm_listener = listen_local()

    ports = {"realm_port": realm_listener.getsockname()[1],
             "lane_port": lane_listener.getsockname()[1]}
    print(json.dumps(ports), flush=True)

    # The lane first: EVERY hosting boundary registers (slice 7's --hosts
    # slots; the default 1 is the slice-2 topology), synchronously, before
    # any client traffic (a grant must have somewhere to be delivered).
    for _slot in range(args.hosts):
        lane_conn, _ = lane_listener.accept()
        port = FramePort(lane_conn, logger=lane_log)
        host_hello = port.recv_frame(SOCKET_TIMEOUT).json()
        if host_hello.get("lane") != "host":
            print(json.dumps({"ok": False, "where": "lane",
                              "error": f"expected lane host, got "
                                       f"{host_hello}"}),
                  flush=True)
            return 1
        game = host_hello.get("game")
        if game in lane_ports:
            print(json.dumps({"ok": False, "where": "lane",
                              "error": f"game {game!r} already hosted "
                                       f"(one boundary per game)"}),
                  flush=True)
            return 1
        # Slice 4 (address routing): the registration names the hosting
        # boundary's real game socket; games created later route their
        # registry `host` to it (loopback.GameEntry via realm.lane_hosts).
        if isinstance(host_hello.get("port"), int) and game:
            realm.lane_hosts[game] = f"127.0.0.1:{host_hello['port']}"
        lane_ports[game] = port
        port.send_frame(Frame.from_json({"lane": "hosted", "game": game}))

    client_conn, _ = realm_listener.accept()
    client_end = _SocketEnd(FramePort(client_conn, logger=realm_log))
    realm.wire.server = client_end  # the harness now serves the socket

    deadline = time.monotonic() + SOCKET_TIMEOUT * 8
    while client_end.open and time.monotonic() < deadline:
        realm.serve_realm()
        pump_lanes()

    client_end.close()
    for port in lane_ports.values():
        port.close()
    lane_listener.close()
    realm_listener.close()
    realm_log.close()
    lane_log.close()
    return 0


# ---------------------------------------------------------------------------
# P2: the game-host process (game server + the driving client)
# ---------------------------------------------------------------------------

class GameHost:
    """The join boundary, in ITS OWN process: validates tickets against
    grants learned ONLY from the realm↔gameserver lane.

    Slice 3: the boundary is also the membership SOURCE (§9 Q10) — every
    admission (welcome sent) and departure (client gone) is reported via
    `reporter`, whose reports cross the lane to the realm's registry. The
    reporter's sink is injectable: run_gamehost_process routes it through
    the lane-owner thread (the lane port is single-threaded, like every
    FramePort)."""

    def __init__(self, *, logger, reporter=None) -> None:
        self.validator = tickets.TicketValidator()
        self.reporter = reporter
        self.welcome_ctx: dict[str, dict] = {}   # token -> {cls, game, seed}
        self.refusals: list[dict] = []
        self.events: list[str] = []
        self.registry_acks: list[dict] = []      # membership-ack frames
        self._listener = listen_local()
        self.port = self._listener.getsockname()[1]
        self._logger = logger
        self._stop = threading.Event()
        self._thread = threading.Thread(target=self._serve, daemon=True)

    def start(self) -> None:
        self._thread.start()

    def url_for(self, token: str) -> str:
        """The pinned §1.7.4 URL form, resolved against THIS game server."""
        return game_socket_url(f"http://127.0.0.1:{self.port}", "/game",
                               token)

    def _serve(self) -> None:
        while not self._stop.is_set():
            self._listener.settimeout(0.2)
            try:
                conn, _ = self._listener.accept()
            except (socket.timeout, TimeoutError):
                continue
            except OSError:
                break
            try:
                self._one_connection(conn)
            except (tickets.TicketRefused, OSError, ValueError) as exc:
                reason = getattr(exc, "reason", type(exc).__name__)
                self.refusals.append({"reason": reason})
                self.events.append(f"refused:{reason}")
                try:
                    conn.close()
                except OSError:
                    pass

    def _one_connection(self, conn: socket.socket) -> None:
        port = FramePort(conn, logger=self._logger)
        admitted: Optional[tickets.TicketGrant] = None
        try:
            open_env = port.recv_frame(SOCKET_TIMEOUT).json()
            if open_env.get("t") != "open":
                raise ValueError(f"expected game-socket open, got {open_env}")
            token = open_env["ticket"]
            # ADOPTION §5.2: the check lives at the join boundary — refused
            # BEFORE the join path engages. Single-use: this consumes the
            # grant.
            grant = self.validator.validate(token)
            ctx = self.welcome_ctx[token]
            welcome = encode_message({"t": "welcome", "you": 1,
                                      "game": ctx["game"], "cls": ctx["cls"],
                                      "seed": ctx["seed"]}, S2C, GAME)
            port.send_frame(Frame.from_json(welcome))
            self.events.append(f"admitted:{grant.char}")
            admitted = grant
            # §9 Q10: the ADMISSion is the host's membership word — report
            # it so the REGISTRY's players/presence come from this process.
            if self.reporter is not None:
                self.reporter.join(grant.account, grant.char)
                self.events.append(f"membership:join={grant.account}")
            # Hold the socket open until the client goes away; then the
            # accept loop serves the next presentation (negative legs).
            try:
                while port.recv_frame(timeout=SOCKET_TIMEOUT) is not None:
                    pass  # in-game client->server commands are a later slice
            except (TimeoutError, ConnectionError, OSError, ValueError):
                pass
        finally:
            if admitted is not None and self.reporter is not None:
                self.reporter.leave(admitted.account)
                self.events.append(f"membership:leave={admitted.account}")

    def shutdown(self) -> None:
        self._stop.set()
        self._listener.close()


def _pump(client: FramePort, session: RealmSession, *,
          deadline: float) -> None:
    """One server envelope off the realm socket into the machine."""
    remaining = deadline - time.monotonic()
    if remaining <= 0:
        raise TimeoutError("realm walk overran its budget")
    frame = client.recv_frame(timeout=min(remaining, SOCKET_TIMEOUT))
    if frame is None:
        raise ConnectionError("realm closed the connection")
    if frame.kind != FRAME_KIND_TEXT:
        raise ValueError("realm socket: unexpected binary frame")
    session.on_envelope(frame.json())


def _walk(session: RealmSession, client: FramePort, *, data_hash: str,
          profile: dict, account: str, password: str, char: str,
          game: str, join: bool = False) -> dict:
    """Deterministic good walk to TICKETED over the real socket. `join`
    walks joinGame instead of createGame (the game already exists — the
    slice-4 fault legs re-request tickets for a hosted game)."""
    deadline = time.monotonic() + SOCKET_TIMEOUT * 6
    session.start_connect(data_hash, data=profile)
    while session.state is not SessionState.REALM_READY:
        _pump(client, session, deadline=deadline)
        if session.state is SessionState.FAILED:
            raise RuntimeError(f"hello refused: {session.last_error}")
    session.login(account, password)
    while session.state is not SessionState.AUTHENTICATED:
        _pump(client, session, deadline=deadline)
    session.select_char(char)
    while session.state is not SessionState.CHAR_SELECTED:
        _pump(client, session, deadline=deadline)
    (session.join_game(game) if join else session.create_game(game))
    while session.state is not SessionState.TICKETED:
        _pump(client, session, deadline=deadline)
        if session.last_error and error_rejects(session.last_error,
                                                "createGame"):
            raise RuntimeError(f"createGame refused: {session.last_error}")
    return session.ticket


def run_gamehost_process(args: argparse.Namespace) -> int:
    status: dict = {"ok": False}

    # 1. realm↔gameserver lane: register hosting BEFORE any client traffic.
    lane = FramePort.connect("127.0.0.1", args.lane_port,
                             logger=TrafficLog(args.lane_log))
    lane.send_frame(Frame.from_json({"lane": "host", "game": args.game}))
    hosted = lane.recv_frame(SOCKET_TIMEOUT).json()
    if hosted.get("lane") != "hosted":
        status["error"] = f"lane registration refused: {hosted}"
        print(json.dumps(status), flush=True)
        return 1

    # The boundary and its lane reader: ticket deliveries land in the
    # validator (the ONLY way this process learns a minted token).
    # Slice 3: the boundary is also the membership SOURCE — its reports
    # queue onto the lane through `read_lane`, the lane port's ONE owner
    # thread (FramePort is single-threaded, and the traffic log's seq must
    # stay contiguous no matter which thread reported).
    outq: queue.Queue = queue.Queue()
    reporter = membership.MembershipReporter(
        lambda report: outq.put(report.to_wire()), game=args.game)
    host = GameHost(logger=TrafficLog(args.gameserver_log),
                    reporter=reporter)
    stop_lane = threading.Event()

    def read_lane() -> None:
        """The lane port's ONE owner thread. Every queued report is sent,
        every ticket/ack frame is processed; the loop ends only when the
        queue is empty AND shutdown was asked — a report queued up to the
        last moment still crosses the lane (the §9 Q10 test's whole point)
        — or when the lane hits EOF/error."""
        try:
            while True:
                try:
                    lane.send_frame(Frame.from_json(outq.get_nowait()))
                except queue.Empty:
                    if stop_lane.is_set():
                        return
                try:
                    frame = lane.recv_frame(timeout=LANE_POLL_S)
                except TimeoutError:
                    continue  # idle lane; re-drain the report queue
                if frame is None:
                    return
                msg = frame.json()
                if msg.get("lane") == "ticket":
                    grant = tickets.TicketGrant.from_wire(msg["grant"])
                    # REVIEW_SLICE2-3 finding 16: the welcome context goes
                    # FIRST — a validate can never land on a published
                    # grant whose context is not set yet.
                    host.welcome_ctx[grant.token] = {
                        "cls": msg["cls"], "game": msg["game"],
                        "seed": msg["seed"]}
                    host.validator.publish(grant)
                    host.events.append(f"lane-ticket:{grant.game}")
                elif msg.get("lane") == membership.LANE_MEMBERSHIP_ACK:
                    # The registry's mirror of OUR report — the closed
                    # loop proving the count crossed the process split.
                    host.registry_acks.append(msg)
        except (ConnectionError, OSError, ValueError,
                membership.MembershipError):
            return

    lane_thread = threading.Thread(target=read_lane, daemon=True)
    lane_thread.start()

    def beat() -> None:
        """Heartbeat cadence (§9 Q10): re-report the current truth even
        when nothing changed. The CLI override bounds the test; the pinned
        default is membership.HEARTBEAT_INTERVAL_S."""
        while not stop_lane.is_set():
            if not stop_lane.wait(args.beat_interval):
                try:
                    reporter.beat()
                except ValueError:
                    return

    threading.Thread(target=beat, daemon=True).start()

    # 2. the client walk (good corpus) — the hello gate wants the policy
    # hash computed over THIS side's compiled corpus.
    client = FramePort.connect("127.0.0.1", args.realm_port,
                               logger=TrafficLog(args.game_log))
    good_hash, profile = hash_corpus_dir(args.corpus_dir)
    session = RealmSession(sender=lambda env: client.send_frame(
        Frame.from_json(env)))
    ticket = _walk(session, client, data_hash=good_hash, profile=profile,
                   account=args.account, password=args.password,
                   char=args.char, game=args.game)
    token = ticket["ticket"]

    # 3. the §1.7.4 handoff against the boundary IN THIS PROCESS: resolve
    # the pinned URL, present the ticket, take the game welcome.
    session.open_game_socket()                     # TICKETED -> JOINING
    host.start()
    parts = urlsplit(host.url_for(token))
    presented = parse_qs(parts.query)["ticket"][0]
    game_port = FramePort.connect("127.0.0.1", host.port,
                                  logger=TrafficLog(args.gameserver_log))
    game_port.send_frame(Frame.from_json({"t": "open", "ticket": presented}))
    welcome = game_port.recv_frame(SOCKET_TIMEOUT).json()
    session.on_game_envelope(welcome)              # JOINING -> IN_GAME
    status["state"] = session.state.name
    status["welcome_cls"] = welcome.get("cls")
    status["seed"] = welcome.get("seed")
    game_port.close()  # done with the good socket; the boundary moves on

    # 4. negative legs at the same boundary (fresh connections):
    #    forged (never minted) and replay (the token above, already used).
    #    Refusal = the boundary closes without a welcome; ANY frame back
    #    would mean the ticket was admitted.
    refusals = []
    for label, bad_token in (("forged", "f" * 32), ("replay", presented)):
        frame = "not-tried"
        try:
            neg = FramePort.connect("127.0.0.1", host.port)
            neg.send_frame(Frame.from_json({"t": "open",
                                            "ticket": bad_token}))
            frame = neg.recv_frame(2.0)
            neg.close()
        except (TimeoutError, ConnectionError, OSError, ValueError):
            pass
        if frame is None:
            refusals.append(label)
        elif frame != "not-tried":
            status.setdefault("errors", []).append(
                f"{label} ticket was ADMITTED")

    host.shutdown()
    stop_lane.set()          # the lane/heartbeat threads end with the gate
    lane_thread.join(timeout=5.0)   # the final drain sends what's queued

    # 5. the wired hello gate, negative side: a mismatched corpus is
    # refused dataMismatch before the peers could ever meet (§1.7.1).
    bad_hash, _ = hash_corpus_dir(args.corpus_mismatch_dir)
    bad = RealmSession(sender=lambda env: client.send_frame(
        Frame.from_json(env)))
    bad.start_connect(bad_hash, data=profile)
    mismatch_code = None
    deadline = time.monotonic() + SOCKET_TIMEOUT
    while bad.state is not SessionState.FAILED and \
            time.monotonic() < deadline:
        _pump(client, bad, deadline=deadline)
    if bad.state is SessionState.FAILED and bad.last_error:
        mismatch_code = bad.last_error.get("code")
    status["mismatch_code"] = mismatch_code

    client.close()
    lane.close()
    status["refusals"] = refusals
    status["refused_reasons"] = sorted(r["reason"] for r in host.refusals)
    status["events"] = host.events
    # §9 Q10 closed loop: the acks the REGISTRY sent back for OUR reports —
    # the players count crossed the process split host->realm->host.
    status["registry_acks"] = host.registry_acks
    status["registry_players_seen"] = sorted(
        {ack["players"] for ack in host.registry_acks})
    status["ok"] = (status.get("state") == "IN_GAME"
                    and mismatch_code == "dataMismatch"
                    and refusals == ["forged", "replay"]
                    and status["refused_reasons"] == ["replay", "unknown"]
                    and 1 in status["registry_players_seen"]
                    and "errors" not in status)
    print(json.dumps(status), flush=True)
    return 0 if status["ok"] else 1


# ---------------------------------------------------------------------------

def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    sub = ap.add_subparsers(dest="role", required=True)

    realm = sub.add_parser("realm", help="P1: the realm + ticket authority")
    realm.add_argument("--realm-log", required=True)
    realm.add_argument("--lane-log", required=True)
    realm.add_argument("--hosts", type=int, default=1,
                       help="how many hosting boundaries may register on "
                            "the lane, one per game (slice 7; the default "
                            "1 is the slice-2 topology)")
    realm.add_argument("--corpus-dir", default=None,
                       help="compiled .bin corpus dir; enables the real "
                            "policy hash for the hello gate")
    realm.add_argument("--ticket-ttl", type=float,
                       default=tickets.TICKET_TTL_S,
                       help="mint->validate budget moved for the fault "
                            "legs; the pinned default is the constant")
    realm.add_argument("--account", default="tester")
    realm.add_argument("--password", default="pw3")
    realm.add_argument("--char", default="chara")
    realm.set_defaults(func=run_realm_process)

    game = sub.add_parser("gamehost", help="P2: game server + driver client")
    game.add_argument("--realm-port", type=int, required=True)
    game.add_argument("--lane-port", type=int, required=True)
    game.add_argument("--game-log", required=True)
    game.add_argument("--lane-log", required=True)
    game.add_argument("--gameserver-log", required=True)
    game.add_argument("--corpus-dir", required=True)
    game.add_argument("--corpus-mismatch-dir", required=True)
    game.add_argument("--account", default="tester")
    game.add_argument("--password", default="pw3")
    game.add_argument("--char", default="chara")
    game.add_argument("--game", default="g1")
    game.add_argument("--beat-interval", type=float,
                      default=membership.HEARTBEAT_INTERVAL_S,
                      help="membership heartbeat cadence override (tests "
                           "shorten it; the pinned default is the constant)")
    game.set_defaults(func=run_gamehost_process)

    args = ap.parse_args(argv)
    return args.func(args)


if __name__ == "__main__":
    sys.exit(main())
