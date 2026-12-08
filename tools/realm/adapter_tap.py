#!/usr/bin/env python3
"""adapter_tap.py — the winsock-adapter stream tap + gate replay (slice 5).

SLICE4's honest-gap item 1: the transport of our cross-process join walk
was our Python lane analog, while the REAL intercept is
runtime/src/winsock_adapters.c — containment plus a per-call JSONL
traffic log carrying the EXACT bytes every guest winsock call moved
(`recv`/`send` records end with `"n":<bytes>,"hex":"<payload>"`). The
design rule the boundary was built on (D2NET_JOIN.md §3): "The traffic
log already records exact bytes per call — the gate reads the same
stream the log observes." Slice 5 makes that sentence literal for the
adapter layer: THIS module is the reader-side shim that turns the
adapters' log into the same carrier frames gatehost's ticket gate
already serves, plus a replay harness that drives the gate over
recorded traffic with no socket and no guest.

The stream-tap interface (the exact framing the adapters log, pinned by
winsock_adapters.c's writers — the same records tools/mp/wslog.py
already analyzes for the wave-80 lane):

    {"seq":N,"t":<monotonic s>,"tid":<thread>,"api":"<call>"
           [,"sock":"%08x" guest socket token]      ... call body ... }
    one JSON object per line, `seq` contiguous from 0, whole lines.

  accept  : ,"local":ip:port,"peer":ip:port,"new":"%08x","rc":<token>
            (rc != -1 and `new` present = a connection ADOPTED; the
            accepted end is the SERVER side: recv = C>S, send = S>C)
  connect : ,"addr":"ip:port","rc":0[,err]           (client side)
  recv/send[from/to]
            : ,"len":L,"flags":F[,"peek":1],
              "rc":<n | -1>,"err":E,"local":..,"peer":..,
              "n":<moved>,"hex":"<exact bytes>"
            (rc == -1 = the call failed, no bytes; MSG_PEEK reads move
            no bytes; rc == 0 on recv = the peer closed — EOF;
            n == rc == len(hex)/2 is the C writer's invariant)
  closesocket/shutdown: end of that token's stream.

The tap demuxes strictly by guest socket token — `seq` order is the
only time order, and one token is one connection (the adapters never
reuse a token, WINSOCK.md). A reconnecting joiner therefore appears as
a NEW token: nothing of a dead attempt (not even a truncated carrier
frame) can leak into the next attempt's stream.

The replay harness: `replay_connection` feeds one tapped SERVER-side
connection's inbound frames through `GateHost.serve_frames` — the very
code path a live socket connection walks — via `ReplayPort`, a
FramePort-shaped source over the recorded frames. The gate's answers
(welcome, first 0x53, the teardown close) come back as frames and are
re-emitted as adapter-shaped `send` records, so a replay's host half is
diffable against a recorded host log the same way wslog pairs both
ends. End-of-stream rides the tap's OWN close facts
(`TappedConnection.end_fact`): a `truncated` stream raises the same
FramingError a live truncated tail would, a `reset` stream raises
ConnectionResetError, and an orderly one (`close`/`eof`/`open`) ends
clean — the gate's teardown mapping (4005 saved / 1006 lost) selects
its close code from exactly these facts.

Faults this surface must survive (tests/realm/adapter_tap_test.py): a
carrier frame truncated by a lost record or a torn log tail (the C
writer's last line can die mid-write) refuses `bad-presentation` with
nothing back — exactly the carrier-malformation path gatehost already
pins; interleaved clients demux cleanly per token; a reconnecting guest
gets a fresh presentation (fresh token, fresh ticket — tickets.py §5.4:
every join mints a new grant).

The C-layer delta (a live gate consuming this stream at runtime, not
post-hoc from a file) stays the native-host slice's work — SLICE5.md
carries it honestly.

Stdlib only; no imports from any d2o artifact (clean-room, docs/LEGAL.md).
"""
from __future__ import annotations

import json
import time
from collections import OrderedDict
from dataclasses import dataclass, field
from pathlib import Path
from typing import Optional

from .framing import (Frame, FramingError, StreamFramer,
                      encode as frame_encode)

# The apis whose records carry payload bytes (the C `transfer()` writer).
TRANSFER_APIS = ("recv", "send", "recvfrom", "sendto")
# The apis that end a token's stream.
CLOSE_APIS = ("closesocket", "shutdown")
# Connection-opening apis (the C `accept`/`connect` writers).
OPEN_APIS = ("accept", "connect")


