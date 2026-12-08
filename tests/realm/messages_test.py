#!/usr/bin/env python3
"""Tests for tools/realm/messages.py (realm slice 1: the opcode registry).

Pure stdlib unittest, mirroring tests/glm_wave2/ style. The core guarantee:
EVERY opcode the spec pins (BUNDLES §1.7.1-§1.7.4) gets an encode/decode
round-trip via a per-opcode subTest driven straight off the registry —
47 (socket, direction, opcode) rows at slice 1. Field-validation tests
assert the pinned shapes (hello version/dataHash, maxPlayers ≤ 8, the
account-name regex, presence bitmask, close codes, error codes); UNPINNED
payloads (dataProfile, realm welcome, chars elements, ticket format) are
TODO-marked in the registry and their tests SKIPPED per the unpinned rule.

Run:  python3 tests/realm/messages_test.py
"""
from __future__ import annotations

import json
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))

from realm import messages as msg  # noqa: E402
from realm.framing import Frame, StreamFramer, encode as frame_encode  # noqa: E402


class OpcodeRoundTripTests(unittest.TestCase):
    def test_every_pinned_opcode_round_trips(self):
        # The task's core requirement: one round-trip per pinned opcode,
        # driven off the registry so a new row without a test fails here.
        for (socket, direction, t), spec in sorted(msg.OPCODES.items()):
            with self.subTest(socket=socket, direction=direction, t=t,
                              ref=spec.ref):
                sample = msg.spec_sample(t, direction, socket)
                encoded = msg.encode_message(sample, direction, socket)
                wire = json.dumps(encoded).encode("utf-8")
                decoded = msg.decode_message(wire, direction, socket)
                self.assertEqual(decoded, sample)

    def test_registry_rows_carry_provenance_and_todo_marks(self):
        for spec in msg.OPCODES.values():
            with self.subTest(t=spec.t, direction=spec.direction):
                self.assertTrue(spec.ref.startswith("§"), spec.ref)
                # TODO fields may be required to EXIST (hello.data is part of
                # the pinned envelope) — what is unpinned is their CONTENT:
                # they never carry pinned sub-shape validation.
                for field in spec.todo:
                    self.assertNotIn(field, spec.nested, (spec.t, field))

    def test_samples_are_deep_copies(self):
        # Mutating one sample must never leak into the fixture table (a
        # shallow copy here let a validation test delete a nested pinned key
        # for every later consumer).
        env = msg.spec_sample("welcome", msg.S2C, msg.GAME)
        env["game"]["difficulty"] = 99
        again = msg.spec_sample("welcome", msg.S2C, msg.GAME)
        self.assertEqual(again["game"]["difficulty"], 0)

    def test_round_trip_through_the_framing_layer(self):
        # Control plane rides TEXT frames (BUNDLES §1.7): messages + framing
        # compose — envelope -> JSON text frame -> envelope.
        envelope = msg.spec_sample("gameTicket", msg.S2C)
        frame = Frame.from_json(msg.encode_message(envelope, msg.S2C))
        (back,) = StreamFramer().feed(frame_encode(frame))
        self.assertEqual(back.json()["t"], "gameTicket")


