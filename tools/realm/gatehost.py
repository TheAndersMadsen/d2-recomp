#!/usr/bin/env python3
"""gatehost.py — the D2Net join boundary on a REAL socket (realm slice 4).

D2NET_JOIN.md §7's items 1-2 land here: the slice-3 gate (d2net_join.py)
stops being a skeleton hook and hosts a boundary a real TCP peer can walk
— loopback TCP on 127.0.0.1 (the containment domain the wave-80 lane
already pins, TCPIP_SESSION.md), CROSS-PROCESS: the gate listens in the
hosting process and the joining client is another process. This is the
first real integration of the ticket gate: realm session -> ticket ->
game-socket welcome -> first 0x53 snapshot, all over real sockets.

The presentation carrier (D2NET_JOIN.md §4's open point, DECIDED here for
our lane analog): D2's own 0x68 has no ticket field, so the token crosses
in OUR host-side pre-join exchange on the game connection — two frames on
the framing shim (the TODO(offsets) carrier, replaced wholesale when a
real endpoint is chartered, ADOPTION §9 Q13):

    C>S  1. TEXT   {"t": "open", "ticket": ...}   — the §1.7.4 ?ticket=
                                                     stand-in (slice 2's
                                                     first-frame shape);
    C>S  2. BINARY payload = the RAW 37-byte 0x68 join packet
                   (wave-80 wire shape; d2net_join.parse_join_packet
                   reads the pinned fields out of the real bytes).

The gate then decides (join-info shape -> ticket, one validator, single-
use in exactly one place) BEFORE anything else crosses:

  * REFUSED: the socket closes with NO bytes back — the joiner sees what
    any failed D2 TCP/IP join looks like (wave 80's own "Failed to join
    game" screen), no close code: a pre-join refusal never had a session
    (D2NET_JOIN.md §5). The machine-readable reason lands in the GATE LOG
    (JSONL, one record per decision — §1's "gate log + traffic log" is
    what an operator debugs from; tokens are never logged).
  * ADMITTED: the §1.7.4 game welcome (cls is blob-derived, delivered
    over the lane at mint time — the account-scoped vouch, slice 2), then
    the FIRST 0x53 snapshot as a BINARY frame (raw world-state bytes,
    §1.7.4), and the admission is REPORTED on the membership lane (§9
    Q10) — the registry's players count and the InGame bit stay the
    HOST's word. A refused join reports nothing.
  * TEARDOWN (§7 item 3, slice 6): when the admitted session ends, the
    close code rides the SAME shim — a TEXT {"t":"close","code":N}
    frame, 4005 "saved up to the last moment" on an orderly end, 1006
    "connection lost, saved up to the last few seconds" when the link
    died or the read deadline gave up. The code is best-effort on the
    wire; the machine-readable record always lands in `teardowns`. The
    recorded-traffic form of the same mapping is adapter_tap.py's
    end_fact (the tap's close facts select the identical code).

Topology (the test drives the client from ANOTHER process):

    P1 "realm" (hosting.run_realm_process)   P2 "gatehost" (this module)
    ---------------------------------        ----------------------------
    realm socket <---- client walks          lane: {"lane":"host", game,
    gameserver lane <--- registration          port} registers the gate's
    (grants + welcome ctx + membership REAL address; realm routes the
    cross here)                                registry `host` to it
                                               gate listener: the joins

The process serves joins until its lane dies (the realm is gone — a
gameserver cannot host without it), then prints one JSON status line.
Each accepted connection is served on its OWN thread (slice 6, §7 item
4): concurrent admissions in one host process are proven, the ONE
validator's atomic single-use arbitrates a same-token race, and
shutdown quiesces the live sessions instead of abandoning them.

Run:  python3 -m realm.gatehost --lane-port P --game g1
           --gameserver-log L --lane-log L --gate-log L [--beat-interval S]
Prints {"port": N} once the lane registration is accepted (the joining
client's sync point); exits 0 on lane EOF after the status line.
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

from . import d2net_join, membership, tickets
from .d2net_join import JoinDecision
from .framing import (FRAME_KIND_BINARY, FRAME_KIND_TEXT, Frame)
from .hosting import LANE_POLL_S, SOCKET_TIMEOUT
from .messages import (CLOSE_CONNECTION_LOST, CLOSE_SERVER_STOPPED, GAME,
                       S2C, encode_message, game_socket_url)
from .snapshot import UnitState, encode_snapshot, subtiles_to_fixed
from .wire import FramePort, TrafficLog, listen_local

# The gate-log-only reason for a malformed CARRIER (no parsable open/join
# frames, wrong kinds): distinct from d2net_join.REASON_BAD_JOIN_INFO,
# which is the 0x68 BYTES failing the pinned shape.
REASON_BAD_PRESENTATION = "bad-presentation"

# §1.7.4's close codes, now EMITTED by this gate (slice 6, §7 item 3):
# an admitted session's teardown rides the same shim as the handshake —
# a TEXT {"t":"close","code":N} frame. 4005 only on an orderly end (the
# session's truth was already on the membership lane); 1006 when the
# link died or the read deadline gave up on a silent peer. A pre-join
# refusal emits NOTHING (§5: it never had a session to tear down).
TEARDOWN_SAVED = CLOSE_SERVER_STOPPED      # 4005
TEARDOWN_LOST = CLOSE_CONNECTION_LOST      # 1006

# The first snapshot's truth, OURS to pin (motion/life only, §1.7.4; the
# sample shape is snapshot.py's own self-check unit — the joiner standing
# in the world it just entered).
FIRST_SNAPSHOT_TICK = 0
JOINER_UNIT_ID = 1
JOINER_SPAWN_SUBTILES = (107, 84)
JOINER_DIRECTION = 31
JOINER_ANIM_RATE = 40


def joiner_snapshot_unit() -> UnitState:
    """The admitted peer's own unit for the first 0x53 (the world-state
    seed; the snapshot plane carries no identity — events do)."""
    x, y = JOINER_SPAWN_SUBTILES
    return UnitState.of(JOINER_UNIT_ID, subtiles_to_fixed(x),
                        subtiles_to_fixed(y), JOINER_DIRECTION, "WL",
                        frame=12, anim_rate=JOINER_ANIM_RATE,
                        hp=255, flags=0x01)


class GateHost:
    """The join boundary, hosted on a real TCP socket.

    Grants are learned ONLY from the realm↔gameserver lane (`publish` —
    the caller wires lane deliveries; a grant this process never received
    is indistinguishable from a forgery). Every decision goes through the
    one D2NetJoinGate (join-info shape -> TicketValidator, game-bound),
    and every decision is persisted to `gate_log` when given — the host
    side's record of WHY a peer never got in."""

    def __init__(self, *, game: str, validator: tickets.TicketValidator,
                 reporter: Optional[membership.MembershipReporter] = None,
                 gate_log: Optional[TrafficLog] = None,
                 logger: Optional[TrafficLog] = None,
                 clock=time.time,
                 read_deadline: float = SOCKET_TIMEOUT) -> None:
        self.game = game
        self.validator = validator
        self.gate = d2net_join.D2NetJoinGate(validator, game=game,
                                             clock=clock)
        self.reporter = reporter
        self.gate_log = gate_log
        self.welcome_ctx: dict[str, dict] = {}   # token -> {cls, game, seed}
        self.refusals: list[dict] = []
        self.events: list[str] = []
        self.teardowns: list[dict] = []          # admitted sessions' ends
        self.registry_acks: list[dict] = []      # membership-ack frames
        self._logger = logger
        self._clock = clock
        self._deadline = read_deadline
        self._log_lock = threading.Lock()
        self._workers: set[threading.Thread] = set()
        self._workers_lock = threading.Lock()
        self._listener = listen_local(backlog=4)
        self.port = self._listener.getsockname()[1]
        self._stop = threading.Event()
        self._thread = threading.Thread(target=self._serve, daemon=True)

    def start(self) -> None:
        self._thread.start()

    def shutdown(self) -> None:
        """Stop accepting; then the QUIESCE: already-accepted sessions
        are joined with the read deadline as the budget — each worker
        ends at its own session's truth (teardown code emitted,
        membership left) instead of being abandoned mid-save."""
        self._stop.set()
        self._listener.close()
        with self._workers_lock:
            workers = list(self._workers)
        for worker in workers:
            worker.join(timeout=self._deadline)

    def url_for(self, token: str) -> str:
        """The pinned §1.7.4 URL form, resolved against THIS gate."""
        return game_socket_url(f"http://127.0.0.1:{self.port}", "/game",
                               token)

    # -- serving -------------------------------------------------------------

    def _serve(self) -> None:
        while not self._stop.is_set():
            self._listener.settimeout(0.2)
            try:
                conn, _ = self._listener.accept()
            except (socket.timeout, TimeoutError):
                continue
            except OSError:
                break
            # §7 item 4 (slice 6): every accepted connection is served on
            # its OWN thread — one host process admits concurrently. The
            # ONE validator's atomic single-use arbitrates a same-token
            # race; the membership lane carries the full-state word.
            worker = threading.Thread(target=self._serve_connection,
                                      args=(conn,), daemon=True)
            with self._workers_lock:
                self._workers.add(worker)
            worker.start()

    def _serve_connection(self, conn: socket.socket) -> None:
        try:
            self._one_connection(conn)
        except (tickets.TicketRefused, OSError, ValueError) as exc:
            # Safety net: every expected path is handled inside; a
            # surprise still must not kill the accept loop.
            self._refuse(getattr(exc, "reason", type(exc).__name__),
                         str(exc), peer="?", port=None)
        finally:
            with self._workers_lock:
                self._workers.discard(threading.current_thread())
            try:
                conn.close()
            except OSError:
                pass

    def _one_connection(self, conn: socket.socket) -> None:
        try:
            peer = "%s:%s" % conn.getpeername()[:2]
        except OSError:
            peer = "?"
        port = FramePort(conn, logger=self._logger)
        try:
            self.serve_frames(port, peer)
        finally:
            port.close()

    def serve_frames(self, port, peer: str) -> None:
        """The join boundary on ANY FramePort-shaped source. The live
        socket path and the slice-5 adapter-replay harness
        (adapter_tap.py) share this ONE code path — the replay proves
        the gate reads the same frames the guest's winsock calls
        delivered, not a parallel implementation of them."""
        self._join(port, peer)

    def _join(self, port: FramePort, peer: str) -> None:
        """The pre-join exchange, then the gate — the boundary ADOPTION
        §5.2 pins: the decision happens HERE, before the join path."""
        token: Optional[str] = None
        try:
            open_frame = port.recv_frame(self._deadline)
            if open_frame is None:
                raise ValueError("peer left before the open frame")
            if open_frame.kind != FRAME_KIND_TEXT:
                raise ValueError("open must ride a text frame")
            open_env = open_frame.json()
            if open_env.get("t") != "open":
                raise ValueError(f"expected game-socket open, got "
                                 f"{open_env.get('t')!r}")
            token = open_env.get("ticket")
            if not isinstance(token, str):
                raise ValueError("open without a ticket")
            join_frame = port.recv_frame(self._deadline)
            if join_frame is None:
                raise ValueError("peer left before the 0x68 join packet")
            if join_frame.kind == FRAME_KIND_TEXT:
                raise ValueError("the 0x68 must ride a binary frame, not "
                                 "carrier text")
        except ValueError as exc:
            # The carrier itself was malformed: no decision state exists,
            # the reason is gate-log-only (bad-presentation), and the
            # socket closes with nothing back.
            self._refuse(REASON_BAD_PRESENTATION, str(exc), peer, port)
            return
        assert token is not None
        decision = self.gate.evaluate_bytes(join_frame.payload, token, peer)
        self._log_decision(decision, peer)
        if not decision.admitted:
            self.refusals.append({"reason": decision.reason, "peer": peer,
                                  "detail": decision.detail})
            self.events.append(f"refused:{decision.reason}")
            return            # no bytes back; the finally closes the socket
        ctx = self.welcome_ctx.get(token)
        if ctx is None:
            # A grant that validated but was never hosted here: the same
            # posture as a missing game (never a KeyError into the accept
            # loop — REVIEW_SLICE2-3 finding 16's class).
            self._refuse("unknown", "validated grant has no welcome "
                         "context on this host", peer, port)
            return
        grant = decision.grant
        assert grant is not None
        welcome = encode_message({"t": "welcome", "you": 1,
                                  "game": ctx["game"], "cls": ctx["cls"],
                                  "seed": ctx["seed"]}, S2C, GAME)
        try:
            port.send_frame(Frame.from_json(welcome))
        except (TimeoutError, ConnectionError, OSError, ValueError) as exc:
            # The gate admitted but the peer died before its welcome
            # left: the session ends 1006 — and membership NEVER joined
            # (the registry never counts a peer that got nothing).
            self._teardown(port, grant, peer, TEARDOWN_LOST,
                           f"welcome send failed: {exc}")
            return
        self.events.append(f"admitted:{grant.char}")
        # The first 0x53 snapshot: raw world-state bytes in a binary
        # frame (§1.7.4) — the joiner decodes its world from this.
        try:
            port.send_frame(Frame.binary(encode_snapshot(
                FIRST_SNAPSHOT_TICK, [joiner_snapshot_unit()])))
        except (TimeoutError, ConnectionError, OSError, ValueError) as exc:
            self._teardown(port, grant, peer, TEARDOWN_LOST,
                           f"snapshot send failed: {exc}")
            return
        if self.reporter is not None:
            # §9 Q10: the boundary ADMITTED this peer — the host's word
            # moves the registry. A refused join reported nothing.
            self.reporter.join(grant.account, grant.char)
            self.events.append(f"membership:join={grant.account}")
        # Hold the socket until the peer goes (in-game client->server
        # commands are a later slice; the read deadline bounds a silent
        # peer AND is the teardown's quiesce bound). §5's close-code
        # truth: an orderly end (clean EOF — the peer's own goodbye) is
        # 4005 "saved up to the last moment" (the session's truth was
        # already reported); anything abnormal — a truncated tail, a
        # reset, the deadline — is 1006 "connection lost, saved up to
        # the last few seconds".
        code, detail = TEARDOWN_SAVED, "orderly end (peer's own goodbye)"
        try:
            while port.recv_frame(timeout=self._deadline) is not None:
                pass
        except (TimeoutError, ConnectionError, OSError, ValueError) as exc:
            code, detail = TEARDOWN_LOST, f"link lost: {exc}"
        finally:
            self._teardown(port, grant, peer, code, detail)
            if self.reporter is not None:
                self.reporter.leave(grant.account)
                self.events.append(f"membership:leave={grant.account}")

    # -- the operator surface -------------------------------------------------

    def _teardown(self, port, grant: tickets.TicketGrant, peer: str,
                  code: int, detail: str) -> None:
        """§5's teardown emission on an ADMITTED session's end: the
        close code rides the SAME shim as the handshake — TEXT
        {"t":"close","code":N}. Best-effort on the wire (the peer may be
        long gone; a send failure is swallowed), but the machine-
        readable record ALWAYS lands in `teardowns` — the host's word
        about how each session ended. Tokens never enter it; refusals
        never reach here (a pre-join refusal never had a session)."""
        self.teardowns.append({"peer": peer, "code": code,
                               "char": grant.char, "detail": detail})
        self.events.append(f"teardown:{code}")
        try:
            port.send_frame(Frame.from_json({"t": "close", "code": code}))
        except (TimeoutError, ConnectionError, OSError, ValueError):
            pass

    def _refuse(self, reason: str, detail: str, peer: str,
                port: Optional[FramePort]) -> None:
        self.refusals.append({"reason": reason, "peer": peer,
                              "detail": detail})
        self.events.append(f"refused:{reason}")
        if port is not None:
            self._log_decision(JoinDecision.refused(reason, detail), peer)

    def _log_decision(self, decision: JoinDecision, peer: str) -> None:
        """One JSONL record per decision — the machine-readable reason an
        operator debugs from (D2NET_JOIN.md §1). Tokens never enter it."""
        if self.gate_log is None:
            return
        with self._log_lock:
            self.gate_log({"t": self._clock(), "peer": peer,
                           "admitted": decision.admitted,
                           "reason": decision.reason,
                           "detail": decision.detail})