class TapError(ValueError):
    """The adapter log violates its own pinned invariants: a seq gap, a
    payload-length mismatch, a torn line mid-file, a reused token. A
    gate must never decide from a stream this suspect."""


def _endpoint(value) -> Optional[str]:
    return value if isinstance(value, str) and ":" in value else None


class AdapterLog:
    """Writes winsock-adapter-shaped JSONL — the exact record schema
    winsock_adapters.c writes: `{"seq":N,` + body + `}\n`, one WHOLE
    line per call (the C writer assembles off-lock and writes under a
    lock; only a crash can tear the final line). The test fixtures and
    any future lane tool synthesize traffic through this, so a recorded
    log and a live one are byte-comparable in shape.

    `t` is the monotonic seconds stamp; tests bump it between calls.
    Socket tokens are guest tokens, rendered "%08x" like the C writer.
    """

    def __init__(self, path: Path | str) -> None:
        self.path = Path(path)
        self.t = 0.0
        self._seq = 0
        self._fh = self.path.open("w", encoding="utf-8")

    def close(self) -> None:
        if not self._fh.closed:
            self._fh.close()

    def __enter__(self) -> "AdapterLog":
        return self

    def __exit__(self, *exc) -> None:
        self.close()

    # -- writers (field order mirrors the C call sites) ----------------------

    def _emit(self, body: dict) -> None:
        record = {"seq": self._seq, "t": round(self.t, 6), **body}
        self._seq += 1
        self._fh.write(json.dumps(record, separators=(",", ":")) + "\n")

    @staticmethod
    def token(token: int) -> str:
        return "%08x" % token

    def socket(self, new_token: int, *, type_: str = "stream",
               proto: int = 6) -> None:
        self._emit({"tid": 1, "api": "socket", "type": type_,
                    "proto": proto, "new": self.token(new_token),
                    "rc": new_token})

    def listen(self, sock: int, *, backlog: int, local: str) -> None:
        self._emit({"tid": 1, "api": "listen", "sock": self.token(sock),
                    "backlog": backlog, "rc": 0, "local": local})

    def accept(self, listener: int, new_token: int, *, local: str,
               peer: str) -> None:
        self._emit({"tid": 1, "api": "accept", "sock": self.token(listener),
                    "local": local, "peer": peer,
                    "new": self.token(new_token), "rc": new_token})

    def connect(self, sock: int, *, addr: str, local: str, peer: str,
                rc: int = 0, err: Optional[int] = None) -> None:
        body: dict = {"tid": 1, "api": "connect", "sock": self.token(sock),
                      "addr": addr, "rc": rc}
        if err is not None:
            body["err"] = err
        else:
            body["local"], body["peer"] = local, peer
        self._emit(body)

    def transfer(self, api: str, sock: int, data: bytes, *,
                 local: str, peer: str, flags: int = 0,
                 err: Optional[int] = None) -> None:
        """One send/recv[/from/to] record: rc == moved == len(data) on
        success (the C invariant); err != None writes the failed-call
        shape (rc -1, n 0, empty hex)."""
        body: dict = {"tid": 1, "api": api, "sock": self.token(sock),
                      "len": max(len(data), 1), "flags": flags}
        if flags & 2:
            body["peek"] = 1
        if err is not None:
            body["rc"], body["err"] = -1, err
        else:
            body["rc"] = len(data)
        body["local"], body["peer"] = local, peer
        body["n"] = 0 if err is not None else len(data)
        body["hex"] = "" if err is not None else bytes(data).hex()
        self._emit(body)

    def recv(self, sock: int, data: bytes, *, local: str, peer: str,
             flags: int = 0, err: Optional[int] = None) -> None:
        self.transfer("recv", sock, data, local=local, peer=peer,
                      flags=flags, err=err)

    def send(self, sock: int, data: bytes, *, local: str, peer: str,
             err: Optional[int] = None) -> None:
        self.transfer("send", sock, data, local=local, peer=peer, err=err)

    def closesocket(self, sock: int) -> None:
        self._emit({"tid": 1, "api": "closesocket",
                    "sock": self.token(sock), "rc": 0})