class ValidationTests(unittest.TestCase):
    def test_hello_version_pinned_to_1(self):
        env = msg.spec_sample("hello", msg.C2S)
        env["version"] = 2
        with self.assertRaises(msg.MessageError):
            msg.encode_message(env, msg.C2S)

    def test_hello_datahash_must_be_8_hex(self):
        for bad in ("", "xyz", "0011223", "001122344", 0x11223344):
            env = msg.spec_sample("hello", msg.C2S)
            env["dataHash"] = bad
            with self.assertRaises(msg.MessageError, msg=repr(bad)):
                msg.encode_message(env, msg.C2S)

    def test_creategame_maxplayers_capped_at_8(self):
        env = msg.spec_sample("createGame", msg.C2S)
        env["maxPlayers"] = 9
        with self.assertRaises(msg.MessageError):
            msg.encode_message(env, msg.C2S)
        env["maxPlayers"] = 8
        msg.encode_message(env, msg.C2S)  # exactly 8 is fine

    def test_account_name_regex_pinned(self):
        # §1.7.2: ^[A-Za-z0-9][A-Za-z0-9_\-.[\]]{1,14}$ — 2..15 chars total.
        ok = ("ab", "A1", "a" * 15, "x_y-z.[x]")
        bad = ("", "A", "1" + "a" * 15, "_lead", "a b", "a#b", "a" * 17)
        for name in ok:
            self.assertTrue(msg.ACCOUNT_NAME_RE.match(name), name)
        for name in bad:
            self.assertFalse(msg.ACCOUNT_NAME_RE.match(name), name)
        env = msg.spec_sample("login", msg.C2S)
        env["name"] = "bad name!"
        with self.assertRaises(msg.MessageError):
            msg.encode_message(env, msg.C2S)

    def test_password_min_length(self):
        env = msg.spec_sample("createAccount", msg.C2S)
        env["password"] = "xy"
        with self.assertRaises(msg.MessageError):
            msg.encode_message(env, msg.C2S)

    def test_missing_required_field_rejected(self):
        env = msg.spec_sample("login", msg.C2S)
        del env["password"]
        with self.assertRaises(msg.MessageError):
            msg.encode_message(env, msg.C2S)

    def test_queue_position_must_be_positive_int(self):
        env = msg.spec_sample("queue", msg.S2C)
        env["position"] = 0
        with self.assertRaises(msg.MessageError):
            msg.encode_message(env, msg.S2C)

    def test_ping_n_must_be_numeric(self):
        env = msg.spec_sample("ping", msg.C2S)
        env["n"] = "now"
        with self.assertRaises(msg.MessageError):
            msg.encode_message(env, msg.C2S)

    def test_direction_mismatch_rejected(self):
        # welcome is s2c-only: a client cannot send it.
        with self.assertRaises(msg.MessageError):
            msg.encode_message(msg.spec_sample("welcome", msg.S2C), msg.C2S)

    def test_unknown_opcode_rejected(self):
        with self.assertRaises(msg.MessageError):
            msg.encode_message({"t": "nonsense"}, msg.C2S)
        with self.assertRaises(msg.MessageError):
            msg.decode_message({"t": "nonsense"}, msg.S2C)

    def test_non_object_and_tless_frames_rejected(self):
        for bad in (None, [], "text", 42):
            with self.assertRaises(msg.MessageError):
                msg.decode_message(bad, msg.S2C)
        with self.assertRaises(msg.MessageError):
            msg.decode_message({"opcode": "nope"}, msg.S2C)

    def test_malformed_json_rejected(self):
        with self.assertRaises(msg.MessageError):
            msg.decode_message(b"{not json", msg.S2C)

    def test_games_entry_needs_the_adoption_pinned_keys(self):
        # ADOPTION §5.1: registry entries carry difficulty/expansion/
        # hardcore/players/maxPlayers/host (+name).
        env = msg.spec_sample("games", msg.S2C)
        del env["games"][0]["host"]
        with self.assertRaises(msg.MessageError):
            msg.encode_message(env, msg.S2C)

    def test_game_entry_maxplayers_cap_enforced(self):
        env = msg.spec_sample("games", msg.S2C)
        env["games"][0]["maxPlayers"] = 9
        with self.assertRaises(msg.MessageError):
            msg.encode_message(env, msg.S2C)

    def test_game_welcome_carries_the_pinned_game_keys(self):
        env = msg.spec_sample("welcome", msg.S2C, msg.GAME)
        del env["game"]["difficulty"]
        with self.assertRaises(msg.MessageError):
            msg.encode_message(env, msg.S2C, msg.GAME)


class TeardownCloseEnvelopeTests(unittest.TestCase):
    """The teardown close envelope on the game socket (slice 7: the guest
    consumer's pinned shape — the emitter arrived with slice 6)."""

    def test_close_is_a_pinned_game_s2c_envelope(self):
        sample = msg.spec_sample("close", msg.S2C, msg.GAME)
        self.assertEqual(sample, {"t": "close",
                                  "code": msg.CLOSE_SERVER_STOPPED})
        encoded = msg.encode_message(sample, msg.S2C, msg.GAME)
        decoded = msg.decode_message(json.dumps(encoded), msg.S2C, msg.GAME)
        self.assertEqual(decoded, sample)

    def test_close_without_code_rejected(self):
        env = msg.spec_sample("close", msg.S2C, msg.GAME)
        del env["code"]
        with self.assertRaises(msg.MessageError):
            msg.encode_message(env, msg.S2C, msg.GAME)

    def test_close_outside_the_pinned_vocabulary_rejected(self):
        # The teardown vocabulary is exactly the pinned pair; a pre-join
        # refusal emits NOTHING (§5), so no third code exists to speak.
        for bad in (1000, 4004, 4006, "4005", None):
            env = msg.spec_sample("close", msg.S2C, msg.GAME)
            env["code"] = bad
            with self.assertRaises(msg.MessageError, msg=repr(bad)):
                msg.encode_message(env, msg.S2C, msg.GAME)

    def test_both_pinned_codes_encode(self):
        for code in (msg.CLOSE_SERVER_STOPPED, msg.CLOSE_CONNECTION_LOST):
            env = {"t": "close", "code": code}
            msg.encode_message(env, msg.S2C, msg.GAME)  # must not raise

    def test_close_is_game_socket_only(self):
        # The teardown shim is the GAME socket's vocabulary; the realm
        # socket does not carry it (the client machine rejects it there).
        with self.assertRaises(msg.MessageError):
            msg.spec_sample("close", msg.S2C, msg.REALM)


