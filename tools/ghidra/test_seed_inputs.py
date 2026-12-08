#!/usr/bin/env python3
"""Synthetic seed/schema, confinement, and publication tests; no game data."""

import contextlib
import io
import json
import os
from pathlib import Path
import sys
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch

import seed_functions as seeds


class SeedInputs(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        (self.root / "build").mkdir()
        (self.root / "priv").mkdir()
        self.tooldir = self.root / "tools" / "ghidra"
        self.tooldir.mkdir(parents=True)
        for script in ("export_meta.py", "export_pcode_jsonl.py"):
            (self.tooldir / script).write_text("# synthetic exporter\n")
        self.source = self.root / "build" / "seeds.json"
        self.source.write_text(json.dumps({"0x1000": ["0x2000"]}))
        self.outputs = [self.root / "build" / "new" / name
                        for name in ("meta.json", "pcode.jsonl", "summary.txt")]
        self.args = [str(path) for path in [self.source, *self.outputs]]

    def test_seed_map_and_list_sort_and_deduplicate(self):
        self.assertEqual(seeds.seed_addresses({"0x20": ["0x80"], "0x10": []}), [16, 32])
        self.assertEqual(seeds.seed_addresses([32, "0X10", "0x20", 0]), [0, 16, 32])
        self.assertEqual(seeds.seed_addresses({}), [])
        self.assertEqual(seeds.seed_addresses([]), [])

    def test_invalid_schema(self):
        bad = [None, True, "0x10", 16, [True], [-1], [1 << 64], [1.5],
               ["10"], ["0x"], [" 0x10"], ["0x-1"], {"0x10": {}},
               {"0x10": [False]}, {"10": []}, {16: []}]
        for value in bad:
            with self.subTest(value=value), self.assertRaises(ValueError):
                seeds.seed_addresses(value)

    def test_parse_four_and_five_arguments(self):
        for args in (self.args, self.args + [str(self.tooldir)]):
            candidates, outputs, tooldir = seeds.inputs(args, self.root)
            self.assertEqual(candidates, [0x1000])
            self.assertEqual(outputs, self.outputs + [self.outputs[0].parent / "seed_failed.json"])
            self.assertEqual(tooldir, self.tooldir)
        self.assertFalse(self.outputs[0].parent.exists())

    def test_wrong_arity_and_exporter_directory(self):
        for args in ([], self.args[:3], self.args + [str(self.root)], self.args * 2):
            with self.subTest(args=args), self.assertRaises(ValueError):
                seeds.inputs(args, self.root)

    def test_source_and_output_confinement(self):
        for index in range(4):
            for path in (self.root / "tracked.json", self.root / "buildish" / "x.json",
                         self.root / "build" / ".." / "escaped.json"):
                args = list(self.args)
                args[index] = str(path)
                with self.subTest(index=index, path=path), self.assertRaises(ValueError):
                    seeds.inputs(args, self.root)

    def test_private_inputs_and_outputs(self):
        source = self.root / "priv" / "seeds.json"
        source.write_text("[]")
        args = [str(source), *(str(self.root / "priv" / name)
                              for name in ("meta.json", "pcode.jsonl", "summary.txt"))]
        self.assertEqual(seeds.inputs(args, self.root)[0], [])

    def test_symlink_escape(self):
        outside = self.root / "tracked"
        outside.mkdir()
        (outside / "seeds.json").write_text("[]")
        link = self.root / "build" / "escape"
        link.symlink_to(outside, target_is_directory=True)
        for index in range(4):
            args = list(self.args)
            args[index] = str(link / "seeds.json")
            with self.subTest(index=index), self.assertRaises(ValueError):
                seeds.inputs(args, self.root)

    def test_aliased_source_outputs_and_failure_report(self):
        for index in (1, 2, 3):
            args = list(self.args)
            args[index] = args[0]
            with self.assertRaises(ValueError):
                seeds.inputs(args, self.root)
        args = list(self.args)
        args[3] = args[2]
        with self.assertRaises(ValueError):
            seeds.inputs(args, self.root)
        args[3] = str(self.outputs[0].parent / "seed_failed.json")
        with self.assertRaises(ValueError):
            seeds.inputs(args, self.root)

    def test_existing_files_and_reports_are_preserved(self):
        for path in [*self.outputs, self.outputs[0].parent / "seed_failed.json"]:
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text("existing sentinel\n")
            with self.assertRaises(ValueError):
                seeds.inputs(self.args, self.root)
            self.assertEqual(path.read_text(), "existing sentinel\n")
            path.unlink()

    def test_malformed_missing_source_or_exporter(self):
        self.source.write_text("{")
        with self.assertRaises(json.JSONDecodeError):
            seeds.inputs(self.args, self.root)
        self.source.unlink()
        with self.assertRaises(ValueError):
            seeds.inputs(self.args, self.root)
        self.source.write_text("[]")
        (self.tooldir / "export_meta.py").unlink()
        with self.assertRaises(ValueError):
            seeds.inputs(self.args, self.root)

    def test_candidate_memory_validation(self):
        def block(va):
            if va == 0x1000:
                return SimpleNamespace(isExecute=lambda: True)
            if va == 0x2000:
                return SimpleNamespace(isExecute=lambda: False)
            return None
        prog = SimpleNamespace(
            getAddressFactory=lambda: SimpleNamespace(
                getDefaultAddressSpace=lambda: SimpleNamespace(getAddress=lambda va: va)),
            getMemory=lambda: SimpleNamespace(getBlock=block))
        seeds.validate_candidates(prog, [0x1000])
        for va in (0x2000, 0x3000):
            with self.assertRaises(ValueError):
                seeds.validate_candidates(prog, [va])

    def test_seed_command_order_skips_entries_and_records_failure(self):
        events = []
        prog = SimpleNamespace(
            getAddressFactory=lambda: SimpleNamespace(
                getDefaultAddressSpace=lambda: SimpleNamespace(getAddress=lambda va: va)),
            getFunctionManager=lambda: SimpleNamespace(
                getFunctionAt=lambda va: object() if va == 0x1000 else None),
            getListing=lambda: SimpleNamespace(
                getInstructionAt=lambda va: object() if va == 0x3000 else None))

        class Disassemble:
            def __init__(self, va, restriction, follow):
                self.va = va
                self_outer.assertIsNone(restriction)
                self_outer.assertTrue(follow)

            def applyTo(self, actual_prog, actual_monitor):
                self_outer.assertIs(actual_prog, prog)
                events.append(("disassemble", self.va))
                return True

        class Create:
            def __init__(self, va):
                self.va = va

            def applyTo(self, actual_prog, actual_monitor):
                events.append(("create", self.va))
                return self.va != 0x4000

        self_outer = self
        with contextlib.redirect_stdout(io.StringIO()) as output:
            failed = seeds.seed_program(prog, object(), [0x1000, 0x2000, 0x3000, 0x4000],
                                        Disassemble, Create)
        self.assertEqual(events, [("disassemble", 0x2000), ("create", 0x2000),
                                  ("create", 0x3000), ("disassemble", 0x4000),
                                  ("create", 0x4000)])
        self.assertEqual(failed, [0x4000])
        self.assertIn("created 2 functions, 1 failed of 4 candidates", output.getvalue())

    def test_exporter_globals_and_args_are_injected(self):
        script = self.tooldir / "probe.py"
        script.write_text("assert currentProgram == 'program'\n"
                          "assert monitor == 'monitor'\n"
                          "assert getScriptArgs() == ['sample', '7']\n")
        seeds.run_export(script, [Path("sample"), 7], "program", "monitor")

    def test_synthetic_main_seeds_then_analyzes_then_exports(self):
        functions, events = set(), []
        space = SimpleNamespace(getAddress=lambda va: va)
        fm = SimpleNamespace(getFunctionAt=lambda va: va if va in functions else None,
                             getFunctionCount=lambda: len(functions))
        prog = SimpleNamespace(
            getAddressFactory=lambda: SimpleNamespace(getDefaultAddressSpace=lambda: space),
            getFunctionManager=lambda: fm,
            getListing=lambda: SimpleNamespace(getInstructionAt=lambda va: None),
            getMemory=lambda: SimpleNamespace(getBlock=lambda va: SimpleNamespace(isExecute=lambda: True)),
            events=events)

        class Disassemble:
            def __init__(self, va, restriction, follow):
                self.va = va

            def applyTo(self, actual_prog, actual_monitor):
                events.append("disassemble")
                return True

        class Create:
            def __init__(self, va):
                self.va = va

            def applyTo(self, actual_prog, actual_monitor):
                events.append("create")
                functions.add(self.va)
                return True

        def analyze(actual_prog):
            self.assertIs(actual_prog, prog)
            events.append("analyze")

        (self.tooldir / "export_meta.py").write_text(
            "import json\ncurrentProgram.events.append('meta')\n"
            "with open(getScriptArgs()[0], 'w') as fh:\n"
            "    json.dump({'function_count': currentProgram.getFunctionManager().getFunctionCount()}, fh)\n")
        (self.tooldir / "export_pcode_jsonl.py").write_text(
            "currentProgram.events.append('pcode')\n"
            "with open(getScriptArgs()[0], 'w') as fh:\n    fh.write('{}\\n')\n"
            "with open(getScriptArgs()[1], 'w') as fh:\n    fh.write('synthetic summary\\n')\n")
        modules = {"ghidra.app.cmd.disassemble": SimpleNamespace(DisassembleCommand=Disassemble),
                   "ghidra.app.cmd.function": SimpleNamespace(CreateFunctionCmd=Create)}
        with patch.dict(sys.modules, modules), patch.object(seeds, "__file__", str(self.tooldir / "seed_functions.py")):
            with contextlib.redirect_stdout(io.StringIO()) as output:
                seeds.main(self.args, prog, object(), analyze)
        self.assertEqual(events, ["disassemble", "create", "analyze", "meta", "pcode"])
        self.assertEqual(json.loads(self.outputs[0].read_text()), {"function_count": 1})
        self.assertEqual(json.loads((self.outputs[0].parent / "seed_failed.json").read_text()), [])
        self.assertIn("d2r-seed: [OK]", output.getvalue())

    def test_complete_outputs_publish_after_both_exports(self):
        _, outputs, _ = seeds.inputs(self.args, self.root)

        def exporter(script, args, prog, monitor):
            self.assertTrue(all(not path.exists() for path in outputs))
            for path in args:
                path.write_text("synthetic " + script.name + "\n")

        with patch.object(seeds, "run_export", exporter):
            seeds.export_generation(outputs, self.tooldir, None, None, [0x3000])
        self.assertEqual(json.loads(outputs[3].read_text()), ["0x3000"])
        self.assertTrue(all(path.stat().st_size for path in outputs))
        self.assertEqual(list(outputs[0].parent.glob(".seed-*")), [])

    def test_export_failure_leaves_no_published_files(self):
        _, outputs, _ = seeds.inputs(self.args, self.root)

        def exporter(script, args, prog, monitor):
            args[0].write_text("partial synthetic output")
            if script.name == "export_pcode_jsonl.py":
                raise RuntimeError("synthetic export failure")

        with patch.object(seeds, "run_export", exporter), self.assertRaises(RuntimeError):
            seeds.export_generation(outputs, self.tooldir, None, None, [])
        self.assertTrue(all(not path.exists() for path in outputs))
        self.assertEqual(list(outputs[0].parent.glob(".seed-*")), [])

    def test_empty_export_is_rejected(self):
        _, outputs, _ = seeds.inputs(self.args, self.root)
        with patch.object(seeds, "run_export", lambda *args: None), self.assertRaises(ValueError):
            seeds.export_generation(outputs, self.tooldir, None, None, [])
        self.assertTrue(all(not path.exists() for path in outputs))

    def test_publication_race_preserves_other_writer(self):
        _, outputs, _ = seeds.inputs(self.args, self.root)
        real_link = os.link

        def exporter(script, args, prog, monitor):
            for path in args:
                path.write_text("complete synthetic output")

        def race(source, destination):
            destination.write_text("other writer sentinel\n")
            real_link(source, destination)

        with patch.object(seeds, "run_export", exporter), patch.object(seeds.os, "link", race):
            with self.assertRaises(FileExistsError):
                seeds.export_generation(outputs, self.tooldir, None, None, [])
        self.assertEqual(outputs[0].read_text(), "other writer sentinel\n")
        self.assertTrue(all(not path.exists() for path in outputs[1:]))
        self.assertEqual(list(outputs[0].parent.glob(".seed-*")), [])


if __name__ == "__main__":
    unittest.main(verbosity=2)