@dataclass
class TappedConnection:
    """One guest socket token's reconstructed stream: the ordered bytes
    its winsock calls moved (`inbound` = what recv copied INTO the
    guest, `outbound` = what send wrote OUT), the carrier frames
    decoded from the inbound stream, and the close/EOF facts the
    reconnect mapping rides on."""

    token: str
    side: Optional[str]                 # "server" (accepted), "client"
    #                                    (connected out), None (orphan:
    #                                    traffic predates the log's open)
    local: Optional[str] = None
    peer: Optional[str] = None
    t_open: Optional[float] = None
    t_close: Optional[float] = None
    inbound: bytearray = field(default_factory=bytearray)
    outbound: bytearray = field(default_factory=bytearray)
    recv_calls: int = 0
    send_calls: int = 0
    peek_calls: int = 0
    failed_calls: int = 0
    saw_eof: bool = False               # a recv returned 0: peer closed
    closed: bool = False                # closesocket/shutdown on the token
    frames_in: list[Frame] = field(default_factory=list)
    carrier_tail: int = 0               # buffered bytes never a whole frame
    carrier_truncated: bool = False     # ...at the moment the stream ended
    _framer: StreamFramer = field(default_factory=StreamFramer,
                                  repr=False, compare=False)
    _finalized: bool = field(default=False, repr=False, compare=False)

    @property
    def ended(self) -> bool:
        return self.closed or self.saw_eof

    def finalize(self) -> None:
        """Freeze the truncation facts (idempotent): whatever the framer
        still buffers at end-of-stream arrived mid-frame."""
        if self._finalized:
            return
        self._finalized = True
        self.carrier_tail = self._framer.pending_bytes()
        self.carrier_truncated = self.carrier_tail > 0

    @property
    def end_fact(self) -> str:
        """The adapter log's own end-of-stream fact, most severe first —
        the teardown mapping's raw material (D2NET_JOIN.md §5):

          * "truncated" — the stream ended with carrier bytes buffered:
            a frame never completed, the link died mid-frame;
          * "reset"     — a recv/send call FAILED (rc -1 + err): the link
            died between calls;
          * "close"     — the guest called closesocket/shutdown: an
            orderly goodbye;
          * "eof"       — a recv returned 0 (the peer's FIN) with no
            closesocket after: orderly at the transport;
          * "open"      — the log window ended while the connection was
            still open: no fault was ever observed.

        The first three facts are the gate's teardown truth: orderly
        ("close"/"eof"/"open") ends an admitted session 4005; the two
        lost facts end it 1006 (gatehost.py's teardown emission).
        """
        self.finalize()
        if self.carrier_truncated:
            return "truncated"
        if self.failed_calls:
            return "reset"
        if self.closed:
            return "close"
        if self.saw_eof:
            return "eof"
        return "open"

    @property
    def orderly(self) -> bool:
        """True when the stream ended without evidence of a lost link."""
        return self.end_fact in ("close", "eof", "open")

    @property
    def inbound_frames(self) -> tuple:
        return tuple(self.frames_in)


