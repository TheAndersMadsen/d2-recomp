#!/usr/bin/env python3
"""Synthetic regressions for make_recovery_manifest.py; no game bytes.

Every fixture is authored inside ignored build/w24-overlay-manifest/tests/
in a unique per-run directory: a one-function PE/P-code base, an authored gap
export, and authored recovery groups. Several tests additionally validate the
generated manifest through the real consumer (build_game.load_manifest_inputs)
to prove schema compatibility without lifting, compiling, booting or touching
any canonical file.
"""
from __future__ import annotations

import contextlib
import io
import json
import shutil
import sys
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parents[2] / "tools/recomp"
if str(TOOLS) not in sys.path:
    sys.path.insert(0, str(TOOLS))

import build_game as build                                   # noqa: E402
import make_recovery_manifest as mrm                         # noqa: E402
from make_fib_pe import build_pe                             # noqa: E402

BASE_ENTRY = 0x401000
GROUP_A_ENTRY = 0x401010
GAP_ENTRY = 0x401020
GROUP_B_ENTRY = 0x401030
SIBLING_ENTRY = 0x401050


def base_function(entry: int, name: str) -> dict:
    const = {"space": "const", "offset": 7, "size": 4}
    return {"entry": entry, "name": name, "ops": [
        {"pc": entry, "next": entry + 5, "seq": 0, "op": "COPY",
         "inputs": [const],
         "out": [{"space": "register", "offset": 0, "size": 4}]},
        {"pc": entry + 5, "next": entry + 6, "seq": 0, "op": "RETURN",
         "inputs": [const], "out": None}]}