class PinnedConstantsTests(unittest.TestCase):
    def test_protocol_and_timer_constants(self):
        # §1.7.1-§1.7.4 pins: version 1, 8 s connect, 10 s RPC, 10 s ping,
        # 5 s games poll, 20 s forgot-password, maxPlayers ≤ 8.
        self.assertEqual(msg.PROTOCOL_VERSION, 1)
        self.assertEqual(msg.CONNECT_TIMEOUT_S, 8)
        self.assertEqual(msg.RPC_TIMEOUT_S, 10)
        self.assertEqual(msg.PING_INTERVAL_S, 10)
        self.assertEqual(msg.FORGOT_TIMEOUT_S, 20)
        self.assertEqual(msg.GAMES_POLL_S, 5)
        self.assertEqual(msg.MAX_PLAYERS, 8)

    def test_presence_bitmask(self):
        # §1.7.3: Operator/Away/DoNotDisturb/Squelched/InGame = 1/2/4/8/16.
        self.assertEqual(msg.PRESENCE_OPERATOR, 1)
        self.assertEqual(msg.PRESENCE_AWAY, 2)
        self.assertEqual(msg.PRESENCE_DND, 4)
        self.assertEqual(msg.PRESENCE_SQUELCHED, 8)
        self.assertEqual(msg.PRESENCE_IN_GAME, 16)

    def test_close_codes_and_error_codes(self):
        self.assertEqual(msg.CLOSE_SERVER_STOPPED, 4005)
        self.assertEqual(msg.CLOSE_CONNECTION_LOST, 1006)
        self.assertEqual(msg.ERROR_DATA_MISMATCH, "dataMismatch")
        self.assertEqual(msg.ERROR_SERVER_BUSY, "serverBusy")

    def test_leaving_tombstone(self):
        self.assertEqual(msg.LEAVING_CHANNEL, "__leaving__")


class RequestReplyTests(unittest.TestCase):
    def test_every_reply_type_is_a_pinned_s2c_opcode(self):
        for req, reply in msg._REPLY_FOR.items():
            with self.subTest(req=req, reply=reply):
                self.assertIn(req, msg.C2S_OPCODES)
                self.assertIn(reply, msg.S2C_OPCODES)

    def test_known_pairings(self):
        self.assertEqual(msg.reply_type_for("login"), "loggedIn")
        self.assertEqual(msg.reply_type_for("listChars"), "chars")
        self.assertEqual(msg.reply_type_for("selectChar"), "charSelected")
        self.assertEqual(msg.reply_type_for("listGames"), "games")
        self.assertEqual(msg.reply_type_for("joinGame"), "gameTicket")
        self.assertIsNone(msg.reply_type_for("ping"))  # ping/pong is a push

    def test_error_rejects_matching_or_absent_req(self):
        # §1.7.1: any error whose req matches — or is absent — rejects.
        self.assertTrue(msg.error_rejects({"req": "login"}, "login"))
        self.assertFalse(msg.error_rejects({"req": "listChars"}, "login"))
        self.assertTrue(msg.error_rejects({}, "login"))


class GameSocketUrlTests(unittest.TestCase):
    def test_relative_path_resolved_against_realm_url(self):
        url = msg.game_socket_url("wss://realm.example/realm", "/game",
                                  "T1CK/ET=")
        self.assertEqual(url, "wss://realm.example/game?ticket=T1CK%2FET%3D")

    def test_ticket_is_percent_encoded(self):
        url = msg.game_socket_url("wss://r/realm", "/game", "a b&c=d")
        self.assertIn("ticket=a%20b%26c%3Dd", url)

    def test_existing_query_uses_ampersand(self):
        url = msg.game_socket_url("wss://r/realm", "/game?x=1", "T")
        self.assertTrue(url.endswith("&ticket=T"))

    def test_absolute_url_passed_through(self):
        url = msg.game_socket_url("wss://r/realm", "wss://other/game", "T")
        self.assertEqual(url, "wss://other/game?ticket=T")


