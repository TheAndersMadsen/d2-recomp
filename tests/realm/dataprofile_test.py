#!/usr/bin/env python3
"""Tests for tools/realm/dataprofile.py (realm slice 2: the dataHash policy).

ADOPTION §9 Q9 frozen (slice-2 proposal item 3): hash = FNV-1a-32 over the
COMPILED .bin tables, in excel_compile.c's k_schemas[] order; a hosting
process computes the gate hash over a corpus directory. Item 4: hello.data
is OUR frozen dataProfile; the client identity is "d2recomp".

Slice 3 tightening (proposal item 1): the MPQ-set/version fields are
pinned, the 1.14b-meets-1.14d policy is refuse-by-default with the
operator-recompile upgrade path, and the gate legs are testable
(mismatch_leg/gate_refusal). The corpus reality is honest: a REAL compiled
corpus (excel_compile output) is hashed end-to-end when a run lane left
one on this machine; otherwise the MARKED synthetic fixture stands in.

Run:  python3 tests/realm/dataprofile_test.py
"""
from __future__ import annotations

import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))

from realm import dataprofile  # noqa: E402
from realm.dataprofile import (CANONICAL_TABLES, CorpusError,  # noqa: E402
                               FIXTURE_MARKER, GATE_LEGS, PROFILE_MPQ_SET,
                               PROFILE_POLICY, PROFILE_VERSION,
                               REAL_CORPUS_CANDIDATES, VERSION_POLICY,
                               default_data_profile, find_real_corpus,
                               fixture_corpus, gate_refusal, hash_corpus_dir,
                               mismatch_leg)
from realm.datahash import data_hash  # noqa: E402


class PolicyTests(unittest.TestCase):
    def test_canonical_tables_match_excel_compile_c(self):
        # runtime/src/excel_compile.c k_schemas[] — 36 registry entries;
        # alphabetical, with the three armor-alias entries appended.
        self.assertEqual(len(CANONICAL_TABLES), 36)
        self.assertEqual(CANONICAL_TABLES[:34],
                         tuple(sorted(CANONICAL_TABLES[:34])))
        self.assertEqual(CANONICAL_TABLES[34:], ("misc", "weapons"))
        self.assertIn("skills", CANONICAL_TABLES)
        self.assertIn("cubemain", CANONICAL_TABLES)

    def test_profile_policy_is_pinned(self):
        self.assertEqual(PROFILE_POLICY, "compiled-bin-v1")
        self.assertEqual(dataprofile.PROFILE_POLICY,
                         default_data_profile()["policy"])

    def test_hello_data_schema_agrees_with_the_registry(self):
        # messages.py validates hello.data against the same three keys.
        from realm.messages import DATA_PROFILE_KEYS
        self.assertEqual(set(default_data_profile()), set(DATA_PROFILE_KEYS))


class HashCorpusTests(unittest.TestCase):
    def _write(self, corpus: Path, contents: dict[str, bytes]) -> None:
        corpus.mkdir(parents=True, exist_ok=True)
        for name, blob in contents.items():
            (corpus / f"{name}.bin").write_bytes(blob)

    def test_hash_is_fnv_over_concatenated_bins_in_canonical_order(self):
        with tempfile.TemporaryDirectory() as tmp:
            corpus = Path(tmp) / "c"
            contents = {name: f"bin:{name}".encode()
                        for name in CANONICAL_TABLES}
            self._write(corpus, contents)
            digest, profile = hash_corpus_dir(corpus)
            self.assertEqual(digest, data_hash(
                [contents[name] for name in CANONICAL_TABLES]))
            self.assertEqual(profile["tables"], 36)
            self.assertEqual(profile["bytes"],
                             sum(len(v) for v in contents.values()))
            self.assertEqual(len(digest), 8)
            int(digest, 16)  # 8-hex renders

    def test_different_corpora_hash_differently(self):
        with tempfile.TemporaryDirectory() as tmp:
            one, two = Path(tmp) / "one", Path(tmp) / "two"
            self._write(one, {name: b"x" for name in CANONICAL_TABLES})
            self._write(two, {name: b"y" for name in CANONICAL_TABLES})
            self.assertNotEqual(hash_corpus_dir(one)[0],
                                hash_corpus_dir(two)[0])

    def test_incomplete_corpus_refused_at_the_source(self):
        with tempfile.TemporaryDirectory() as tmp:
            corpus = Path(tmp) / "partial"
            self._write(corpus, {"armor": b"x", "skills": b"x"})
            with self.assertRaises(CorpusError) as caught:
                hash_corpus_dir(corpus)
            self.assertIn("missing", str(caught.exception))
            # And an empty directory names all 36.
            empty = Path(tmp) / "empty"
            empty.mkdir()
            with self.assertRaises(CorpusError) as caught:
                hash_corpus_dir(empty)
            self.assertIn("36/36", str(caught.exception))

    def test_profile_schema_is_the_frozen_five_keys(self):
        # Slice 2 froze three keys; slice 3 pinned the MPQ-set/version
        # fields ADOPTION §6 owed (the 1.14b-meets-1.14d legs).
        profile = default_data_profile(tables=36, bytes_=4096)
        self.assertEqual(profile, {"policy": PROFILE_POLICY, "tables": 36,
                                   "bytes": 4096, "mpq": "lod-114d",
                                   "version": "1.14d"})
        # Zero-count default: drivers without a corpus of their own.
        self.assertEqual(default_data_profile()["tables"], 0)