class AdapterTap:
    """The stream tap: winsock-adapter JSONL records in, per-connection
    byte streams + carrier frames out. Feed parsed records (`feed`), raw
    lines (`feed_line` — tolerates ONE torn tail line, the crash case),
    or a whole file (`feed_path`, which finalizes at EOF)."""

    def __init__(self) -> None:
        self.connections: "OrderedDict[str, TappedConnection]" = OrderedDict()
        self.records = 0            # well-formed records consumed
        self.ignored = 0            # well-formed, tap-irrelevant (startup…)
        self.torn_tail = 0          # unparseable FINAL lines (crash case)
        self._seq = 0               # the next expected seq

    # -- feeding ---------------------------------------------------------------

    def feed_path(self, path: Path | str) -> None:
        lines = Path(path).read_text(encoding="utf-8").splitlines()
        for i, line in enumerate(lines):
            if not line.strip():
                continue
            last = i == len(lines) - 1 or not any(
                ln.strip() for ln in lines[i + 1:])
            try:
                self.feed_line(line)
            except json.JSONDecodeError:
                if not last:
                    raise TapError(f"{path}:{i + 1}: torn line mid-file") \
                        from None
                self.torn_tail += 1   # the writer died mid-record: end there
        self.finalize()

    def feed_line(self, line: str) -> None:
        self.feed(json.loads(line))

    def feed(self, record: dict) -> None:
        api = record.get("api")
        if not isinstance(api, str):
            raise TapError(f"record {record.get('seq')!r}: no api")
        if record.get("seq") != self._seq:
            raise TapError(f"seq {record.get('seq')!r} != expected "
                           f"{self._seq} — the log has a gap; the stream "
                           f"is not the guest's whole truth")
        self._seq += 1
        self.records += 1
        t = record.get("t")
        if api == "accept":
            self._on_accept(record, t)
        elif api == "connect":
            self._on_connect(record, t)
        elif api in TRANSFER_APIS:
            self._on_transfer(api, record, t)
        elif api in CLOSE_APIS:
            self._on_close(record, t)
        else:
            self.ignored += 1        # socket/listen/startup/reset/block…

    def finalize(self) -> None:
        for conn in self.connections.values():
            conn.finalize()

    # -- record handlers --------------------------------------------------------

    def _open_conn(self, token: str, side: str, record: dict,
                   t: float, peer: Optional[str]) -> TappedConnection:
        if token in self.connections:
            raise TapError(f"token {token} opened twice — the adapters "
                           f"never reuse a token (WINSOCK.md)")
        conn = TappedConnection(token=token, side=side,
                                local=_endpoint(record.get("local")),
                                peer=peer or _endpoint(record.get("peer")),
                                t_open=t)
        self.connections[token] = conn
        return conn

    def _on_accept(self, record: dict, t) -> None:
        if record.get("rc", -1) == -1 or "new" not in record:
            self.ignored += 1        # a failed accept moved no connection
            return
        self._open_conn(record["new"], "server", record, t, None)

    def _on_connect(self, record: dict, t) -> None:
        sock = record.get("sock")
        if record.get("rc") != 0:
            self.ignored += 1        # connection refused: no stream exists
            return
        self._open_conn(sock, "client", record, t,
                        _endpoint(record.get("addr")))

    def _conn_for(self, record: dict) -> TappedConnection:
        sock = record.get("sock")
        if sock not in self.connections:
            # Traffic for a connection whose open predates the log: the
            # stream is headless. Keep the bytes (never silently drop
            # evidence) but mark it — the replay harness refuses these.
            conn = TappedConnection(token=sock, side=None)
            self.connections[sock] = conn
        return self.connections[sock]

    def _on_transfer(self, api: str, record: dict, t) -> None:
        conn = self._conn_for(record)
        rc = record.get("rc")
        if rc is None:
            raise TapError(f"seq {record['seq']}: {api} without rc")
        if api in ("recv", "recvfrom"):
            conn.recv_calls += 1
        else:
            conn.send_calls += 1
        if rc == -1:
            conn.failed_calls += 1
            return
        if record.get("peek"):
            conn.peek_calls += 1     # MSG_PEEK moves no bytes
            return
        try:
            data = bytes.fromhex(record.get("hex", ""))
        except ValueError as exc:
            raise TapError(f"seq {record['seq']}: bad hex ({exc})") from None
        n = record.get("n")
        if len(data) != n or rc != n:
            raise TapError(f"seq {record['seq']}: payload length mismatch "
                           f"(rc={rc}, n={n}, hex={len(data)} B) — the "
                           f"log's own invariant is broken")
        receiving = api in ("recv", "recvfrom")
        stream = conn.inbound if receiving else conn.outbound
        stream += data
        if receiving:
            if rc == 0:
                conn.saw_eof = True  # the peer closed: inbound is complete
            conn.frames_in.extend(conn._framer.feed(bytes(data)))

    def _on_close(self, record: dict, t) -> None:
        conn = self.connections.get(record.get("sock"))
        if conn is None:
            self.ignored += 1        # a listener's close, an orphan's, …
            return
        conn.closed = True
        conn.t_close = t

    # -- views -------------------------------------------------------------------

    def host_connections(self) -> list:
        """Accepted (server-side) connections in accept order — the ones
        a gate would have served."""
        return [c for c in self.connections.values() if c.side == "server"]

    def client_connections(self) -> list:
        return [c for c in self.connections.values() if c.side == "client"]

    def connection(self, token: str) -> TappedConnection:
        return self.connections[token]


