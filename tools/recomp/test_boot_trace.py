#!/usr/bin/env python3
"""Independent synthetic boot-graph checks; no game files are needed."""
from __future__ import annotations

import contextlib
import io
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import boot_trace as boot


class SyntheticImage:
    image_base = 0x1000

    def __init__(self, words=None, jumps=None):
        self.words = words or {}
        self.jumps = jumps or {}

    def read(self, rva, size):
        va = rva + self.image_base
        if size == 6 and va in self.jumps:
            kind, target = self.jumps[va]
            if kind == "import":
                return b"\xff\x25" + target.to_bytes(4, "little")
            delta = target - (va + 5)
            return b"\xe9" + delta.to_bytes(4, "little", signed=True) + b"\x90"
        if size == 4 and va in self.words:
            value = self.words[va]
            return value if isinstance(value, bytes) else value.to_bytes(4, "little")
        raise ValueError("synthetic unmapped address")


def pcode(entry, calls=(), ops=()):
    return {"entry": entry, "name": f"function_{entry:x}", "size": 16,
            "calls": list(calls), "ops": list(ops)}


def record(calls=(), imports=(), fnrefs=()):
    return {"name": "synthetic", "size": 16, "calls": list(calls),
            "imports": list(imports), "fnrefs": list(fnrefs), "tails": [],
            "strings": [], "callind": [], "jmpind": [], "fs": 0, "nglobals": 0}


