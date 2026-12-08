#!/usr/bin/env python3
"""Synthetic ABI, PE integration, and CLI tests; no game data required."""
from __future__ import annotations

import copy
import contextlib
import io
import json
import struct
import tempfile
import unittest
from pathlib import Path

import import_contracts as contracts
import shim_coverage
from pe import PEError, PEImage, Import


def fixture_row(symbol="Alpha", *, dll="foo.dll", convention="stdcall", widths=(4,)):
    row = {"dll": dll, "status": "verified", "calling_convention": convention,
           "argument_count": len(widths), "stack_bytes": sum(widths),
           "parameters": [{"name": f"arg{i}", "type": "TEST_VALUE",
                           "kind": "value_struct" if width > 4 else "integer",
                           "stack_bytes": width} for i, width in enumerate(widths)],
           "return": {"type": "TEST_INT", "kind": "integer", "bits": 32},
           "evidence": [{"source": "synthetic", "locator": "synthetic test fixture",
                         "facts": ["calling_convention", "argument_count", "parameters", "return"]}],
           "notes": []}
    row["symbol" if isinstance(symbol, str) else "ordinal"] = symbol
    return row


def fixture_catalogue(*rows):
    return {"schema_version": 1, "architecture": "x86", "pointer_bits": 32,
            "sources": {"synthetic": {"url": "https://example.test/synthetic-fixture"}},
            "contracts": list(rows)}


def synthetic_pe(*, delay=False, legacy=False, machine=0x14C, delay_size=64):
    """Independently authored, non-executable PE32 with factual fake imports."""
    data = bytearray(0xA00)
    data[:2] = b"MZ"
    struct.pack_into("<I", data, 0x3C, 0x80)
    data[0x80:0x84] = b"PE\0\0"
    struct.pack_into("<HHIIIHH", data, 0x84, machine, 1, 0, 0, 0, 224, 0x102)
    optional = 0x98
    struct.pack_into("<H", data, optional, 0x10B)
    struct.pack_into("<I", data, optional + 28, 0x400000)
    struct.pack_into("<II", data, optional + 32, 0x1000, 0x200)
    struct.pack_into("<II", data, optional + 56, 0x2000, 0x200)
    struct.pack_into("<I", data, optional + 92, 16)
    struct.pack_into("<8sIIIIIIHHI", data, optional + 224,
                     b".rdata", 0x800, 0x1000, 0x800, 0x200, 0, 0, 0, 0, 0x40000040)

    def put(rva, blob):
        offset = rva - 0x1000 + 0x200
        data[offset:offset + len(blob)] = blob

    struct.pack_into("<II", data, optional + 96 + 8, 0x1000, 40)
    put(0x1000, struct.pack("<5I", 0x10C0, 0, 0, 0x1080, 0x10E0))
    put(0x1080, b"FoO.DlL\0")
    put(0x10A0, b"\0\0Alpha\0")
    put(0x10C0, struct.pack("<3I", 0x10A0, 0x80000009, 0))
    put(0x10E0, struct.pack("<3I", 0x10A0, 0x80000009, 0))
    # COM descriptor has junk data to catch incorrect use of directory 14.
    struct.pack_into("<II", data, optional + 96 + 14 * 8, 0x1600, 72)
    put(0x1600, b"NOT A DELAY IMPORT DESCRIPTOR")
    if delay:
        struct.pack_into("<II", data, optional + 96 + 13 * 8, 0x1200, delay_size)
        convert = (lambda rva: rva + 0x400000) if legacy else (lambda rva: rva)
        put(0x1200, struct.pack("<8I", 0 if legacy else 1,
                              convert(0x1280), 0, convert(0x12E0), convert(0x12C0), 0, 0, 0))
        put(0x1280, b"OTHER.DLL\0")
        put(0x12A0, b"\0\0Beta\0")
        put(0x12C0, struct.pack("<3I", convert(0x12A0), 0x8000000A, 0))
    return bytes(data)


