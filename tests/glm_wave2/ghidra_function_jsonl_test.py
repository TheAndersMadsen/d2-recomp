#!/usr/bin/env python3
"""GHIDRA_FUNCTION_JSONL — per-function extractor vs frozen exports (wave 44).

Lane glm2-ghidra-function-jsonl (bench #54). Tool:
tools/recomp/export_function_jsonl.py — turns a whole-document Ghidra
P-code export (the shape tools/ghidra/export_pcode.py / export_pcode_jsonl.py
produce, frozen by every difftest lane under build/glm2-*/) into per-function
JSONL: body summary + xrefs, one insn line per pc-grouped instruction, callee
bodies by --depth, optional raw bytes via --module.

Validation here is row-for-row equality against an INDEPENDENT recomputation
from the raw export (different algorithm, no tool code reused), plus the
Ghidra census "insns" column as a third opinion, determinism x2, and
authored-fixture coverage of depth/closure/errors/flat-module bytes.

Staging (all optional, SKIP-not-fail when absent):
  build/glm2-d2win-difftest/d2u1_pcode.json          frozen D2Win export
  build/glm2-d2win-difftest/d2win_census.json        census (insns column)
  build/glm2-d2win-difftest/sandbox/D2Win.dll        PE for --module bytes
  build/glm2-d2cmp-difftest/d2m1_pcode.json          frozen D2CMP export
  build/glm2-d2cmp-difftest/d2cmp/d2cmp_pcode.jsonl  same module, JSONL shape
  build/glm2-d2cmp-difftest/d2cmp_census.json        census
  build/glm2-d2cmp-difftest/sandbox/D2CMP.dll        PE for --module bytes
  build/glm2-storm-module-difftest/stormw1_pcode.json frozen Storm export
  build/glm2-storm-module-difftest/storm_census.json census
Reproduce (see docs/fleet/GHIDRA_FUNCTION_JSONL.md):
  python3 tests/glm_wave2/ghidra_function_jsonl_test.py -v
No Blizzard bytes are read from or written to tracked files; outputs go to
per-run temp dirs.
"""
import json
import os
import subprocess
import sys
import tempfile
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
TOOL = os.path.join(ROOT, "tools/recomp/export_function_jsonl.py")

D2WIN = "build/glm2-d2win-difftest/d2u1_pcode.json"
D2WIN_CEN = "build/glm2-d2win-difftest/d2win_census.json"
D2WIN_DLL = "build/glm2-d2win-difftest/sandbox/D2Win.dll"
D2CMP = "build/glm2-d2cmp-difftest/d2m1_pcode.json"
D2CMP_JSONL = "build/glm2-d2cmp-difftest/d2cmp/d2cmp_pcode.jsonl"
D2CMP_CEN = "build/glm2-d2cmp-difftest/d2cmp_census.json"
D2CMP_DLL = "build/glm2-d2cmp-difftest/sandbox/D2CMP.dll"
STORM = "build/glm2-storm-module-difftest/stormw1_pcode.json"
STORM_CEN = "build/glm2-storm-module-difftest/storm_census.json"

# real cross-validated functions (census insns column is the third opinion)
D2WIN_FN = "FUN_6f9119c0"        # 371 insns, 16 direct-call targets
D2WIN_GAP_FN = "FUN_6f916d60"    # 34 op-backed insns + 1 NOP gap == 35
D2CMP_FN = "FUN_6fe1c370"        # 348 insns, 14 direct-call targets
D2CMP_GAP_FN = "FUN_6fe289a0"    # 34 op-backed insns + 1 NOP gap == 35
STORM_FN = "FUN_6ffd3a50"        # 400 insns, 17 direct-call targets


def have(*rels):
    return all(os.path.exists(os.path.join(ROOT, r)) for r in rels)


def run_tool(args):
    return subprocess.run([sys.executable, TOOL] + args,
                          capture_output=True, text=True)