def pair_connections(server_conns, client_conns) -> list:
    """Pair host-side and joiner-side views of the SAME connections by
    inverted endpoint 4-tuples (wslog.py's pairing rule): client.local
    == server.peer and client.peer == server.local. A reconnect shows up
    as its own pair — attempts never merge."""
    pairs, used = [], set()
    for server in server_conns:
        for client in client_conns:
            if id(client) in used:
                continue
            if (client.local and client.peer and
                    client.local == server.peer and
                    client.peer == server.local):
                pairs.append((server, client))
                used.add(id(client))
                break
    return pairs


class ReplayPort:
    """A FramePort-shaped source over ONE tapped connection's recorded
    inbound frames — the socketless stand-in that lets the gate's
    serving path run unmodified. End-of-frames honors the tap's OWN
    close facts (TappedConnection.end_fact): a `close`/`eof`/`open`
    stream ends clean (recv_frame returns None); a `truncated` stream
    raises FramingError; a `reset` stream raises ConnectionResetError —
    exactly what the matching live socket would have raised. The gate's
    answers accumulate in `sent`."""

    def __init__(self, conn: TappedConnection) -> None:
        conn.finalize()
        self._frames = list(conn.frames_in)
        self.end_fact = conn.end_fact
        self._truncated = conn.carrier_truncated
        self._tail = conn.carrier_tail
        self.sent: list[Frame] = []
        self.consumed = 0
        self.truncation_hit = False
        self.reset_hit = False
        self.closed = False

    def recv_frame(self, timeout: float = 5.0) -> Optional[Frame]:
        if self.consumed < len(self._frames):
            frame = self._frames[self.consumed]
            self.consumed += 1
            return frame
        if self._truncated:
            self.truncation_hit = True
            raise FramingError(f"truncated frame tail: {self._tail} bytes")
        if self.end_fact == "reset":
            self.reset_hit = True
            raise ConnectionResetError(
                "the recorded stream ends on a failed call "
                "(recv rc -1) — the link died under the gate")
        return None

    def send_frame(self, frame: Frame) -> None:
        if self.closed:
            raise ConnectionError("send on a closed replay port")
        self.sent.append(frame)

    def close(self) -> None:
        self.closed = True


@dataclass(frozen=True)
class ReplayOutcome:
    """One replayed connection: the frames the gate read, the frames it
    answered, and those answers re-emitted as adapter-shaped `send`
    records (the diffable host half). `end_fact` is the tap fact the
    replay's end-of-stream posture rode (the teardown code the gate
    emitted is derivable from it: orderly -> 4005, lost -> 1006)."""

    conn: TappedConnection
    frames_in: tuple
    frames_out: tuple
    records_out: tuple
    truncation_hit: bool
    decision_admitted: Optional[bool]   # None = the gate never decided
    end_fact: str


def replay_connection(host, conn: TappedConnection, *,
                      t0: float = 1000.0) -> ReplayOutcome:
    """Feed ONE tapped server-side connection through `host`'s join
    boundary — the SAME `GateHost.serve_frames` path a live socket
    connection walks. The host's response frames are re-emitted as
    adapter-schema `send` records on the connection's own token."""
    if conn.side != "server":
        raise TapError(f"token {conn.token}: only accepted (server-side) "
                       f"connections cross the gate; this one is "
                       f"{conn.side or 'headless'}")
    decisions_before = len(host.gate.decisions)
    port = ReplayPort(conn)
    host.serve_frames(port, conn.peer or "?")
    records = []
    for i, frame in enumerate(port.sent):
        raw = frame_encode(frame)
        records.append({"t": round(t0 + i, 6), "tid": 1, "api": "send",
                        "sock": conn.token, "len": len(raw), "flags": 0,
                        "rc": len(raw), "local": conn.local,
                        "peer": conn.peer, "n": len(raw),
                        "hex": raw.hex()})
    admitted = None
    if len(host.gate.decisions) > decisions_before:
        admitted = host.gate.decisions[-1].admitted
    return ReplayOutcome(conn=conn, frames_in=port._frames[:port.consumed],
                         frames_out=tuple(port.sent),
                         records_out=tuple(records),
                         truncation_hit=port.truncation_hit,
                         decision_admitted=admitted,
                         end_fact=port.end_fact)


def replay_log(host, tap: AdapterTap) -> list:
    """Replay every accepted connection of a tapped log, in accept
    order. Each connection is independent — one decision per attempt,
    interleaved or sequential."""
    return [replay_connection(host, conn) for conn in tap.host_connections()]