class ClientIdentityTests(unittest.TestCase):
    def test_client_name_frozen(self):
        # Slice-2 freeze (proposal item 4): d2o sends "d2web"; ours is this.
        from realm.session import CLIENT_NAME_TODO
        self.assertEqual(CLIENT_NAME_TODO, "d2recomp")
        from realm.messages import spec_sample
        # The spec's documented d2o value stays valid at the envelope layer;
        # OUR drivers send the frozen constant.
        self.assertEqual(spec_sample("hello", "c2s")["client"], "d2web")


class MpqVersionPinTests(unittest.TestCase):
    """Slice 3 (proposal item 1): the MPQ-set/version fields of the
    dataProfile and the 1.14b-meets-1.14d policy."""

    def test_the_pins_are_the_canonical_deployment(self):
        # The 1.14d product target (RECOMP_STATE; PROVENANCE_114D's patch
        # manifests). A deployment compiled from a different set overrides
        # at the call site — the pins move WITH the deployment, never
        # silently.
        self.assertEqual(PROFILE_MPQ_SET, "lod-114d")
        self.assertEqual(PROFILE_VERSION, "1.14d")
        self.assertEqual(VERSION_POLICY, "refuse-by-default")
        self.assertEqual(default_data_profile(),
                         {"policy": PROFILE_POLICY, "tables": 0, "bytes": 0,
                          "mpq": PROFILE_MPQ_SET, "version": PROFILE_VERSION})

    def test_hash_corpus_dir_profiles_name_mpq_and_version(self):
        with tempfile.TemporaryDirectory() as tmp:
            corpus = fixture_corpus(Path(tmp) / "c", "pin")
            _digest, profile = hash_corpus_dir(corpus)
            self.assertEqual(profile["mpq"], PROFILE_MPQ_SET)
            self.assertEqual(profile["version"], PROFILE_VERSION)
        # A deployment with its own set identity overrides explicitly.
        with tempfile.TemporaryDirectory() as tmp:
            corpus = fixture_corpus(Path(tmp) / "c2", "pin")
            _digest, profile = hash_corpus_dir(corpus, mpq="lod-114b",
                                               version="1.14b")
            self.assertEqual((profile["mpq"], profile["version"]),
                             ("lod-114b", "1.14b"))

    def test_gate_legs_in_order(self):
        realm_h = "0badc0de"
        realm_p = default_data_profile()
        self.assertIsNone(mismatch_leg(realm_h, realm_p, realm_h, realm_p))
        self.assertEqual(GATE_LEGS, ("hash", "policy", "mpq", "version"))
        legs = {
            "hash": (  # §1.7.1's decision proper
                "deadbeef", realm_p),
            "policy": (realm_h, {**realm_p, "policy": "legacy-txt"}),
            "mpq": (realm_h, {**realm_p, "mpq": "lod-114b"}),
            "version": (realm_h, {**realm_p, "version": "1.14b"}),
        }
        for expected, (client_h, client_p) in legs.items():
            with self.subTest(leg=expected):
                self.assertEqual(
                    mismatch_leg(realm_h, realm_p, client_h, client_p),
                    expected)

    def test_unreadable_profile_fields_fail_their_leg(self):
        # The realm refuses what it cannot read (an old/foreign client
        # that sends no mpq/version): policy fires first on a bare dict.
        realm_p = default_data_profile()
        self.assertEqual(mismatch_leg("0badc0de", realm_p, "0badc0de", {}),
                         "policy")
        self.assertEqual(
            mismatch_leg("0badc0de", realm_p, "0badc0de",
                         {"policy": PROFILE_POLICY}),
            "mpq")

    def test_refusal_names_the_recompile_target(self):
        realm_p = default_data_profile()
        for leg in GATE_LEGS:
            with self.subTest(leg=leg):
                code, msg = gate_refusal(leg, realm_p)
                self.assertEqual(code, "dataMismatch")
                self.assertIn(PROFILE_MPQ_SET, msg)
                self.assertIn(PROFILE_VERSION, msg)
                self.assertIn("recompile", msg)
        with self.assertRaises(ValueError):
            gate_refusal("not-a-leg", realm_p)