class TodoFieldTests(unittest.TestCase):
    """Still-unpinned fields: TODO-marked in the registry; tests SKIPPED.
    (Slice 2 un-skipped hello.data, the chars/charSelected elements and the
    gameTicket token — all adoption-pinned now, with real coverage in
    AdoptionPinnedFieldTests below and in loopback_test/d2s_meta_test.)"""

    TODO_CASES = (
        ("welcome", msg.S2C, msg.REALM, "payload",
         "realm welcome payload '...' unpinned (§1.7.1)"),
    )

    def test_todo_fields_are_declared_in_the_registry(self):
        for t, direction, socket, field, _why in self.TODO_CASES:
            with self.subTest(t=t, field=field):
                self.assertIn(field, msg.spec_for(t, direction, socket).todo)

    @unittest.skip("TODO: realm welcome payload unpinned by spec (§1.7.1: "
                   "'{t:\"welcome\", ...}') — content asserted once pinned")
    def test_realm_welcome_payload(self):
        assert False, "unpinned"


class AdoptionPinnedFieldTests(unittest.TestCase):
    """Slice-2 adoption pins where the spec is silent — REAL coverage."""

    def test_hello_data_profile_schema_is_ours(self):
        # ADOPTION §9 Q9 (slice-2) + §6's mpq/version pins (slice-3):
        # hello.data is OUR frozen dataProfile; the gate stays the hash.
        env = msg.spec_sample("hello", msg.C2S)
        self.assertEqual(env["data"],
                         {"policy": "compiled-bin-v1", "tables": 0,
                          "bytes": 0, "mpq": "lod-114d",
                          "version": "1.14d"})
        msg.encode_message(env, msg.C2S)  # shape-valid

    def test_hello_data_policy_string_enforced(self):
        env = msg.spec_sample("hello", msg.C2S)
        env["data"]["policy"] = "something-else"
        with self.assertRaises(msg.MessageError):
            msg.encode_message(env, msg.C2S)

    def test_hello_data_missing_profile_keys_rejected(self):
        env = msg.spec_sample("hello", msg.C2S)
        del env["data"]["tables"]
        with self.assertRaises(msg.MessageError):
            msg.encode_message(env, msg.C2S)

    def test_chars_element_schema_is_the_adoption_shape(self):
        # ADOPTION §6 (slice 2): blob-derived metadata + creation ladder.
        expected = {"name", "cls", "level", "hardcore", "expansion",
                    "ladder"}
        sample = msg.spec_sample("chars", msg.S2C)["chars"][0]
        self.assertEqual(set(sample), expected)
        msg.encode_message(msg.spec_sample("chars", msg.S2C), msg.S2C)
        sel = msg.spec_sample("charSelected", msg.S2C)
        self.assertEqual(set(sel["char"]), expected)
        msg.encode_message(sel, msg.S2C)

    def test_chars_element_cls_must_be_a_pinned_class_code(self):
        for bad in ("PAL", "bard", "pala", 3, None):
            env = msg.spec_sample("chars", msg.S2C)
            env["chars"][0]["cls"] = bad
            with self.assertRaises(msg.MessageError, msg=repr(bad)):
                msg.encode_message(env, msg.S2C)

    def test_chars_element_requires_every_adoption_key(self):
        env = msg.spec_sample("chars", msg.S2C)
        del env["chars"][0]["ladder"]
        with self.assertRaises(msg.MessageError):
            msg.encode_message(env, msg.S2C)
        env = msg.spec_sample("charSelected", msg.S2C)
        del env["char"]["level"]
        with self.assertRaises(msg.MessageError):
            msg.encode_message(env, msg.S2C)

    def test_ticket_token_format_is_adoption_pinned_32_hex(self):
        # ADOPTION §9 Q2 (slice-2): opaque 32 lowercase hex — URL-safe for
        # ?ticket= without percent-encoding, unguessable, single-use.
        env = msg.spec_sample("gameTicket", msg.S2C)
        self.assertRegex(env["ticket"], msg.TICKET_TOKEN_RE)
        msg.encode_message(env, msg.S2C)

    def test_ticket_token_format_rejects_other_shapes(self):
        for bad in ("ticket-1-g1", "TICKET", "0f" * 15, "0F" * 16,
                    "0f" * 33, "", 12345):
            env = msg.spec_sample("gameTicket", msg.S2C)
            env["ticket"] = bad
            with self.assertRaises(msg.MessageError, msg=repr(bad)):
                msg.encode_message(env, msg.S2C)


if __name__ == "__main__":
    unittest.main(verbosity=2)
