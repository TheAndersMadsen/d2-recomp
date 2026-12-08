#!/usr/bin/env python3
"""Multi-game lane registrations (realm slice 7 / SLICE6 next item 3).

Several gatehost PROCESSES (one per game) register on ONE realm lane, and
the realm routes by game:

  * `--hosts N` registrations on the one lane listener, sequential,
    before any client traffic — the slice-2 single-host topology is the
    N=1 default, unchanged (twoprocess_test rides it);
  * each mint's lane delivery goes to the grant's OWN game's boundary —
    a g1 grant reaches g1's validator ONLY, so presenting it at the g2
    gate is refused with nothing back (`unknown` there: the token does
    not exist in that process);
  * every boundary's membership reports feed the ONE registry, so the
    per-game player counts at the realm follow each boundary's truth
    across the process split (§9 Q10, multi-process form);
  * the ONE shared lane traffic log stays contiguous (seq from 0) with
    both registrations, both ticket deliveries and both games'
    membership traffic on it — one lane, many boundaries.

The client walks ONE RealmSession over the realm socket: join g1 (P2's
gate), consume the live 4005 teardown (slice 7's guest consumer), then
the §5.4 refetch rejoins into g2 (P3's gate) on a FRESH grant — the
account moves between games hosted by two different processes, and the
registry follows it per game.

No guest boots, no Blizzard bytes: the 0x68 bytes are OUR clean-room
builder of the wave-80 layout.

Run:  python3 tests/realm/multilane_test.py
"""
from __future__ import annotations

import json
import os
import select
import socket
import subprocess
import sys
import tempfile
import time
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))

from realm import d2net_join, d2s_meta  # noqa: E402
from realm.datahash import data_hash  # noqa: E402
from realm.dataprofile import default_data_profile  # noqa: E402
from realm.gatehost import D2NetJoinClient  # noqa: E402
from realm.framing import FRAME_KIND_TEXT, Frame  # noqa: E402
from realm.session import RealmSession, SessionState  # noqa: E402
from realm.wire import FramePort  # noqa: E402

P1_TIMEOUT_S = 90
CHILD_TIMEOUT_S = 60
PAL_CLASS_ID = d2s_meta.CLASS_CODES.index("pal")


def _read_jsonl(path: Path) -> list[dict]:
    return [json.loads(line) for line in
            path.read_text().splitlines() if line.strip()]