class BootTraceTests(unittest.TestCase):
    def setUp(self):
        parent = Path(__file__).resolve().parents[2] / "build/codex-boot-fixes"
        parent.mkdir(parents=True, exist_ok=True)
        self.temp = tempfile.TemporaryDirectory(prefix="synthetic-", dir=parent)
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)

    def write(self, name, text):
        path = self.root / name
        path.write_text(text)
        return path

    def index(self, functions, to_fn=None, to_imp=None, unhandled=None):
        data = {"iat": {"12288": "SYNTH.DLL!Imported"}, "string_table": {},
                "functions": functions, "names": {},
                "thunk_fn": to_fn or {}, "thunk_imp": to_imp or {},
                "unresolved_thunks": unhandled or {}}
        path = self.write("index.json", json.dumps(data))
        return path, boot.Index(path)

    def build(self, image, bodies, thunks):
        functions = [{"entry": f["entry"], "name": f["name"], "size": f["size"],
                      "is_thunk": False} for f in bodies]
        functions += [{"entry": va, "name": f"thunk_function_{va:x}",
                       "size": size, "is_thunk": True} for va, size in thunks]
        meta = {"binary": "synthetic.exe", "image_base": 0x1000,
                "imports": [{"iat": 0x3000, "library": "SYNTH.DLL", "name": "Imported"}],
                "strings": [], "functions": functions,
                "sections": [{"name": ".rdata", "start": 0x4000, "end": 0x4fff},
                             {"name": ".data", "start": 0x5000, "end": 0x5fff}]}
        m = self.write("meta.json", json.dumps(meta))
        p = self.write("pcode.jsonl", "".join(json.dumps(f) + "\n" for f in bodies))
        with patch.object(boot, "_image", return_value=image):
            data = boot.build_index(m, p, "synthetic.exe")
        path = self.write("index.json", json.dumps(data))
        return data, path, boot.Index(path)

    def command(self, args, image=None):
        out, err = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            with patch.object(boot, "_image", return_value=image or SyntheticImage()):
                result = boot.main(args)
        return result, out.getvalue(), err.getvalue()

    def boot_doc(self, roots="", tables=""):
        return self.write("boot.toml", '[meta]\n[[stage]]\nid="start"\norder=0\n'
                          'va=0x1000\naction="lift"\nimports=[]\n' + roots + tables)

    def test_build_resolves_function_and_import_chains_for_calls_and_references(self):
        op = {"op": "COPY", "pc": 0x1000,
              "inputs": [{"space": "const", "offset": 0x1100, "size": 4}],
              "out": [{"space": "unique", "offset": 0, "size": 4}]}
        for final in ("function", "import"):
            with self.subTest(final=final):
                jumps = {0x1100: ("function", 0x1200),
                         0x1200: (final, 0x1300 if final == "function" else 0x3000)}
                bodies = [pcode(0x1000, [0x1100], [op]), pcode(0x1300)]
                data, _, idx = self.build(SyntheticImage(jumps=jumps), bodies,
                                          [(0x1100, 5), (0x1200, 6)])
                f = data["functions"]["4096"]
                self.assertEqual(f["calls"], [0x1300] if final == "function" else [])
                self.assertEqual(f["fnrefs"], [0x1300] if final == "function" else [])
                self.assertEqual(f["imports"], [0x3000] if final == "import" else [])
                self.assertEqual(len(idx.reach([0x1000])[0]), 2 if final == "function" else 1)
                self.assertEqual(list(idx.call_issues(idx.funcs)), [])

    def test_long_chain_has_no_arbitrary_eight_hop_cutoff(self):
        chain = {str(0x1100 + 16 * n): 0x1110 + 16 * n for n in range(12)}
        _, idx = self.index({"4096": record(), str(0x11c0): record()}, chain)
        self.assertEqual(idx.resolve(0x1100), 0x11c0)

    def test_legacy_index_normalizes_import_chain(self):
        _, idx = self.index({"4096": record([0x1100])},
                            {"4352": 0x1200}, {"4608": 0x3000})
        self.assertEqual(idx.funcs[0x1000]["calls"], [])
        self.assertEqual(idx.funcs[0x1000]["imports"], [0x3000])
        self.assertEqual(list(idx.call_issues([0x1000])), [])

    def test_thunk_cycle_is_reported_and_fails_check(self):
        path, idx = self.index({"4096": record([0x1100])},
                              {"4352": 0x1200, "4608": 0x1100})
        with self.assertRaisesRegex(ValueError, "thunk cycle"):
            idx.resolve(0x1100)
        result, out, _ = self.command(["check", str(path), str(self.boot_doc())])
        self.assertEqual(result, 1)
        self.assertIn("thunk cycle", out)
        self.assertIn("1 errors", out)

    def test_missing_call_is_visible_and_fails_check(self):
        path, idx = self.index({"4096": record([0x9000])})
        self.assertEqual(idx.succ(0x1000, False), [0x9000])
        self.assertEqual(idx.reach([0x1000])[0], {0x1000: 0})
        result, out, _ = self.command(["check", str(path), str(self.boot_doc())])
        self.assertEqual(result, 1)
        self.assertIn("unresolved call target 0x00009000", out)

    def test_nonjump_metadata_thunk_is_warning_not_guessed_alias(self):
        data, path, idx = self.build(SyntheticImage(),
                                     [pcode(0x1000, [0x1100]), pcode(0x1300)],
                                     [(0x1100, 18)])
        self.assertIn("4352", data["unresolved_thunks"])
        self.assertEqual(idx.resolve(0x1100), 0x1100)
        self.assertEqual(idx.reach([0x1000])[0], {0x1000: 0})
        result, out, _ = self.command(["check", str(path), str(self.boot_doc())])
        self.assertEqual(result, 0)
        self.assertIn("metadata thunk", out)
        self.assertIn("0 errors, 1 warnings", out)

    def test_tree_uses_resolved_deduplicated_roots(self):
        path, _ = self.index({"4096": record([0x1200, 0x1300]),
                              "4608": record(), "4864": record()}, {"4352": 0x1000})
        result, out, err = self.command(["reach", str(path), "--from",
                                         "0x1100,0x1000", "--depth", "1", "--tree"])
        self.assertEqual(result, 0)
        self.assertEqual([line.strip().split()[0] for line in out.splitlines()],
                         ["0x00001000", "0x00001200", "0x00001300"])
        self.assertIn("reached 3 functions", err)

    def test_stop_thunk_is_resolved_and_missing_root_is_rejected(self):
        path, idx = self.index({"4096": record([0x1300]), "4864": record()},
                              {"5120": 0x1300})
        self.assertEqual(idx.reach([0x1000], [0x1400])[0], {0x1000: 0})
        result, _, err = self.command(["reach", str(path), "--from", "0x9999"])
        self.assertEqual(result, 1)
        self.assertIn("no exported P-code function", err)

    def test_callback_enters_slice_only_when_explicitly_declared(self):
        _, idx = self.index({"4096": record(fnrefs=[0x1200]),
                             "4608": record(imports=[0x3000])})
        st = {"id": "start", "va": 0x1000, "action": "lift"}
        self.assertEqual(set(boot._slice(idx, SyntheticImage(), {}, [st])[1]), {0x1000})
        st["roots"] = [0x1200]
        results, union = boot._slice(idx, SyntheticImage(), {}, [st])
        self.assertEqual(set(union), {0x1000, 0x1200})
        self.assertEqual(results[0][2], ["SYNTH!Imported"])

    def test_unreadable_or_short_table_word_fails_check(self):
        path, _ = self.index({"4096": record()})
        doc = self.boot_doc(tables="tables=[[0x6000,1]]\n")
        for image in (SyntheticImage(), SyntheticImage(words={0x6000: b"\0\0"})):
            with self.subTest(image=image):
                result, out, _ = self.command(["check", str(path), str(doc)], image)
                self.assertEqual(result, 1)
                self.assertIn("stage start: cannot read table word 0x00006000", out)

    def test_table_zero_and_exclusions_are_valid(self):
        image = SyntheticImage(words={0x6000: 0, 0x6004: 0x1200, 0x6008: 0x1300})
        st = {"id": "start", "va": 0x1000, "tables": [[0x6000, 3]], "exclude": [0x1300]}
        self.assertEqual(boot._stage_roots(st, image), [0x1000, 0x1200])

    def test_bad_stage_order_fails_check(self):
        path, _ = self.index({"4096": record()})
        doc = self.boot_doc()
        doc.write_text(doc.read_text().replace("order=0", "order=9"))
        result, out, _ = self.command(["check", str(path), str(doc)])
        self.assertEqual(result, 1)
        self.assertIn("does not match declared position", out)

    def test_hazards_ignore_json_whitespace_and_key_order(self):
        f = {"ops": [{"op": "COPY", "inputs": [{"size": 10}], "out": [{"size": 10}]},
                     {"op": "COPY", "inputs": [{"size": 16}], "out": []},
                     {"op": "CALLOTHER", "inputs": [{"size": 4, "offset": 7}], "out": []}],
             "entry": 0x1000}
        outputs = []
        for separators in (None, (",", ":")):
            path = self.write("hazards.jsonl", json.dumps(f, separators=separators) + "\n" +
                              json.dumps({"entry": 0x9999, "ops": []}) + "\n")
            err = io.StringIO()
            with contextlib.redirect_stderr(err):
                boot._hazards(path, {0x1000: "start"})
            outputs.append(err.getvalue())
        self.assertEqual(outputs[0], outputs[1])
        self.assertIn("x87-80bit ops 1, SSE-128 ops 1 in 1 functions", outputs[0])
        self.assertIn("CALLOTHER ids {7: 1}", outputs[0])


if __name__ == "__main__":
    unittest.main()