def _self_check() -> None:
    """Log -> tap -> replay -> gate, in-process: an admitted presentation
    whose answers re-emit as adapter `send` records; a truncated join
    frame refuses bad-presentation with nothing back."""
    import tempfile
    from . import d2net_join, tickets
    from .gatehost import GateHost, joiner_snapshot_unit
    from .framing import FRAME_KIND_BINARY, FRAME_KIND_TEXT
    from .membership import MembershipReporter
    from .wire import TrafficLog

    with tempfile.TemporaryDirectory() as tmp:
        log_path = Path(tmp) / "winsock.jsonl"
        listener, token = 0x53000001, 0x53000002
        grants: list = []
        authority = tickets.TicketAuthority(deliver=grants.append, ttl=60.0)
        grant = authority.mint("g1", "tester", "chara")
        open_env = Frame.from_json({"t": "open", "ticket": grant.token})
        join = Frame.binary(d2net_join.build_join_packet(3))
        with AdapterLog(log_path) as log:
            log.t = 10.0
            log.listen(listener, backlog=25, local="0.0.0.0:4000")
            log.accept(listener, token, local="127.0.0.1:4000",
                       peer="127.0.0.1:51000")
            log.t = 11.0
            log.recv(token, frame_encode(open_env)[:3], local="127.0.0.1:4000",
                     peer="127.0.0.1:51000")
            log.recv(token, frame_encode(open_env)[3:], local="127.0.0.1:4000",
                     peer="127.0.0.1:51000")
            log.t = 12.0
            log.recv(token, frame_encode(join), local="127.0.0.1:4000",
                     peer="127.0.0.1:51000")
            log.closesocket(token)
        tap = AdapterTap()
        tap.feed_path(log_path)
        assert tap.torn_tail == 0
        conn = tap.connection(AdapterLog.token(token))
        assert [f.kind for f in conn.frames_in] == \
            [FRAME_KIND_TEXT, FRAME_KIND_BINARY]
        host = GateHost(
            game="g1", validator=tickets.TicketValidator(),
            reporter=MembershipReporter(lambda report: None, game="g1"),
            gate_log=TrafficLog(Path(tmp) / "gate.jsonl"))
        host.welcome_ctx[grant.token] = {
            "cls": "pal", "game": {"name": "g1", "difficulty": 0,
                                   "expansion": True, "hardcore": False},
            "seed": 1}
        host.validator.publish(grant)
        outcome = replay_connection(host, conn)
        assert outcome.decision_admitted is True
        assert outcome.frames_out[0].json()["t"] == "welcome"
        sent = frame_encode(outcome.frames_out[0])
        rec = outcome.records_out[0]
        assert rec["api"] == "send" and rec["hex"] == sent.hex() \
            and rec["n"] == rec["rc"] == len(sent)
        # Truncated join frame: the log's own EOF ends the stream mid-
        # frame -> bad-presentation, nothing back, the gate never decided.
        bad_path = Path(tmp) / "torn.jsonl"
        with AdapterLog(bad_path) as log:
            log.t = 20.0
            log.accept(listener, 0x53000003, local="127.0.0.1:4000",
                       peer="127.0.0.1:51001")
            log.recv(0x53000003, frame_encode(open_env),
                     local="127.0.0.1:4000", peer="127.0.0.1:51001")
            log.recv(0x53000003, frame_encode(join)[:20],
                     local="127.0.0.1:4000", peer="127.0.0.1:51001")
            log.recv(0x53000003, b"", local="127.0.0.1:4000",
                     peer="127.0.0.1:51001")
        tap2 = AdapterTap()
        tap2.feed_path(bad_path)
        bad = tap2.connection("53000003")
        assert bad.carrier_truncated and bad.carrier_tail == 20
        outcome2 = replay_connection(host, bad)
        assert outcome2.decision_admitted is None
        assert outcome2.frames_out == () and outcome2.truncation_hit
        assert host.refusals[-1]["reason"] == "bad-presentation"
    assert joiner_snapshot_unit() is not None
    print("adapter_tap: self-check ok (log->tap->gate replay admits over "
          "fragmented recvs; a truncated frame tail refuses "
          "bad-presentation with nothing back)")


if __name__ == "__main__":
    _self_check()