class CorpusRealityTests(unittest.TestCase):
    """Slice 3: hash a REAL compiled corpus end-to-end when a run lane
    left one; otherwise the MARKED synthetic fixture stands in."""

    def test_fixture_is_marked_in_its_bytes_and_deterministic(self):
        with tempfile.TemporaryDirectory() as tmp:
            one = fixture_corpus(Path(tmp) / "one", "tag-a")
            two = fixture_corpus(Path(tmp) / "two", "tag-a")
            three = fixture_corpus(Path(tmp) / "three", "tag-b")
            for name in CANONICAL_TABLES:
                blob = (one / f"{name}.bin").read_bytes()
                # The marking is IN the bytes — never mistakable for data.
                self.assertTrue(blob.startswith(FIXTURE_MARKER), name)
                self.assertNotIn(b"\x00", blob)
                # Deterministic per tag; different tags differ.
                self.assertEqual(blob, (two / f"{name}.bin").read_bytes())
            h1 = hash_corpus_dir(one)[0]
            self.assertEqual(h1, hash_corpus_dir(two)[0])
            self.assertNotEqual(h1, hash_corpus_dir(three)[0])

    def test_find_real_corpus_absent_is_none(self):
        # On this box no run lane has left a compiled corpus: the finder
        # says so instead of fabricating one.
        with tempfile.TemporaryDirectory() as tmp:
            self.assertIsNone(find_real_corpus(root=Path(tmp)))
        # And a planted candidate IS found (the probe is completeness).
        with tempfile.TemporaryDirectory() as tmp:
            planted = Path(tmp) / REAL_CORPUS_CANDIDATES[0]
            fixture_corpus(planted, "planted")
            self.assertEqual(find_real_corpus(root=Path(tmp)), planted)

    def test_end_to_end_marked_fixture_through_the_hello_gate(self):
        # corpus -> hash_corpus_dir -> hello gate over the harness: the
        # same fixture corpus admits, a different one refuses dataMismatch.
        from realm.loopback import LoopbackDriver, LoopbackRealm
        from realm.session import SessionState
        with tempfile.TemporaryDirectory() as tmp:
            realm_corpus = fixture_corpus(Path(tmp) / "realm", "realm-set")
            realm_hash, realm_profile = hash_corpus_dir(realm_corpus)
            realm = LoopbackRealm(data_hash=realm_hash)
            realm.data_profile = realm_profile
            d = LoopbackDriver(realm)
            d.connect()   # the driver echoes the realm's own corpus
            self.assertTrue(d.run_until(SessionState.REALM_READY))
        with tempfile.TemporaryDirectory() as tmp:
            other = fixture_corpus(Path(tmp) / "other", "other-set")
            other_hash, other_profile = hash_corpus_dir(other)
            self.assertNotEqual(other_hash, realm_hash)
            realm = LoopbackRealm(data_hash=realm_hash)
            realm.data_profile = realm_profile
            d = LoopbackDriver(realm)
            d.session.start_connect(other_hash, data=other_profile)
            d.pump()
            self.assertIs(d.session.state, SessionState.FAILED)
            self.assertEqual(d.session.last_error["code"], "dataMismatch")
            # The refusal names the recompile target (the upgrade path).
            self.assertIn(PROFILE_VERSION, d.session.last_error["msg"])

    @unittest.skipUnless(dataprofile.find_real_corpus() is not None,
                         "no run-lane artifact with a complete compiled "
                         "corpus on this machine (build/glm2-txtbin* "
                         "absent) — the marked fixture covers the path")
    def test_end_to_end_real_compiled_corpus_through_the_gate(self):
        # The REAL excel_compile output, hashed end-to-end: complete
        # corpus -> policy hash -> the harness's hello gate admits it.
        from realm.loopback import LoopbackDriver, LoopbackRealm
        from realm.session import SessionState
        corpus = find_real_corpus()
        assert corpus is not None
        real_hash, real_profile = hash_corpus_dir(corpus)
        realm = LoopbackRealm(data_hash=real_hash)
        realm.data_profile = real_profile
        d = LoopbackDriver(realm)
        d.connect()
        self.assertTrue(d.run_until(SessionState.REALM_READY))
        self.assertEqual(d.session.last_error, None)


if __name__ == "__main__":
    unittest.main(verbosity=2)