class D2NetJoinClient:
    """The joining client's side of the presentation carrier: the two-
    frame handshake (open + raw 0x68), then the welcome and the first
    0x53 snapshot back. A refusal surfaces as a clean ConnectionError on
    the recv (the gate closes with no bytes — D2NET_JOIN.md §5)."""

    def __init__(self, host: str, port: int, *,
                 timeout: float = SOCKET_TIMEOUT, logger=None) -> None:
        self._port = FramePort.connect(host, port, timeout=timeout,
                                       logger=logger)

    def send_open(self, token: str) -> None:
        self._port.send_frame(Frame.from_json({"t": "open",
                                               "ticket": token}))

    def send_join_packet(self, join_packet: bytes) -> None:
        self._port.send_frame(Frame.binary(bytes(join_packet)))

    def present(self, token: str, join_packet: bytes) -> None:
        """The whole presentation: carrier frames, then the gate decides."""
        self.send_open(token)
        self.send_join_packet(join_packet)

    def recv_welcome(self) -> dict:
        frame = self._port.recv_frame(SOCKET_TIMEOUT)
        if frame is None:
            raise ConnectionError(
                "gate closed the connection (refused pre-join)")
        if frame.kind == FRAME_KIND_TEXT:
            return frame.json()
        raise ValueError("expected the welcome as a text frame")

    def recv_snapshot(self) -> bytes:
        """The first 0x53 snapshot's RAW bytes (the caller decodes)."""
        frame = self._port.recv_frame(SOCKET_TIMEOUT)
        if frame is None:
            raise ConnectionError("gate closed before the first snapshot")
        if frame.kind != FRAME_KIND_BINARY:
            raise ValueError("expected the snapshot as a binary frame")
        return frame.payload

    def close(self) -> None:
        self._port.close()