# ---- independent recomputation (deliberately different from the tool) -----

def load_raw(path):
    with open(os.path.join(ROOT, path)) as fh:
        first = fh.readline()
    try:
        obj = json.loads(first)
    except ValueError:
        return json.load(open(os.path.join(ROOT, path))), None
    if "functions" in obj:
        return obj, None
    return None, obj  # JSONL first line (whole file stream handled by caller)


def raw_function(path, entry):
    doc, _ = load_raw(path)
    if doc is not None:
        fns = {f["entry"]: f for f in doc["functions"]}
        return fns[entry]
    with open(os.path.join(ROOT, path)) as fh:
        for line in fh:
            rec = json.loads(line)
            if rec["entry"] == entry:
                return rec
    raise KeyError(entry)


def raw_index(path):
    """{entry: name} and {target: {caller: [pcs]}} over the WHOLE export."""
    doc, first = load_raw(path)
    names, sites = {}, {}
    if doc is not None:
        recs = doc["functions"]
    else:
        def recs():
            with open(os.path.join(ROOT, path)) as fh:
                for line in fh:
                    if line.strip():
                        yield json.loads(line)
        recs = recs()
    for rec in recs:
        names[rec["entry"]] = rec.get("name")
        for op in rec["ops"]:
            if op["op"] == "CALL" and op["inputs"] \
                    and op["inputs"][0]["space"] in ("const", "ram"):
                sites.setdefault(op["inputs"][0]["offset"], {}) \
                     .setdefault(rec["entry"], []).append(op["pc"])
    return names, sites


def raw_insns(rec):
    """pc -> ops (seq-ordered), built via groupby on a (pc, seq) sort."""
    ops = sorted(rec["ops"], key=lambda o: (o["pc"], o["seq"]))
    out = {}
    for op in ops:
        out.setdefault(op["pc"], []).append(op)
    return out


def raw_callees(rec):
    return sorted({o["inputs"][0]["offset"] for o in rec["ops"]
                   if o["op"] == "CALL" and o["inputs"]
                   and o["inputs"][0]["space"] in ("const", "ram")})


def census_insns(path, name):
    doc, _ = load_raw(path)
    return {f["name"]: f["insns"] for f in doc["functions"]}[name]


# ---------------------------------------------------------------- fixtures

def authored_export():
    """A -> B -> C chain; C calls outside the export (thunk, no body).

    A: two p-code ops at pc 0x1000 (next 0x1003), one op at pc 0x1003
    (next 0x1005), a 1-byte gap (an un-lifted NOP), then a direct CALL to
    B at pc 0x1006 (next 0x1008)."""
    def op(pc, nxt, seq, mnemonic, offs):
        return {"pc": pc, "next": nxt, "seq": seq, "op": mnemonic,
                "inputs": [{"space": "const", "offset": offs, "size": 4}],
                "out": []}

    a = {"name": "FUN_00001000", "entry": 0x1000, "size": 8, "op_count": 4,
         "ops": [op(0x1000, 0x1003, 0, "COPY", 1),
                 op(0x1000, 0x1003, 1, "INT_ADD", 2),
                 op(0x1003, 0x1005, 2, "STORE", 3),
                 # gap 0x1005..0x1006: zero-op instruction (NOP)
                 op(0x1006, 0x1008, 3, "CALL", 0x2000)],
         "jumptables": []}
    b = {"name": "FUN_00002000", "entry": 0x2000, "size": 4, "op_count": 1,
         "ops": [op(0x2000, 0x2004, 0, "CALL", 0x3000)],
         "jumptables": []}
    c = {"name": "FUN_00003000", "entry": 0x3000, "size": 4, "op_count": 1,
         "ops": [op(0x3000, 0x3004, 0, "CALL", 0x999000)],  # outside export
         "jumptables": []}
    d = {"name": "FUN_00004000", "entry": 0x4000, "size": 4, "op_count": 1,
         "ops": [op(0x4000, 0x4004, 0, "CALL", 0x999000)],
         "jumptables": []}
    doc = {"binary": "AUTHORED.bin", "language_id": "x86:LE:32:default",
           "compiler_spec": "windows", "image_base": 0,
           "function_count": 4, "op_count": 7,
           "opcode_histogram": {}, "functions": [a, b, c, d]}
    blob = bytes(range(0x20))          # flat module: byte @va == va
    return doc, blob