class ImportContractTests(unittest.TestCase):
    def test_dll_case_normalization(self):
        catalogue = contracts.Catalogue(fixture_catalogue(fixture_row()))
        self.assertEqual(contracts.normalize_dll("KERNEL32.DlL"), "kernel32.dll")
        self.assertIs(catalogue.lookup("FOO.DLL", "Alpha"), catalogue.lookup("foo.dll", "Alpha"))

    def test_dll_normalization_rejects_paths_and_unicode_lookalikes(self):
        for dll in ("KERNEL32", "folder/foo.dll", "folder\\foo.dll", "foo\N{KELVIN SIGN}.dll"):
            with self.subTest(dll=dll), self.assertRaises(contracts.ContractError):
                contracts.normalize_dll(dll)

    def test_dll_scope_and_symbol_case_sensitivity(self):
        catalogue = contracts.Catalogue(fixture_catalogue(fixture_row(), fixture_row(dll="bar.dll", widths=())))
        self.assertIsNone(catalogue.lookup("foo.dll", "alpha"))
        self.assertIsNone(catalogue.lookup("missing.dll", "Alpha"))
        self.assertNotEqual(catalogue.lookup("foo.dll", "Alpha")["argument_count"],
                            catalogue.lookup("bar.dll", "Alpha")["argument_count"])

    def test_ordinals_are_not_names_or_aliases(self):
        catalogue = contracts.Catalogue(fixture_catalogue(fixture_row(9), fixture_row("9"), fixture_row("#9")))
        self.assertIn("ordinal", catalogue.lookup("FOO.DLL", 9))
        self.assertIn("symbol", catalogue.lookup("foo.dll", "9"))
        self.assertIsNone(catalogue.lookup("foo.dll", 10))
        for value in (True, -1, 65536):
            with self.assertRaises(contracts.ContractError):
                catalogue.lookup("foo.dll", value)
        self.assertEqual(contracts.import_key("foo.dll", 0), ("foo.dll", "ordinal", 0))

    def test_variadic_cdecl_caller_owns_cleanup(self):
        row = fixture_row("Print", convention="cdecl", widths=(4, 4))
        row.update(argument_count="variable", fixed_argument_count=2, stack_bytes=None)
        catalogue = contracts.Catalogue(fixture_catalogue(row))
        self.assertEqual(contracts.callee_pop_bytes(catalogue.lookup("foo.dll", "Print")), 0)
        row["calling_convention"] = "stdcall"
        with self.assertRaisesRegex(contracts.ContractError, "variadic"):
            contracts.Catalogue(fixture_catalogue(row))

    def test_fixed_cdecl_still_has_zero_callee_cleanup(self):
        row = fixture_row(convention="cdecl", widths=(8, 4))
        contracts.Catalogue(fixture_catalogue(row))
        self.assertEqual(contracts.callee_pop_bytes(row), 0)

    def test_struct_argument_count_differs_from_stack_slots(self):
        row = fixture_row(widths=(4, 8))
        contracts.Catalogue(fixture_catalogue(row))
        self.assertEqual(row["argument_count"], 2)
        self.assertEqual(contracts.callee_pop_bytes(row), 12)

    def test_unknown_imports_fail_closed(self):
        report = contracts.audit_imports([("foo.dll", "Missing", "static")],
                                        contracts.Catalogue(fixture_catalogue()))
        self.assertEqual(report["summary"]["unknown"], 1)
        self.assertEqual(report["summary"]["cleanup_known"], 0)
        self.assertIsNone(report["imports"][0]["callee_pop_bytes"])
        self.assertIsNone(report["imports"][0]["shim_implemented"])

    def test_partial_decoration_knows_only_byte_count(self):
        row = fixture_row("_Vendor@12")
        row.update(status="partial", argument_count=None, parameters=None, stack_bytes=12)
        row["return"] = None
        row["evidence"][0]["facts"] = ["calling_convention", "stack_bytes"]
        catalogue = contracts.Catalogue(fixture_catalogue(row))
        report = contracts.audit_imports([("foo.dll", "_Vendor@12", "static")], catalogue)
        self.assertEqual(report["summary"]["partial"], 1)
        self.assertEqual(report["imports"][0]["callee_pop_bytes"], 12)
        self.assertFalse(report["imports"][0]["abi_verified"])

    def test_convention_is_never_inferred_from_decoration(self):
        report = contracts.audit_imports([("foo.dll", "_Missing@28", "static")],
                                        contracts.Catalogue(fixture_catalogue()))
        self.assertIsNone(report["imports"][0]["callee_pop_bytes"])

    def test_conflicting_contracts_are_rejected(self):
        with self.assertRaisesRegex(contracts.ContractError, "conflicting contracts"):
            contracts.Catalogue(fixture_catalogue(fixture_row(), fixture_row(widths=(4, 4))))

    def test_duplicate_contracts_are_rejected(self):
        with self.assertRaisesRegex(contracts.ContractError, "duplicate contract"):
            contracts.Catalogue(fixture_catalogue(fixture_row(), fixture_row()))

    def test_conflicting_json_fields_are_rejected(self):
        with self.assertRaisesRegex(contracts.ContractError, "duplicate JSON field"):
            json.loads('{"calling_convention":"cdecl","calling_convention":"stdcall"}',
                       object_pairs_hook=contracts._unique_json)

    def test_schema_errors_do_not_silently_authorize_cleanup(self):
        base = fixture_row()
        for change in ({"status": "implemented"}, {"argument_count": True},
                       {"stack_bytes": 12}, {"return": None}, {"evidence": []},
                       {"ordinal": 9}, {"calling_convention": "fastcall"},
                       {"dll": "FOO.DLL"}, {"symbol": 9}):
            row = copy.deepcopy(base)
            row.update(change)
            with self.subTest(change=change), self.assertRaises(contracts.ContractError):
                contracts.Catalogue(fixture_catalogue(row))

    def test_ordinal_field_cannot_encode_a_name(self):
        row = fixture_row(9)
        row["ordinal"] = "9"
        with self.assertRaisesRegex(contracts.ContractError, "ordinal must be an integer"):
            contracts.Catalogue(fixture_catalogue(row))

    def test_partial_intrinsic_does_not_imply_export_cleanup(self):
        row = fixture_row()
        row.update(status="partial", calling_convention="unknown")
        catalogue = contracts.Catalogue(fixture_catalogue(row))
        self.assertIsNone(contracts.callee_pop_bytes(catalogue.lookup("foo.dll", "Alpha")))

    def test_pointer_stack_width_is_always_x86(self):
        row = fixture_row()
        row["parameters"][0].update(type="TEST_POINTER", kind="guest_pointer", stack_bytes=8)
        row["stack_bytes"] = 8
        with self.assertRaisesRegex(contracts.ContractError, "one stack slot"):
            contracts.Catalogue(fixture_catalogue(row))

    def test_pe_static_imports(self):
        self.assertEqual(contracts.image_imports(PEImage(synthetic_pe())),
                         [("FoO.DlL", "Alpha", "static"), ("FoO.DlL", 9, "static")])

    def test_delay_import_rva_and_legacy_va(self):
        for legacy in (False, True):
            with self.subTest(legacy=legacy):
                self.assertEqual(contracts.image_imports(PEImage(synthetic_pe(delay=True, legacy=legacy)))[2:],
                                 [("OTHER.DLL", "Beta", "delay"), ("OTHER.DLL", 10, "delay")])

    def test_coverage_delay_import_rva_and_legacy_va(self):
        for legacy in (False, True):
            with self.subTest(legacy=legacy):
                image = PEImage(synthetic_pe(delay=True, legacy=legacy))
                self.assertEqual(shim_coverage.delay_imports(image),
                                 [Import("OTHER.DLL", ["Beta", 10])])

    def test_coverage_cli_delay_import_rva_and_legacy_va(self):
        temporary = contracts.ROOT / "build/codex-import-contracts"
        temporary.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=temporary) as directory:
            image = Path(directory) / "synthetic.exe"
            for legacy in (False, True):
                with self.subTest(legacy=legacy):
                    image.write_bytes(synthetic_pe(delay=True, legacy=legacy))
                    with contextlib.redirect_stdout(io.StringIO()) as stdout:
                        self.assertEqual(shim_coverage.main([str(image), "--no-strings"]), 0)
                    report = stdout.getvalue()
                    self.assertIn("== OTHER.DLL (delay) — 2 import(s)", report)
                    self.assertIn("OTHER.DLL!Beta", report)
                    self.assertIn("OTHER.DLL!ordinal 10", report)
                    self.assertIn("0/2   shimmed (delay)", report)
                    self.assertIn("0/4", report)

    def test_coverage_ignores_com_descriptor(self):
        self.assertEqual(shim_coverage.delay_imports(PEImage(synthetic_pe())), [])

    def test_coverage_cli_reports_invalid_delay_table_as_input_error(self):
        temporary = contracts.ROOT / "build/codex-import-contracts"
        temporary.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=temporary) as directory:
            image = Path(directory) / "synthetic.exe"
            image.write_bytes(synthetic_pe(delay=True, delay_size=32))
            with contextlib.redirect_stderr(io.StringIO()) as stderr:
                self.assertEqual(shim_coverage.main([str(image), "--no-strings"]), 2)
            self.assertIn("unterminated", stderr.getvalue())

    def test_delay_import_requires_terminator(self):
        with self.assertRaisesRegex(PEError, "unterminated"):
            contracts.image_imports(PEImage(synthetic_pe(delay=True, delay_size=32)))

    def test_non_i386_pe_is_rejected(self):
        with self.assertRaisesRegex(PEError, "i386"):
            contracts.image_imports(PEImage(synthetic_pe(machine=0x1C0)))

    def test_registration_plan_is_unimplemented_and_deterministic(self):
        catalogue = contracts.Catalogue(fixture_catalogue(fixture_row(), fixture_row(9)))
        imports = contracts.image_imports(PEImage(synthetic_pe()))
        first = contracts.registration_plan(contracts.audit_imports(imports, catalogue))
        second = contracts.registration_plan(contracts.audit_imports(list(reversed(imports)), catalogue))
        self.assertEqual(first, second)
        for binding in first["bindings"]:
            self.assertIsNone(binding["target"])
            self.assertFalse(binding["implemented"])

    def test_output_must_remain_in_ignored_trees(self):
        for name in ("metadata/forbidden.json", "docs/forbidden.json", "build/../bad.json"):
            with self.subTest(name=name), self.assertRaises(contracts.ContractError):
                contracts._artifact_path(str(contracts.ROOT / name))
        self.assertTrue(contracts._artifact_path(str(contracts.ROOT / "build/codex-import-contracts/report.json")))

    def test_output_symlink_cannot_escape_ignored_tree(self):
        temporary = contracts.ROOT / "build/codex-import-contracts"
        temporary.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=temporary) as directory:
            link = Path(directory) / "docs-link"
            link.symlink_to(contracts.ROOT / "docs", target_is_directory=True)
            with self.assertRaises(contracts.ContractError):
                contracts._artifact_path(str(link / "forbidden.json"))

    def test_registration_plan_rejects_priv_before_writing_any_artifact(self):
        temporary = contracts.ROOT / "build/codex-import-contracts"
        temporary.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=temporary) as directory:
            folder = Path(directory)
            image, catalogue = folder / "synthetic.exe", folder / "contracts.json"
            output = folder / "report.json"
            image.write_bytes(synthetic_pe())
            catalogue.write_text(json.dumps(fixture_catalogue(fixture_row(), fixture_row(9))))
            plan = contracts.ROOT / "priv" / folder.name / "registration-plan.json"
            with contextlib.redirect_stderr(io.StringIO()) as stderr:
                result = contracts.main(["audit", str(image), "--catalogue", str(catalogue),
                                         "--output", str(output), "--registration-plan", str(plan)])
            self.assertEqual(result, 2)
            self.assertIn("registration plans must remain under ignored build/", stderr.getvalue())
            self.assertFalse(plan.exists())
            self.assertFalse(output.exists())

    def test_registration_plan_rejects_build_symlink_to_priv(self):
        temporary = contracts.ROOT / "build/codex-import-contracts"
        temporary.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=temporary) as directory:
            link = Path(directory) / "priv-link"
            link.symlink_to(contracts.ROOT / "priv", target_is_directory=True)
            with self.assertRaises(contracts.ContractError):
                contracts._artifact_path(str(link / "plan.json"), build_only=True)

    def test_cli_audit_strict_json_and_artifacts(self):
        temporary = contracts.ROOT / "build/codex-import-contracts"
        temporary.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=temporary) as directory:
            folder = Path(directory)
            image, catalogue, output = folder / "synthetic.exe", folder / "contracts.json", folder / "report.json"
            image.write_bytes(synthetic_pe())
            catalogue.write_text(json.dumps(fixture_catalogue(fixture_row(), fixture_row(9))))
            args = ["audit", str(image), "--catalogue", str(catalogue), "--json", "--strict"]
            plan = folder / "plan.json"
            with contextlib.redirect_stdout(io.StringIO()) as stdout:
                self.assertEqual(contracts.main(args + ["--output", str(output),
                                                        "--registration-plan", str(plan)]), 0)
            self.assertEqual(json.loads(stdout.getvalue()), json.loads(output.read_text()))
            self.assertTrue(all(binding["target"] is None and not binding["implemented"]
                                for binding in json.loads(plan.read_text())["bindings"]))
            first = output.read_bytes()
            with contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(contracts.main(args + ["--output", str(output)]), 0)
            self.assertEqual(first, output.read_bytes())
            catalogue.write_text(json.dumps(fixture_catalogue(fixture_row())))
            with contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(contracts.main(args), 1)

    def test_cli_invalid_catalogue_and_pe_return_two(self):
        temporary = contracts.ROOT / "build/codex-import-contracts"
        temporary.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=temporary) as directory:
            folder = Path(directory)
            path = folder / "input.json"
            path.write_text('{"schema_version":')
            with contextlib.redirect_stderr(io.StringIO()):
                self.assertEqual(contracts.main(["validate", "--catalogue", str(path)]), 2)
            path.write_text(json.dumps(fixture_catalogue()))
            image = folder / "broken.exe"
            image.write_bytes(b"synthetic non-PE input")
            with contextlib.redirect_stderr(io.StringIO()):
                self.assertEqual(contracts.main(["audit", str(image), "--catalogue", str(path)]), 2)

    def test_curated_catalogue_critical_stack_and_pointer_facts(self):
        catalogue = contracts.load_catalogue()
        expected = {"GetQueuedCompletionStatus": (5, 20), "CreateIoCompletionPort": (4, 16),
                    "GetProcAddress": (2, 8), "CreateFileA": (7, 28), "ReadFile": (5, 20),
                    "WriteFile": (5, 20), "GetProcessHeap": (0, 0), "HeapCreate": (3, 12),
                    "RtlUnwind": (4, 16), "FormatMessageA": (7, 28)}
        for symbol, counts in expected.items():
            row = catalogue.lookup("KERNEL32.DLL", symbol)
            with self.subTest(symbol=symbol):
                self.assertEqual((row["argument_count"], contracts.callee_pop_bytes(row)), counts)
        row = catalogue.lookup("user32.dll", "PtInRect")
        self.assertEqual((row["argument_count"], row["stack_bytes"]), (2, 12))
        self.assertEqual(row["parameters"][1]["kind"], "value_struct")
        row = catalogue.lookup("user32.dll", "wsprintfA")
        self.assertEqual((row["calling_convention"], row["argument_count"], contracts.callee_pop_bytes(row)),
                         ("cdecl", "variable", 0))
        row = catalogue.lookup("user32.dll", "wvsprintfA")
        self.assertEqual((row["argument_count"], contracts.callee_pop_bytes(row)), (3, 12))
        self.assertEqual(row["parameters"][2]["kind"], "guest_pointer")
        self.assertEqual(catalogue.lookup("kernel32.dll", "GetProcAddress")["parameters"][1]["kind"],
                         "guest_pointer_or_integer")
        self.assertEqual(catalogue.lookup("kernel32.dll", "GetProcAddress")["return"]["kind"],
                         "guest_pointer")
        directdraw = catalogue.lookup("ddraw.dll", "DirectDrawCreate")
        self.assertEqual(directdraw["parameters"][0]["kind"], "guest_pointer_or_integer")
        for sentinel, value in (("DDCREATE_HARDWAREONLY", 1), ("DDCREATE_EMULATIONONLY", 2)):
            with self.subTest(sentinel=sentinel):
                self.assertTrue(any(f"{sentinel}={value}" in note for note in directdraw["notes"]))
        self.assertEqual(contracts.callee_pop_bytes(catalogue.lookup("ws2_32.dll", 9)), 4)


if __name__ == "__main__":
    unittest.main(verbosity=2)