def run_gatehost_process(args: argparse.Namespace) -> int:
    """P2: the hosting process. Registers on the lane (naming the gate's
    real port — the registry's address routing), serves joins until the
    realm's lane dies, then prints one JSON status line."""
    status: dict = {"ok": False}
    gate_log = TrafficLog(args.gate_log)
    outq: queue.Queue = queue.Queue()
    reporter = membership.MembershipReporter(
        lambda report: outq.put(report.to_wire()), game=args.game)
    host = GateHost(game=args.game, validator=tickets.TicketValidator(),
                    reporter=reporter,
                    logger=TrafficLog(args.gameserver_log),
                    gate_log=gate_log)

    # 1. lane registration BEFORE any join traffic: the realm learns where
    #    this boundary listens (the registry's `host` routing).
    lane = FramePort.connect("127.0.0.1", args.lane_port,
                             logger=TrafficLog(args.lane_log))
    lane.send_frame(Frame.from_json({"lane": "host", "game": args.game,
                                     "port": host.port}))
    hosted = lane.recv_frame(SOCKET_TIMEOUT).json()
    if hosted.get("lane") != "hosted":
        status["error"] = f"lane registration refused: {hosted}"
        print(json.dumps(status), flush=True)
        return 1
    print(json.dumps({"port": host.port}), flush=True)

    stop_lane = threading.Event()
    lane_eof = threading.Event()

    def read_lane() -> None:
        """The lane port's ONE owner thread: queued membership reports
        out, ticket deliveries + registry acks in. Lane EOF (the realm is
        gone) ends the process — a gameserver hosts nothing alone."""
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
                    continue
                if frame is None:
                    lane_eof.set()
                    return
                msg = frame.json()
                if msg.get("lane") == "ticket":
                    grant = tickets.TicketGrant.from_wire(msg["grant"])
                    # Context BEFORE publish (finding 16's ordering).
                    host.welcome_ctx[grant.token] = {
                        "cls": msg["cls"], "game": msg["game"],
                        "seed": msg["seed"]}
                    host.validator.publish(grant)
                    host.events.append(f"lane-ticket:{grant.game}")
                elif msg.get("lane") == membership.LANE_MEMBERSHIP_ACK:
                    host.registry_acks.append(msg)
        except (ConnectionError, OSError, ValueError,
                membership.MembershipError):
            lane_eof.set()

    lane_thread = threading.Thread(target=read_lane, daemon=True)
    lane_thread.start()

    def beat() -> None:
        while not stop_lane.is_set():
            if not stop_lane.wait(args.beat_interval):
                try:
                    reporter.beat()
                except ValueError:
                    return

    threading.Thread(target=beat, daemon=True).start()

    # 2. serve joins until the realm (the lane) goes away.
    host.start()
    while not lane_eof.wait(0.2):
        pass
    host.shutdown()
    stop_lane.set()
    lane_thread.join(timeout=5.0)

    status["game"] = args.game
    status["admissions"] = [e[len("admitted:"):] for e in host.events
                            if e.startswith("admitted:")]
    status["refused_reasons"] = sorted(r["reason"] for r in host.refusals)
    status["teardown_codes"] = sorted({t["code"] for t in host.teardowns})
    status["events"] = host.events
    status["registry_acks"] = host.registry_acks
    status["registry_players_seen"] = sorted(
        {ack["players"] for ack in host.registry_acks})
    status["ok"] = True
    print(json.dumps(status), flush=True)
    return 0


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--lane-port", type=int, required=True)
    ap.add_argument("--game", default="g1")
    ap.add_argument("--gameserver-log", required=True)
    ap.add_argument("--lane-log", required=True)
    ap.add_argument("--gate-log", required=True,
                    help="JSONL, one record per join decision — the "
                         "operator surface for refused joins")
    ap.add_argument("--beat-interval", type=float,
                    default=membership.HEARTBEAT_INTERVAL_S,
                    help="membership heartbeat cadence override (tests "
                         "shorten it; the pinned default is the constant)")
    args = ap.parse_args(argv)
    return run_gatehost_process(args)