class AuthoredFixtureTest(unittest.TestCase):
    """Self-sufficient coverage: no build/ evidence required."""

    def setUp(self):
        self.tmp = tempfile.mkdtemp(prefix="ghidra_fn_jsonl_")
        doc, self.blob = authored_export()
        self.json_path = os.path.join(self.tmp, "authored.json")
        with open(self.json_path, "w") as fh:
            json.dump(doc, fh)
        self.jsonl_path = os.path.join(self.tmp, "authored.jsonl")
        with open(self.jsonl_path, "w") as fh:
            for rec in doc["functions"]:
                fh.write(json.dumps(rec) + "\n")
        self.blob_path = os.path.join(self.tmp, "authored.bin")
        with open(self.blob_path, "wb") as fh:
            fh.write(self.blob)

    def out(self, name):
        return os.path.join(self.tmp, name)

    def lines(self, path):
        with open(path) as fh:
            return [json.loads(l) for l in fh]

    def test_depth_0_1_and_closure(self):
        for _shape, path in (("json", self.json_path),
                             ("jsonl", self.jsonl_path)):
            run_tool(["--input", path, "--function", "FUN_00001000",
                      "--depth", "0", "--out", self.out("d0.jsonl")])
            d0 = self.lines(self.out("d0.jsonl"))
            self.assertEqual([l["entry"] for l in d0 if l["kind"] == "function"],
                             [0x1000])
            self.assertTrue(d0[1]["root"])
            run_tool(["--input", path, "--function", "0x1000",
                      "--out", self.out("d1.jsonl")])
            d1 = self.lines(self.out("d1.jsonl"))
            self.assertEqual(sorted(l["entry"] for l in d1
                                    if l["kind"] == "function"),
                             [0x1000, 0x2000])
            self.assertEqual([l["root"] for l in d1
                              if l["kind"] == "function"], [True, False])
            run_tool(["--input", path, "--function", "0x1000",
                      "--depth", "-1", "--out", self.out("dm1.jsonl")])
            dm1 = self.lines(self.out("dm1.jsonl"))
            self.assertEqual(sorted(l["entry"] for l in dm1
                                    if l["kind"] == "function"),
                             [0x1000, 0x2000, 0x3000])
        # shape parity: JSON and JSONL inputs give identical bodies
        run_tool(["--input", self.json_path, "--function", "0x1000",
                  "--out", self.out("d1_json.jsonl")])
        run_tool(["--input", self.jsonl_path, "--function", "0x1000",
                  "--out", self.out("d1_jsonl.jsonl")])
        with open(self.out("d1_json.jsonl")) as fh:
            j = fh.read()
        with open(self.out("d1_jsonl.jsonl")) as fh:
            jl = fh.read()
        self.assertEqual(
            [l for l in j.splitlines(True) if '"input"' not in l],
            [l for l in jl.splitlines(True) if '"input"' not in l])

    def test_xrefs_and_gaps(self):
        run_tool(["--input", self.json_path, "--function", "FUN_00001000",
                  "--out", self.out("x.jsonl")])
        ls = self.lines(self.out("x.jsonl"))
        fn = next(l for l in ls if l["kind"] == "function")
        self.assertEqual(fn["name"], "FUN_00001000")
        self.assertEqual(fn["end"], 0x1008)
        self.assertEqual(fn["insn_count"], 3)
        self.assertEqual(fn["zero_op_gaps"],
                         [{"start": 0x1005, "end": 0x1006, "len": 1}])
        self.assertEqual([c["target"] for c in fn["callees"]], [0x2000])
        self.assertEqual([c["caller"] for c in fn["callers"]], [])  # A->B->C
        # B's xrefs: called by A at A's pc 0x1006, calls C
        run_tool(["--input", self.json_path, "--function", "FUN_00002000",
                  "--out", self.out("xb.jsonl")])
        fb = next(l for l in self.lines(self.out("xb.jsonl"))
                  if l["kind"] == "function" and l["entry"] == 0x2000)
        self.assertEqual(fb["callers"],
                         [{"caller": 0x1000, "name": "FUN_00001000",
                           "sites": [0x1006]}])
        self.assertEqual([c["target"] for c in fb["callees"]], [0x3000])
        # the gap is NOT an insn line; insn lines carry the grouped ops
        pcs = [l["pc"] for l in ls if l["kind"] == "insn" and l["fn"] == 0x1000]
        self.assertEqual(pcs, [0x1000, 0x1003, 0x1006])
        a0 = next(l for l in ls if l["kind"] == "insn" and l["pc"] == 0x1000)
        self.assertEqual([o["op"] for o in a0["ops"]],
                         ["COPY", "INT_ADD"])
        self.assertEqual(a0["len"], 3)
        # outside-export call target: xref-only, no body pulled in
        run_tool(["--input", self.json_path, "--function", "FUN_00004000",
                  "--out", self.out("thk.jsonl")])
        thk = self.lines(self.out("thk.jsonl"))
        self.assertEqual(thk[0]["function_count"], 1)
        self.assertEqual(thk[1]["callees"],
                         [{"target": 0x999000, "name": None,
                           "in_export": False}])

    def test_flat_module_bytes(self):
        run_tool(["--input", self.json_path, "--function", "0x1000",
                  "--module", self.blob_path, "--module-base", "0x1000",
                  "--out", self.out("m.jsonl")])
        ls = self.lines(self.out("m.jsonl"))
        self.assertEqual(ls[0]["module_base"], 0x1000)
        bl = {l["pc"]: l["bytes"] for l in ls if l["kind"] == "insn"}
        self.assertEqual(bl[0x1000], "000102")   # blob[0:3] at va 0x1000
        self.assertEqual(bl[0x1003], "0304")     # blob[3:5], len 2
        self.assertEqual(bl[0x1006], "0607")     # blob[6:8] (the CALL)
        self.assertNotIn(0x1005, bl)             # gap has no insn line

    def test_error_paths(self):
        cases = [
            (["--input", self.json_path, "--function", "0xffffff00"],
             "no function with entry"),
            (["--input", self.json_path, "--function", "FUN_nope"],
             "no function named"),
        ]
        for args, frag in cases:
            r = run_tool(args + ["--out", self.out("err.jsonl")])
            self.assertEqual(r.returncode, 2, r.stderr)
            self.assertIn(frag, r.stderr)
        census = {"binary": "X", "image_base": 0, "function_count": 1,
                  "thunk_count": 0, "functions": [
                      {"name": "FUN_1", "entry": 1, "size": 4, "insns": 1,
                       "thunk": False, "calls": 0, "callind": False,
                       "computed_jump": False, "out_jump": False,
                       "float_insn": 0, "leaf": True}]}
        cpath = os.path.join(self.tmp, "census.json")
        with open(cpath, "w") as fh:
            json.dump(census, fh)
        r = run_tool(["--input", cpath, "--function", "FUN_1",
                      "--out", self.out("err2.jsonl")])
        self.assertEqual(r.returncode, 2)
        self.assertIn("census", r.stderr)

    def test_determinism_authored(self):
        for ref in ("FUN_00001000", "0x1000", "4096"):
            run_tool(["--input", self.json_path, "--function", ref,
                      "--out", self.out("det_%s.jsonl" % ref)])
        dig = []
        for ref in ("FUN_00001000", "0x1000", "4096"):
            with open(self.out("det_%s.jsonl" % ref), "rb") as fh:
                import hashlib
                dig.append(hashlib.sha256(fh.read()).hexdigest())
        self.assertEqual(len(set(dig)), 1)