class RecoveryManifestTests(unittest.TestCase):
    def setUp(self):
        parent = build.ROOT / "build/w24-overlay-manifest/tests"
        parent.mkdir(parents=True, exist_ok=True)
        temp = tempfile.TemporaryDirectory(prefix="mrm-", dir=parent)
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)

    # -- fixture helpers ---------------------------------------------------

    def write(self, path: Path, text: str) -> Path:
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8")
        return path

    def tree(self) -> dict:
        """Authored base plus two recovery groups and an unlisted sibling."""
        image = self.root / "synthetic.exe"
        image.write_bytes(build_pe(b"\xb8\x07\0\0\0\xc3"))
        pcode = self.write(self.root / "base.jsonl",
                           json.dumps(base_function(BASE_ENTRY, "synthetic"))
                           + "\n")
        meta = self.write(self.root / "meta.json", json.dumps(
            {"functions": [{"name": "FUN_00401000", "entry": BASE_ENTRY}]}))
        gaps = self.write(self.root / "gaps.jsonl",
                          '{"alt_seeds": [], "note": "authored"}\n'
                          + json.dumps(base_function(GAP_ENTRY, "authored_gap"))
                          + "\n")
        groups = {}
        for name, entry in (("group-a", GROUP_A_ENTRY),
                            ("group-b", GROUP_B_ENTRY),
                            ("sibling-unlisted", SIBLING_ENTRY)):
            directory = self.root / name
            self.write(directory / "decoded.jsonl",
                       json.dumps(base_function(entry, f"recovered_{name}"))
                       + "\n")
            self.write(directory / "recovery.json",
                       json.dumps({"authored": True, "group": name}) + "\n")
            groups[name] = directory
        return {"pcode": pcode, "meta": meta, "image": image, "gaps": gaps,
                "groups": groups}

    def run_tool(self, tree, out: Path, extra=None):
        args = ["--pcode", str(tree["pcode"]), "--meta", str(tree["meta"]),
                "--image", str(tree["image"]),
                "--gaps", str(tree["gaps"]),
                "--recovery", str(tree["groups"]["group-a"]),
                "--recovery", str(tree["groups"]["group-b"]),
                "--out", str(out)] + (extra or [])
        err, out_text = io.StringIO(), io.StringIO()
        with contextlib.redirect_stderr(err), \
                contextlib.redirect_stdout(out_text):
            rc = mrm.main(args)
        return rc, err.getvalue() + out_text.getvalue()

    def consumer_load(self, tree, out: Path):
        (module, _, _, _), provenance = build.load_manifest_inputs(
            out, tree["pcode"], tree["meta"], tree["image"],
            out.parent / "consumer-output")
        return module, provenance

    # -- happy path --------------------------------------------------------

    def test_generates_schema_v1_manifest_the_consumer_accepts(self):
        tree = self.tree()
        out = self.root / "out" / "supplements.json"
        rc, err = self.run_tool(tree, out)
        self.assertEqual(rc, 0, err)
        doc = json.loads(out.read_text())
        self.assertEqual(doc["schema_version"], 1)
        self.assertEqual(doc["image"],
                         {"sha256": build.file_sha256(tree["image"]),
                          "image_base": 0x400000, "machine": 0x14C})
        self.assertEqual(doc["pcode_sha256"],
                         build.file_sha256(tree["pcode"]))
        self.assertEqual(doc["meta_sha256"], build.file_sha256(tree["meta"]))
        rows = doc["supplements"]
        self.assertEqual([row["entries"] for row in rows],
                         [[GAP_ENTRY], [GROUP_A_ENTRY], [GROUP_B_ENTRY]])
        for row in rows:
            self.assertRegex(row["sha256"], r"^[0-9a-f]{64}$")
            self.assertTrue(row["provenance"]["description"].strip())
        self.assertEqual(rows[0]["provenance"]["sha256"],
                         build.file_sha256(tree["gaps"]))
        self.assertEqual(rows[1]["provenance"]["sha256"],
                         build.file_sha256(
                             tree["groups"]["group-a"] / "recovery.json"))
        module, provenance = self.consumer_load(tree, out)
        for entry in (BASE_ENTRY, GROUP_A_ENTRY, GAP_ENTRY, GROUP_B_ENTRY):
            self.assertIn(entry, module.functions)
        self.assertEqual(provenance["unique_supplements"], 3)

    def test_regeneration_is_byte_identical_and_idempotent(self):
        tree = self.tree()
        first = self.root / "out1" / "supplements.json"
        second = self.root / "out2" / "supplements.json"
        rc, err = self.run_tool(tree, first)
        self.assertEqual(rc, 0, err)
        original = first.read_bytes()
        rc, err = self.run_tool(tree, first)          # same destination
        self.assertEqual(rc, 0, err)
        self.assertEqual(first.read_bytes(), original)
        self.assertIn("identical rewrite", err)
        rc, err = self.run_tool(tree, second)         # equal-depth sibling
        self.assertEqual(rc, 0, err)
        self.assertEqual(second.read_bytes(), original)
        self.assertFalse(
            list(first.parent.glob("*.tmp")),
            "no temporary files may survive a manifest write")

    def test_report_freezes_input_hashes(self):
        tree = self.tree()
        out = self.root / "out" / "supplements.json"
        rc, err = self.run_tool(tree, out)
        self.assertEqual(rc, 0, err)
        report = json.loads(
            out.with_name("supplements.report.json").read_text())
        by_path = {record["resolved_path"]: record for record in
                   report["inputs"]}
        self.assertEqual(
            by_path[str(tree["pcode"].resolve())]["role"], "pcode")
        self.assertEqual(
            by_path[str((tree["groups"]["group-a"]
                         / "decoded.jsonl").resolve())]["sha256"],
            build.file_sha256(tree["groups"]["group-a"] / "decoded.jsonl"))
        self.assertEqual(
            by_path[str((tree["groups"]["group-a"]
                         / "recovery.json").resolve())]["role"], "evidence")
        self.assertEqual(
            [record["role"] for record in report["inputs"]].count("supplement"),
            2)
        self.assertEqual(report["checks"]["explicit_recovery_directories"],
                         [str(tree["groups"]["group-a"].resolve()),
                          str(tree["groups"]["group-b"].resolve())])

    # -- drift stop --------------------------------------------------------

    def test_input_drift_between_freeze_and_write_aborts_cleanly(self):
        tree = self.tree()
        out = self.root / "out" / "supplements.json"
        original = mrm.Input.reverify
        def drifted(self):
            return "ff" * 32 if self.role == "supplement" else None
        mrm.Input.reverify = drifted
        try:
            rc, err = self.run_tool(tree, out)
        finally:
            mrm.Input.reverify = original
        self.assertEqual(rc, 2)
        self.assertIn("input drift detected", err)
        self.assertFalse(out.exists(), "no manifest may be written on drift")
        self.assertFalse(out.with_name("supplements.report.json").exists())

    def test_consumer_rejects_post_generation_supplement_mutation(self):
        tree = self.tree()
        out = self.root / "out" / "supplements.json"
        rc, err = self.run_tool(tree, out)
        self.assertEqual(rc, 0, err)
        decoded = tree["groups"]["group-a"] / "decoded.jsonl"
        decoded.write_text(decoded.read_text() + "\n")
        with self.assertRaisesRegex(ValueError, "SHA256 mismatch"):
            self.consumer_load(tree, out)

    # -- explicit inputs only ----------------------------------------------

    def test_unlisted_sibling_recovery_group_is_never_discovered(self):
        tree = self.tree()
        out = self.root / "out" / "supplements.json"
        rc, err = self.run_tool(tree, out)
        self.assertEqual(rc, 0, err)
        doc = json.loads(out.read_text())
        paths = " ".join(row["path"] for row in doc["supplements"])
        self.assertNotIn("sibling-unlisted", paths)
        entries = [e for row in doc["supplements"] for e in row["entries"]]
        self.assertNotIn(SIBLING_ENTRY, entries)

    def test_recovery_arguments_are_validated(self):
        tree = self.tree()
        out = self.root / "out" / "supplements.json"
        evidence_less = self.root / "evidence-less"
        self.write(evidence_less / "decoded.jsonl",
                   json.dumps(base_function(GROUP_A_ENTRY, "no_evidence"))
                   + "\n")
        (self.root / "empty-group").mkdir()
        cases = [
            (str(self.root / "missing-dir"), "must be an existing directory"),
            (str(self.root / "empty-group"), "missing decoded.jsonl"),
            (str(evidence_less), "recovery evidence file missing"),
        ]
        for raw, reason in cases:
            with self.subTest(reason=reason):
                args = ["--pcode", str(tree["pcode"]),
                        "--meta", str(tree["meta"]),
                        "--image", str(tree["image"]), "--no-gaps",
                        "--recovery", raw, "--out", str(out)]
                err = io.StringIO()
                with contextlib.redirect_stderr(err), \
                        contextlib.redirect_stdout(io.StringIO()):
                    rc = mrm.main(args)
                self.assertEqual(rc, 2)
                self.assertIn(reason, err.getvalue())

    def test_nothing_to_pin_is_rejected(self):
        tree = self.tree()
        out = self.root / "out" / "supplements.json"
        err = io.StringIO()
        with contextlib.redirect_stderr(err), \
                contextlib.redirect_stdout(io.StringIO()):
            rc = mrm.main(["--pcode", str(tree["pcode"]),
                           "--meta", str(tree["meta"]),
                           "--image", str(tree["image"]),
                           "--no-gaps", "--out", str(out)])
        self.assertEqual(rc, 2)
        self.assertIn("nothing to pin", err.getvalue())

    def test_manifest_output_is_confined_to_ignored_build(self):
        tree = self.tree()
        outside = build.ROOT.parent / "w24-mrm-must-not-exist.json"
        rc, err = self.run_tool(tree, outside)
        self.assertEqual(rc, 2)
        self.assertIn("ignored build/", err)
        self.assertFalse(outside.exists())

    # -- dedupe and collisions ----------------------------------------------

    def test_identical_decoded_bytes_dedupe_in_first_seen_order(self):
        tree = self.tree()
        alias = self.root / "alias"
        alias.mkdir()
        (alias / "decoded.jsonl").write_bytes(
            (tree["groups"]["group-a"] / "decoded.jsonl").read_bytes())
        (alias / "recovery.json").write_text('{"authored": true}\n')
        out = self.root / "out" / "supplements.json"
        rc, err = self.run_tool(tree, out, ["--recovery", str(alias)])
        self.assertEqual(rc, 0, err)
        doc = json.loads(out.read_text())
        entries = [e for row in doc["supplements"] for e in row["entries"]]
        self.assertEqual(entries.count(GROUP_A_ENTRY), 1)
        report = json.loads(
            out.with_name("supplements.report.json").read_text())
        dropped = report["checks"]["deduplicated"]
        self.assertEqual([d["label"] for d in dropped], ["alias"])
        self.assertEqual(dropped[0]["duplicate_of"], "group-a")
        _, provenance = self.consumer_load(tree, out)
        self.assertEqual(provenance["unique_supplements"], 3)

    def test_distinct_files_sharing_an_entry_are_rejected(self):
        tree = self.tree()
        decoded = tree["groups"]["group-b"] / "decoded.jsonl"
        decoded.write_text(
            json.dumps(base_function(GROUP_A_ENTRY, "clashing")) + "\n")
        out = self.root / "out" / "supplements.json"
        rc, err = self.run_tool(tree, out)
        self.assertEqual(rc, 2)
        self.assertIn("distinct files sharing an entry", err)
        self.assertFalse(out.exists())

    def test_repeated_entries_inside_one_export_are_rejected(self):
        tree = self.tree()
        decoded = tree["groups"]["group-a"] / "decoded.jsonl"
        function = base_function(GROUP_A_ENTRY, "twice")
        decoded.write_text(json.dumps(function) + "\n" + json.dumps(function)
                           + "\n")
        out = self.root / "out" / "supplements.json"
        rc, err = self.run_tool(tree, out)
        self.assertEqual(rc, 2)
        self.assertIn("repeated function entries", err)

    def test_row_entry_already_in_base_export(self):
        tree = self.tree()
        decoded = tree["groups"]["group-a"] / "decoded.jsonl"
        decoded.write_text(json.dumps(base_function(BASE_ENTRY, "rebased"))
                           + "\n")
        out = self.root / "out" / "supplements.json"
        # Without the opt-in check the generator pins it; the consumer's
        # lifter merge contract is the authoritative rejection.
        rc, err = self.run_tool(tree, out)
        self.assertEqual(rc, 0, err)
        with self.assertRaisesRegex(ValueError, "already exported"):
            self.consumer_load(tree, out)
        # With --check-base-pcode the generator itself fails closed, early.
        out2 = self.root / "out2" / "supplements.json"
        rc, err = self.run_tool(tree, out2, ["--check-base-pcode"])
        self.assertEqual(rc, 2)
        self.assertIn("already exported by the base P-code", err)
        self.assertFalse(out2.exists())

    # -- gaps handling -------------------------------------------------------

    def test_no_gaps_omits_the_gap_row(self):
        tree = self.tree()
        out = self.root / "out" / "supplements.json"
        rc, err = self.run_tool(tree, out, ["--no-gaps"])
        self.assertEqual(rc, 0, err)
        doc = json.loads(out.read_text())
        self.assertEqual([row["entries"] for row in doc["supplements"]],
                         [[GROUP_A_ENTRY], [GROUP_B_ENTRY]])
        module, _ = self.consumer_load(tree, out)
        self.assertNotIn(GAP_ENTRY, module.functions)
        self.assertIn(GROUP_A_ENTRY, module.functions)

    def test_explicit_gaps_file_must_exist(self):
        tree = self.tree()
        out = self.root / "out" / "supplements.json"
        rc, err = self.run_tool(tree, out,
                                ["--gaps", str(self.root / "nope.jsonl")])
        self.assertEqual(rc, 2)
        self.assertIn("required input missing", err)

    # -- provenance overrides -------------------------------------------------

    def test_description_and_evidence_overrides_are_recorded(self):
        tree = self.tree()
        alternate = self.root / "alternate-review.json"
        self.write(alternate, json.dumps({"reviewed": "w24 authored fixture"}))
        out = self.root / "out" / "supplements.json"
        override = (f"--description={tree['groups']['group-a']}"
                    f"=Wave24 authored acceptance fixture, no game bytes")
        rc, err = self.run_tool(tree, out, [
            f"--evidence={tree['groups']['group-a']}={alternate}",
            override])
        self.assertEqual(rc, 0, err)
        doc = json.loads(out.read_text())
        row = doc["supplements"][1]
        self.assertEqual(row["provenance"]["description"],
                         "Wave24 authored acceptance fixture, no game bytes")
        self.assertEqual(row["provenance"]["sha256"],
                         build.file_sha256(alternate))
        self.assertTrue(row["provenance"]["path"].endswith(
            "alternate-review.json"))
        _, provenance = self.consumer_load(tree, out)
        self.assertEqual(provenance["supplements"][1]["provenance"]
                         ["description"],
                         "Wave24 authored acceptance fixture, no game bytes")


if __name__ == "__main__":
    unittest.main()