def _self_check() -> None:
    """In-process end-to-end over a REAL loopback socket: admit -> welcome
    -> first 0x53; forged + wrong-version refuse with nothing back."""
    import tempfile
    from pathlib import Path
    from .snapshot import decode_snapshot

    seen: list[tickets.TicketGrant] = []
    validator = tickets.TicketValidator()
    reports: list[membership.MembershipReport] = []
    with tempfile.TemporaryDirectory() as tmp:
        gate_log = TrafficLog(Path(tmp) / "gate.jsonl")
        host = GateHost(game="g1", validator=validator,
                        reporter=membership.MembershipReporter(
                            reports.append, game="g1"),
                        gate_log=gate_log)
        host.start()
        authority = tickets.TicketAuthority(deliver=seen.append, ttl=5.0)
        grant = authority.mint("g1", "tester", "chara")
        # The lane delivery, co-located form: context BEFORE publish.
        host.welcome_ctx[grant.token] = {
            "cls": "pal",
            "game": {"name": "g1", "difficulty": 0, "expansion": True,
                     "hardcore": False},
            "seed": 123456789}
        validator.publish(grant)
        client = D2NetJoinClient("127.0.0.1", host.port)
        client.present(grant.token, d2net_join.build_join_packet(3))
        welcome = client.recv_welcome()
        assert welcome["t"] == "welcome" and welcome["cls"] == "pal"
        tick, units = decode_snapshot(client.recv_snapshot())
        assert tick == FIRST_SNAPSHOT_TICK and len(units) == 1
        client.close()
        # Forged token: refused with NO bytes back.
        bad = D2NetJoinClient("127.0.0.1", host.port)
        bad.present("f" * 32, d2net_join.build_join_packet(1))
        try:
            bad.recv_welcome()
            raise SystemExit("forged token was admitted")
        except ConnectionError:
            pass
        host.shutdown()
    assert [d.admitted for d in host.gate.decisions] == [True, False]
    assert host.refusals[-1]["reason"] == "unknown"
    assert reports[0].players == 1    # the admission was the host's word
    print(f"gatehost: self-check ok (gate on 127.0.0.1:{host.port}, "
          f"welcome + first 0x53 over the socket, refusals close clean)")


if __name__ == "__main__":
    if "--lane-port" in sys.argv:
        sys.exit(main())
    _self_check()