# ------------------------------------------------------- frozen-export tier

class CrossValidateMixin:
    """Row-for-row equality against the independent recomputation."""

    def cross_check(self, export_rel, ref, depth="1"):
        names, sites = raw_index(export_rel)
        entry = int(ref[4:], 16) if ref.startswith("FUN_") else int(ref, 0)
        out = os.path.join(self.tmp, "xchk.jsonl")
        r = run_tool(["--input", os.path.join(ROOT, export_rel),
                      "--function", ref, "--depth", depth,
                      "--out", out])
        self.assertEqual(r.returncode, 0, r.stderr)
        with open(out) as fh:
            ls = [json.loads(l) for l in fh]
        root = next(l for l in ls if l["kind"] == "function"
                    and l["entry"] == entry)
        rec = raw_function(export_rel, entry)

        by_pc = raw_insns(rec)
        ins = [l for l in ls if l["kind"] == "insn" and l["fn"] == entry]
        self.assertEqual(root["insn_count"], len(by_pc))
        self.assertEqual(len(ins), len(by_pc))
        self.assertEqual([i["pc"] for i in ins], sorted(by_pc))
        for i in ins:                                   # row-for-row ops
            self.assertEqual(i["ops"], by_pc[i["pc"]])
            self.assertEqual(i["len"],
                             max(o["next"] for o in by_pc[i["pc"]])
                             - i["pc"])
        self.assertEqual([c["target"] for c in root["callees"]],
                         raw_callees(rec))
        self.assertEqual({c["caller"]: c["sites"] for c in root["callers"]},
                         {c: s for c, s in sites.get(entry, {}).items()})
        self.assertEqual(root["name"], names[entry])
        return root, ls