class MultiLaneTests(unittest.TestCase):
    def test_two_gatehosts_on_one_lane_route_and_report_per_game(self):
        with tempfile.TemporaryDirectory() as tmp_name:
            tmp = Path(tmp_name)
            env = dict(os.environ,
                       PYTHONPATH=str(ROOT / "tools") + os.pathsep
                       + os.environ.get("PYTHONPATH", ""),
                       PYTHONDONTWRITEBYTECODE="1")
            p1 = subprocess.Popen(
                [sys.executable, "-m", "realm.hosting", "realm",
                 "--realm-log", str(tmp / "p1-realm.jsonl"),
                 "--lane-log", str(tmp / "p1-lane.jsonl"),
                 "--hosts", "2"],
                cwd=str(ROOT), env=env, stdout=subprocess.PIPE,
                stderr=subprocess.PIPE, text=True)
            procs: list[subprocess.Popen] = []
            gate_ports: dict[str, int] = {}
            try:
                ready = select.select([p1.stdout], [], [], P1_TIMEOUT_S)[0]
                if not ready:
                    self.fail(f"P1 never printed ports; "
                              f"stderr: {self._drain(p1)}")
                ports = json.loads(p1.stdout.readline())

                # Two gatehost PROCESSES register on the ONE lane; each
                # prints its gate port once its registration is accepted
                # (the sync point — both BEFORE any client traffic).
                for game, tag in (("g1", "p2"), ("g2", "p3")):
                    proc = subprocess.Popen(
                        [sys.executable, "-m", "realm.gatehost",
                         "--lane-port", str(ports["lane_port"]),
                         "--game", game,
                         "--gameserver-log", str(tmp / f"{tag}-gs.jsonl"),
                         "--lane-log", str(tmp / f"{tag}-lane.jsonl"),
                         "--gate-log", str(tmp / f"{tag}-gate.jsonl"),
                         "--beat-interval", "0.5"],
                        cwd=str(ROOT), env=env, stdout=subprocess.PIPE,
                        stderr=subprocess.PIPE, text=True)
                    procs.append(proc)
                    ready = select.select([proc.stdout], [], [],
                                          CHILD_TIMEOUT_S)[0]
                    if not ready:
                        self.fail(f"the {game} gate never registered")
                    gate_ports[game] = \
                        json.loads(proc.stdout.readline())["port"]

                # ONE client session walks the realm socket (the sender
                # puts every outbound envelope on the real socket).
                client = FramePort.connect("127.0.0.1", ports["realm_port"],
                                           timeout=15.0)
                session = RealmSession(sender=lambda env: client.send_frame(
                    Frame.from_json(env)))
                session.start_connect(data_hash([b"00112233"]),
                                      data=default_data_profile())
                self._until_state(session, client, SessionState.REALM_READY)
                session.login("tester", "pw3")
                self._until_state(session, client, SessionState.AUTHENTICATED)
                session.select_char("chara")
                self._until_state(session, client, SessionState.CHAR_SELECTED)

                # -- join g1 (hosted by P2) ------------------------------
                session.create_game("g1")
                self._until_state(session, client, SessionState.TICKETED)
                t1 = session.ticket["ticket"]

                # The grant was routed to g1's process ONLY: presenting it
                # at the g2 gate is refused with NOTHING back — the token
                # does not exist in that process's validator.
                wrong = D2NetJoinClient("127.0.0.1", gate_ports["g2"])
                wrong.present(t1, d2net_join.build_join_packet(PAL_CLASS_ID))
                with self.assertRaises(ConnectionError):
                    wrong.recv_welcome()
                wrong.close()

                # The right gate admits; the machine walks the REAL bytes.
                session.open_game_socket()
                guest1 = D2NetJoinClient("127.0.0.1", gate_ports["g1"])
                guest1.present(t1, d2net_join.build_join_packet(PAL_CLASS_ID))
                session.on_game_envelope(guest1.recv_welcome())
                self.assertIs(session.state, SessionState.IN_GAME)
                self.assertTrue(guest1.recv_snapshot())

                # The boundary's word crossed the lane to the ONE registry.
                self._await_players(session, client, "g1", 1)

                # -- the orderly teardown, consumed by the guest ----------
                guest1._port.sock.shutdown(socket.SHUT_WR)  # noqa: SLF001
                close = guest1._port.recv_frame(10.0)  # noqa: SLF001
                guest1.close()
                self.assertEqual(close.json(), {"t": "close", "code": 4005})
                session.on_game_envelope(close.json())
                self.assertIs(session.state, SessionState.GAME_CLOSED)
                self.assertIsNone(session.ticket)            # the burn
                self.assertEqual(session.reconnect_plan()["saved"], True)
                self._await_players(session, client, "g1", 0)  # the leave

                # -- §5.4 refetch: rejoin into g2 (the OTHER process) -----
                # Back in the lobby from GAME_CLOSED: create the second
                # game; the fresh gameTicket re-arms the machine.
                session.create_game("g2")
                self._until_state(session, client, SessionState.TICKETED)
                t2 = session.ticket["ticket"]
                self.assertNotEqual(t2, t1)   # a FRESH mint — never reuse
                session.open_game_socket()
                guest2 = D2NetJoinClient("127.0.0.1", gate_ports["g2"])
                guest2.present(t2, d2net_join.build_join_packet(PAL_CLASS_ID))
                session.on_game_envelope(guest2.recv_welcome())
                self.assertIs(session.state, SessionState.IN_GAME)
                self._await_players(session, client, "g2", 1)
                # g1 stayed empty through the g2 admission: per-game
                # counts, one registry, two boundary processes.
                self.assertEqual(self._games(session, client),
                                 {"g1": 0, "g2": 1})

                guest2.close()
                self._await_players(session, client, "g2", 0)

                client.close()   # the realm's client socket ends P1's loop
            finally:
                statuses = self._reap(p1, procs)

            # -- the gatehost status lines (they exited on the lane EOF
            #    when P1 tore the lane down) -----------------------------
            by_game = {game: statuses[id(proc)] for proc, game
                       in zip(procs, ("g1", "g2"))}
            self.assertTrue(by_game["g1"].get("ok"), by_game)
            self.assertTrue(by_game["g2"].get("ok"), by_game)
            self.assertEqual(by_game["g1"]["admissions"], ["chara"])
            self.assertEqual(by_game["g1"]["refused_reasons"], [])
            self.assertEqual(by_game["g1"]["teardown_codes"], [4005])
            # g2 saw the wrong-gate attempt (unknown — the token never
            # crossed to it), its own admission, and its own 4005.
            self.assertEqual(by_game["g2"]["admissions"], ["chara"])
            self.assertEqual(by_game["g2"]["refused_reasons"], ["unknown"])
            self.assertEqual(by_game["g2"]["teardown_codes"], [4005])
            # Both boundaries saw the registry ack their reports (1 and 0
            # crossed back to each) — the closed §9 Q10 loop, per game.
            self.assertIn(1, by_game["g1"]["registry_players_seen"])
            self.assertIn(0, by_game["g1"]["registry_players_seen"])
            self.assertIn(1, by_game["g2"]["registry_players_seen"])
            self.assertIn(0, by_game["g2"]["registry_players_seen"])

            # The gate LOGS stay decisions-only, tokens never enter.
            g1_log = _read_jsonl(tmp / "p2-gate.jsonl")
            self.assertEqual([(r["admitted"], r["reason"]) for r in g1_log],
                             [(True, None)])
            g2_log = _read_jsonl(tmp / "p3-gate.jsonl")
            self.assertEqual([(r["admitted"], r["reason"]) for r in g2_log],
                             [(False, "unknown"), (True, None)])
            for path in ("p2-gate.jsonl", "p3-gate.jsonl"):
                self.assertNotIn(t1, (tmp / path).read_text())
                self.assertNotIn(t2, (tmp / path).read_text())

            # The ONE shared lane log: contiguous seq; both registrations,
            # both ticket deliveries, membership traffic from BOTH games.
            lane = _read_jsonl(tmp / "p1-lane.jsonl")
            self.assertEqual([r["seq"] for r in lane],
                             list(range(len(lane))))
            opcodes = [r.get("opcode") for r in lane]
            self.assertEqual(opcodes.count("host"), 2)
            self.assertEqual(opcodes.count("hosted"), 2)
            self.assertEqual(opcodes.count("ticket"), 2)
            self.assertIn("membership", opcodes)
            self.assertIn("membership-ack", opcodes)

    # -- helpers ---------------------------------------------------------------

    def _reap(self, p1: subprocess.Popen,
              procs: list[subprocess.Popen]) -> dict[int, dict]:
        """Wait every child out (the gatehosts exit on the lane EOF when
        P1 tears the lane down) and parse each gatehost's final status
        line. Returns {id(proc): status}."""
        statuses: dict[int, dict] = {}
        for proc in (*procs, p1):
            try:
                out, _err = proc.communicate(timeout=30)
            except subprocess.TimeoutExpired:
                proc.kill()
                out, _err = proc.communicate()
            if proc is p1:
                continue
            lines = [line for line in (out or "").splitlines()
                     if line.strip()]
            statuses[id(proc)] = json.loads(lines[-1]) if lines else {}
        for proc in (*procs, p1):
            for stream in (proc.stdout, proc.stderr):
                if stream is not None:
                    try:
                        stream.close()
                    except (OSError, ValueError):
                        pass
        return statuses

    @staticmethod
    def _drain(proc: subprocess.Popen) -> str:
        try:
            proc.terminate()
            _, err = proc.communicate(timeout=10)
        except (subprocess.TimeoutExpired, ValueError):
            err = ""
        return err if isinstance(err, str) else (err or "").decode(
            errors="replace")

    def _until_state(self, session: RealmSession, client: FramePort,
                     state: SessionState, timeout: float = 15.0) -> None:
        deadline = time.monotonic() + timeout
        while session.state is not state and time.monotonic() < deadline:
            frame = client.recv_frame(
                timeout=max(0.1, min(deadline - time.monotonic(), 15.0)))
            if frame is None:
                raise ConnectionError("realm closed the connection")
            self.assertEqual(frame.kind, FRAME_KIND_TEXT)
            session.on_envelope(frame.json())
        self.assertIs(session.state, state)

    def _games(self, session: RealmSession, client: FramePort
               ) -> dict[str, int]:
        session.list_games()
        deadline = time.monotonic() + 10.0
        while time.monotonic() < deadline:
            frame = client.recv_frame(timeout=10.0)
            if frame is None:
                raise ConnectionError("realm closed the connection")
            env = frame.json()
            if env.get("t") == "games":
                return {g["name"]: g["players"] for g in env["games"]}
        raise TimeoutError("games reply never came")

    def _await_players(self, session: RealmSession, client: FramePort,
                       game: str, players: int,
                       timeout: float = 10.0) -> None:
        """The report crosses the lane asynchronously (the boundary's
        thread -> the realm's serve loop): poll the realm's own games
        list until the registry shows the boundary's truth."""
        deadline = time.monotonic() + timeout
        last: dict[str, int] = {}
        while time.monotonic() < deadline:
            last = self._games(session, client)
            if last.get(game) == players:
                return
            time.sleep(0.05)
        self.fail(f"registry never showed {game} players={players} "
                  f"(last: {last})")


if __name__ == "__main__":
    unittest.main()
