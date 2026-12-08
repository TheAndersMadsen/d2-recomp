#!/usr/bin/env python3
"""Guards for the resolved legacy x86 Interlocked* and WS2_32 ordinal ABI
contracts (GLM wave 1). Python stdlib only; no game data required.

Covers the catalogue rows promoted from partial/unverified to verified on
2026-10-07 (see docs/reversing/glm/ABI_CONTRACT_FIXES.md) with independently
authored expectations, plus synthetic fixture guards proving the validator
still rejects tampered, conflicting, or evidence-free contract rows.
"""
from __future__ import annotations

import copy
import json
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/recomp"))

import import_contracts as contracts  # noqa: E402

CATALOGUE = ROOT / "metadata/win32-import-contracts.json"
HANDOFF = ROOT / "build/glm-wave1/abi_contracts/verified_contracts.json"

# Independently derived expectations (sources: pinned WinSock2.h at
# win32metadata 75ec935, Wine and ReactOS ws2_32.spec, mingw-w64 gendef def).
WS2_32_EXPECT = {
    1: ("accept", 3), 2: ("bind", 3), 3: ("closesocket", 1),
    4: ("connect", 3), 5: ("getpeername", 3), 6: ("getsockname", 3),
    9: ("htons", 1), 10: ("ioctlsocket", 3), 11: ("inet_addr", 1),
    12: ("inet_ntoa", 1), 13: ("listen", 2), 15: ("ntohs", 1),
    16: ("recv", 4), 18: ("select", 5), 19: ("send", 4),
    21: ("setsockopt", 5), 23: ("socket", 3), 52: ("gethostbyname", 1),
    57: ("gethostname", 2), 111: ("WSAGetLastError", 0),
    112: ("WSASetLastError", 1), 115: ("WSAStartup", 2),
    116: ("WSACleanup", 0), 151: ("__WSAFDIsSet", 2),
}
WS2_32_EVIDENCE_SOURCES = {"sdk:WinSock2.h", "sdk:minwindef.h",
                            "wine:ws2_32.spec", "reactos:ws2_32.spec",
                            "mingw:ws2_32.def"}
INTERLOCKED_EXPECT = {
    "InterlockedIncrement": (1, 4), "InterlockedDecrement": (1, 4),
    "InterlockedExchange": (2, 8), "InterlockedCompareExchange": (3, 12),
}
NEW_SOURCES = ("wine:kernel32.spec", "reactos:kernel32.spec",
               "wine:ws2_32.spec", "reactos:ws2_32.spec",
               "mingw:ws2_32.def", "sdk:WinSock2.h")


def fixture_row(identity=("foo.dll", "Alpha"), *, convention="stdcall",
                widths=(4,), status="verified", with_convention_evidence=True):
    dll, symbol = identity
    row = {"dll": dll, "status": status, "calling_convention": convention,
           "argument_count": len(widths), "stack_bytes": sum(widths),
           "parameters": [{"name": f"arg{i}", "type": "TEST_VALUE",
                           "kind": "integer", "stack_bytes": width}
                          for i, width in enumerate(widths)],
           "return": {"type": "TEST_INT", "kind": "integer", "bits": 32},
           "evidence": [{"source": "synthetic", "locator": "fixture",
                         "facts": ["argument_count", "parameters", "return"] +
                        (["calling_convention"] if with_convention_evidence
                         else [])}],
           "notes": []}
    row["symbol" if isinstance(symbol, str) else "ordinal"] = symbol
    return row


def fixture_catalogue(*rows):
    sources = {"synthetic": {"url": "https://example.invalid/synthetic"}}
    return {"schema_version": 1, "architecture": "x86", "pointer_bits": 32,
            "sources": sources, "contracts": list(rows)}