class FrozenExportTest(CrossValidateMixin, unittest.TestCase):

    def setUp(self):
        self.tmp = tempfile.mkdtemp(prefix="ghidra_fn_jsonl_real_")

    @unittest.skipUnless(have(D2WIN, D2WIN_CEN), "frozen D2Win export absent")
    def test_d2win_json_shape(self):
        root, ls = self.cross_check(D2WIN, D2WIN_FN)
        self.assertEqual(census_insns(D2WIN_CEN, root["name"]),
                         root["insn_count"])
        self.assertEqual(ls[0]["binary"], "D2Win.dll")
        # recursive root: the self-edge is an in-export callee with no
        # second body — emitted functions = 1 + in-export callees - self
        in_export = sum(1 for c in root["callees"]
                        if c["in_export"] and c["target"] != root["entry"])
        self.assertEqual(
            sum(1 for l in ls if l["kind"] == "function"), 1 + in_export)

    @unittest.skipUnless(have(D2WIN, D2WIN_DLL), "D2Win sandbox absent")
    def test_d2win_gap_and_module_bytes(self):
        out = os.path.join(self.tmp, "gap.jsonl")
        r = run_tool(["--input", os.path.join(ROOT, D2WIN),
                      "--function", D2WIN_GAP_FN,
                      "--module", os.path.join(ROOT, D2WIN_DLL),
                      "--out", out])
        self.assertEqual(r.returncode, 0, r.stderr)
        with open(out) as fh:
            ls = [json.loads(l) for l in fh]
        root = next(l for l in ls if l["kind"] == "function")
        # census counts the un-lifted NOP; the tool reports it as a gap
        self.assertEqual(root["insn_count"], 34)
        self.assertEqual(root["zero_op_gaps"],
                         [{"start": 0x6F916D87, "end": 0x6F916D88, "len": 1}])
        self.assertEqual(census_insns(D2WIN_CEN, root["name"]), 35)
        self.assertEqual(root["insn_count"]
                         + sum(g["len"] for g in root["zero_op_gaps"]), 35)
        bypc = {l["pc"]: l for l in ls if l["kind"] == "insn"}
        self.assertEqual(bypc[0x6F916D84]["bytes"], "83c9ff")  # or ecx,0xff
        self.assertEqual(bypc[0x6F916D88]["bytes"], "41")
        self.assertNotIn(0x6F916D87, bypc)                     # NOP gap

    @unittest.skipUnless(have(D2CMP, D2CMP_CEN), "frozen D2CMP export absent")
    def test_d2cmp_json_shape(self):
        root, _ = self.cross_check(D2CMP, D2CMP_FN)
        self.assertEqual(census_insns(D2CMP_CEN, root["name"]),
                         root["insn_count"])

    @unittest.skipUnless(have(D2CMP_JSONL), "frozen D2CMP JSONL absent")
    def test_d2cmp_jsonl_shape(self):
        # same module, streamed JSONL shape — must agree with the JSON export
        root, _ = self.cross_check(D2CMP_JSONL, "0x6fe1c370")
        self.assertEqual(root["insn_count"], 348)
        self.assertEqual(census_insns(D2CMP_CEN, root["name"]), 348)
        # the NOP-gap function through the JSONL shape, too
        root2, _ = self.cross_check(D2CMP_JSONL, D2CMP_GAP_FN)
        self.assertEqual(root2["insn_count"], 34)
        self.assertEqual(census_insns(D2CMP_CEN, root2["name"]), 35)
        self.assertEqual(sum(g["len"] for g in root2["zero_op_gaps"]), 1)

    @unittest.skipUnless(have(D2CMP, D2CMP_DLL), "D2CMP sandbox absent")
    def test_d2cmp_module_bytes(self):
        out = os.path.join(self.tmp, "m.jsonl")
        r = run_tool(["--input", os.path.join(ROOT, D2CMP),
                      "--function", D2CMP_GAP_FN,
                      "--module", os.path.join(ROOT, D2CMP_DLL),
                      "--out", out])
        self.assertEqual(r.returncode, 0, r.stderr)
        with open(out) as fh:
            ls = [json.loads(l) for l in fh]
        bypc = {l["pc"]: l for l in ls if l["kind"] == "insn"}
        self.assertEqual(bypc[0x6FE289C4]["bytes"], "83c9ff")
        self.assertEqual(bypc[0x6FE289C8]["bytes"], "41")

    @unittest.skipUnless(have(STORM, STORM_CEN), "frozen Storm export absent")
    def test_storm_json_shape_decimal_ref(self):
        # decimal address reference form, third lane
        root, _ = self.cross_check(STORM, "1878866512")
        self.assertEqual(root["name"], STORM_FN)
        self.assertEqual(census_insns(STORM_CEN, root["name"]),
                         root["insn_count"])

    @unittest.skipUnless(have(D2WIN), "frozen D2Win export absent")
    def test_determinism_real_exports(self):
        import hashlib
        digests = []
        for ref in (D2WIN_FN, "0x6f9119c0", "1871780288"):
            out = os.path.join(self.tmp, "det.jsonl")
            r = run_tool(["--input", os.path.join(ROOT, D2WIN),
                          "--function", ref, "--out", out])
            self.assertEqual(r.returncode, 0, r.stderr)
            with open(out, "rb") as fh:
                digests.append(hashlib.sha256(fh.read()).hexdigest())
        self.assertEqual(len(set(digests)), 1)
        # run twice, byte-identical
        outs = []
        for _ in range(2):
            out = os.path.join(self.tmp, "det2.jsonl")
            r = run_tool(["--input", os.path.join(ROOT, D2WIN),
                          "--function", D2WIN_FN, "--out", out])
            self.assertEqual(r.returncode, 0, r.stderr)
            with open(out, "rb") as fh:
                outs.append(fh.read())
        self.assertEqual(outs[0], outs[1])


if __name__ == "__main__":
    unittest.main(verbosity=2)