class CatalogueResolutionTests(unittest.TestCase):
    """The committed catalogue must carry the resolved contracts."""

    @classmethod
    def setUpClass(cls):
        cls.catalogue = contracts.load_catalogue(CATALOGUE)

    def test_catalogue_loads_and_counts(self):
        counts = {}
        for row in self.catalogue.index.values():
            counts[row["status"]] = counts.get(row["status"], 0) + 1
        # 343 original 1.14b + 37 verified 1.14d (w93) + 26 verified CheckRevision.dll (w95, ADR-004).
        self.assertEqual(len(self.catalogue.index), 406)
        self.assertEqual(counts.get("unverified", 0), 0)

    def test_interlocked_exports_are_verified_stdcall(self):
        for symbol, (argc, stack) in INTERLOCKED_EXPECT.items():
            with self.subTest(symbol=symbol):
                row = self.catalogue.lookup("kernel32.dll", symbol)
                self.assertEqual(row["status"], "verified")
                self.assertEqual(row["calling_convention"], "stdcall")
                self.assertEqual(row["argument_count"], argc)
                self.assertEqual(row["stack_bytes"], stack)
                self.assertEqual(contracts.callee_pop_bytes(row), stack)

    def test_interlocked_evidence_cites_export_tables(self):
        for symbol in INTERLOCKED_EXPECT:
            row = self.catalogue.lookup("kernel32.dll", symbol)
            cited = {item["source"] for item in row["evidence"]}
            self.assertIn("wine:kernel32.spec", cited, symbol)
            self.assertIn("reactos:kernel32.spec", cited, symbol)
            # The cdecl SDK intrinsic declaration tension must be documented.
            self.assertTrue(any("CDECL_NON_WVMPURE" in note
                                for note in row["notes"]), symbol)

    def test_ws2_32_ordinals_are_verified_stdcall(self):
        for ordinal, (name, argc) in WS2_32_EXPECT.items():
            with self.subTest(ordinal=ordinal):
                row = self.catalogue.lookup("ws2_32.dll", ordinal)
                self.assertIsNotNone(row, ordinal)
                self.assertEqual(row["status"], "verified")
                self.assertEqual(row["calling_convention"], "stdcall")
                self.assertEqual(row["argument_count"], argc)
                self.assertEqual(row["stack_bytes"], 4 * argc)
                self.assertEqual(contracts.callee_pop_bytes(row), 4 * argc)
                self.assertIn(f"export {name}", row["notes"][0])

    def test_ws2_32_evidence_and_return_edges(self):
        for ordinal in WS2_32_EXPECT:
            row = self.catalogue.lookup("ws2_32.dll", ordinal)
            cited = {item["source"] for item in row["evidence"]}
            self.assertTrue(WS2_32_EVIDENCE_SOURCES <= cited, ordinal)
        self.assertEqual(
            self.catalogue.lookup("ws2_32.dll", 9)["return"]["bits"], 16)
        self.assertEqual(
            self.catalogue.lookup("ws2_32.dll", 15)["return"]["bits"], 16)
        self.assertEqual(
            self.catalogue.lookup("ws2_32.dll", 112)["return"]["kind"], "void")
        self.assertEqual(
            self.catalogue.lookup("ws2_32.dll", 112)["return"]["bits"], 0)
        self.assertEqual(
            self.catalogue.lookup("ws2_32.dll", 111)["parameters"], [])
        self.assertEqual(
            self.catalogue.lookup("ws2_32.dll", 12)["parameters"][0]["kind"],
            "value_struct")

    def test_wsock32_confusion_is_flagged_where_it_bites(self):
        for ordinal in (10, 11, 12):
            row = self.catalogue.lookup("ws2_32.dll", ordinal)
            self.assertTrue(any("WSOCK32.DLL" in note for note in row["notes"]),
                            ordinal)

    def test_new_sources_have_pinned_provenance(self):
        for source in NEW_SOURCES:
            entry = self.catalogue.data["sources"][source]
            self.assertTrue(entry["url"].startswith("https://"), source)
            self.assertEqual(len(entry.get("sha256", "")), 64, source)
            self.assertEqual(entry["checked"], "2026-10-07", source)

    def test_remaining_uncertainty_is_preserved(self):
        """Only independently verified rows were promoted; the rest stay
        honestly unresolved (15 partial Bink/Smacker; the last 3
        unverified ordinals, ijl11 #2/#3/#5, graduated wave 44)."""
        partial = sorted(key for key, row in self.catalogue.index.items()
                         if row["status"] == "partial")
        self.assertTrue(partial)
        for dll, _kind, _ident in partial:
            self.assertIn(dll, ("binkw32.dll", "smackw32.dll"))
        unverified = sorted(key for key, row in self.catalogue.index.items()
                            if row["status"] == "unverified")
        self.assertEqual(unverified, [])   # catalogue fully resolved


class FixtureGuardTests(unittest.TestCase):
    """Synthetic rows proving the validator still polices these contracts."""

    def test_verified_stdcall_ordinal_row_is_accepted(self):
        row = fixture_row(("ws2_32.dll", 9), widths=(4,))
        contracts.Catalogue(fixture_catalogue(row))  # must not raise

    def test_tampered_argument_count_is_rejected(self):
        row = fixture_row(("ws2_32.dll", 9), widths=(4, 4))
        row["argument_count"] = 2
        row["stack_bytes"] = 4  # inconsistent with two parameters
        with self.assertRaisesRegex(contracts.ContractError,
                                    "parameter widths mismatch"):
            contracts.Catalogue(fixture_catalogue(row))

    def test_conflicting_second_row_is_rejected(self):
        first = fixture_row(("ws2_32.dll", 9))
        second = copy.deepcopy(first)
        second["stack_bytes"] = 8
        second["argument_count"] = 2
        second["parameters"] = first["parameters"] * 2
        with self.assertRaisesRegex(contracts.ContractError,
                                    "conflicting contracts"):
            contracts.Catalogue(fixture_catalogue(first, second))

    def test_ordinal_row_cannot_also_carry_a_name(self):
        row = fixture_row(("ws2_32.dll", 9))
        row["symbol"] = "htons"
        with self.assertRaisesRegex(contracts.ContractError,
                                    "exactly one of symbol or ordinal"):
            contracts.Catalogue(fixture_catalogue(row))

    def test_conventional_claim_still_needs_evidence(self):
        row = fixture_row(("kernel32.dll", "InterlockedIncrement"),
                          with_convention_evidence=False)
        with self.assertRaisesRegex(contracts.ContractError,
                                    "known convention needs authoritative "
                                    "evidence"):
            contracts.Catalogue(fixture_catalogue(row))

    def test_cleanup_stakes_cdecl_vs_stdcall(self):
        cdecl = fixture_row(("kernel32.dll", "InterlockedIncrement"),
                            convention="cdecl")
        stdcall = fixture_row(("kernel32.dll", "InterlockedIncrement"))
        self.assertEqual(contracts.callee_pop_bytes(cdecl), 0)
        self.assertEqual(contracts.callee_pop_bytes(stdcall), 4)


@unittest.skipUnless(HANDOFF.exists(), "generated handoff is build/ local")
class HandoffTests(unittest.TestCase):
    """build/glm-wave1/abi_contracts/verified_contracts.json must agree with
    the committed catalogue row for row."""

    @classmethod
    def setUpClass(cls):
        cls.handoff = json.loads(HANDOFF.read_text(encoding="utf-8"))
        cls.catalogue = contracts.load_catalogue(CATALOGUE)

    def test_interlocked_handoff(self):
        entries = {e["identity"]["value"]: e
                   for e in self.handoff["kernel32_interlocked"]}
        self.assertEqual(set(entries), set(INTERLOCKED_EXPECT))
        for symbol, (argc, stack) in INTERLOCKED_EXPECT.items():
            row = self.catalogue.lookup("kernel32.dll", symbol)
            entry = entries[symbol]
            self.assertEqual(entry["callee_pop_bytes"], stack)
            self.assertEqual(entry["argument_count"], argc)
            self.assertEqual(entry["calling_convention"],
                             row["calling_convention"])

    def test_ws2_32_handoff(self):
        entries = {e["identity"]["value"]: e
                   for e in self.handoff["ws2_32_ordinals"]}
        self.assertEqual(set(entries), set(WS2_32_EXPECT))
        for ordinal, (name, argc) in WS2_32_EXPECT.items():
            entry = entries[ordinal]
            row = self.catalogue.lookup("ws2_32.dll", ordinal)
            self.assertEqual(entry["export_name"], name)
            self.assertEqual(entry["callee_pop_bytes"], 4 * argc)
            self.assertEqual(entry["callee_pop_bytes"],
                             contracts.callee_pop_bytes(row))

    def test_provenance_is_pinned(self):
        provenance = self.handoff["provenance"]
        for source in NEW_SOURCES:
            self.assertIn(source, provenance)
            self.assertEqual(len(provenance[source]["sha256"]), 64)
            self.assertTrue(provenance[source]["url"].startswith("https://"))


if __name__ == "__main__":
    unittest.main(verbosity=2)
