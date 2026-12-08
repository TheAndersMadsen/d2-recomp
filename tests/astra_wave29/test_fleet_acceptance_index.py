#!/usr/bin/env python3
"""Self-test for tools/fleet_acceptance_index.py — synthetic trees only.

Builds throwaway repository trees in a tmpdir with authored acceptance
reports, claim hashes, private evidence artifacts and aggregate-style
results.json files, then checks: explicit-selection validation (accepted
flag, root_context, provenance, path safety), claim drift and missing-file
verdicts, evidence availability (required vs optional, claimed vs observed),
facts/counter drift, the four statuses (frozen / current_drift /
missing_private / pending_integration), no-autodetect behaviour (READY text
outside the manifest is never indexed), read-only guarantees and the private
JSON output location, --check exit codes, and the embedded default manifest's
shape against the live repository — including the w36 rule that root's
focused registered-lane media build (no immutable hash manifest) stays
availability-only evidence and never flips integration. No live docs/fleet
content is parsed here.

Run: python3 tests/astra_wave29/test_fleet_acceptance_index.py
"""

from __future__ import annotations

import contextlib
import hashlib
import io
import json
import sys
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parent.parent.parent / "tools"
REPO = Path(__file__).resolve().parent.parent.parent
if str(TOOLS) not in sys.path:
    sys.path.insert(0, str(TOOLS))

import fleet_acceptance_index as fai  # noqa: E402

REPORT = """# Accepted report (synthetic)

Verified: 12/12 parses PASS. Frozen runtime SHA256s recorded below.
"""
READY_REPORT = """# Some owner status

READY TO COMMIT
- runtime/src/other.c
"""


def sha(text: str) -> str:
    return hashlib.sha256(text.encode()).hexdigest()


def make_tree(test: unittest.TestCase) -> Path:
    tmp = tempfile.TemporaryDirectory()
    test.addCleanup(tmp.cleanup)
    root = Path(tmp.name)
    (root / "docs" / "fleet").mkdir(parents=True)
    (root / "runtime" / "src").mkdir(parents=True)
    (root / "build" / "run-1").mkdir(parents=True)
    (root / "docs" / "fleet" / "REPORT.md").write_text(REPORT)
    (root / "docs" / "fleet" / "OTHER.md").write_text(READY_REPORT)
    (root / "runtime" / "src" / "core.c").write_text("int core(void) { return 1; }\n")
    (root / "build" / "run-1" / "gcc.log").write_text("12/12 PASS\n")
    return root


def entry(root: Path, **overrides) -> dict:
    base = {
        "id": "synthetic-acceptance",
        "domain": "world/save",
        "title": "Synthetic acceptance",
        "accepted": True,
        "root_context": "root verified the synthetic run on 2026-10-07",
        "report": "docs/fleet/REPORT.md",
        "claims": [
            {
                "path": "runtime/src/core.c",
                "sha256": sha("int core(void) { return 1; }\n"),
                "claim_source": "report: frozen sources",
            }
        ],
        "evidence": [
            {"path": "build/run-1/gcc.log", "role": "verification log", "required": True}
        ],
        "integration": "integrated",
    }
    base.update(overrides)
    return base


def manifest(entries: list[dict]) -> dict:
    return {"schema": fai.SCHEMA, "note": "synthetic", "entries": entries}


def run_index(root: Path, entries: list[dict]):
    return fai.build_index(root, manifest(entries))


class StatusTest(unittest.TestCase):
    def test_frozen_when_claims_match_and_evidence_present(self):
        root = make_tree(self)
        payload = run_index(root, [entry(root)])
        self.assertEqual(payload["summary"], {
            "frozen": 1, "current_drift": 0, "missing_private": 0,
            "pending_integration": 0,
        })
        ent = payload["entries"][0]
        self.assertEqual(ent["status"], "frozen")
        self.assertEqual(ent["claims"][0]["verdict"], "match")
        self.assertTrue(ent["report"]["present"])
        self.assertIn("observed_sha256", ent["report"])

    def test_stale_claim_hash_is_current_drift(self):
        root = make_tree(self)
        (root / "runtime" / "src" / "core.c").write_text("int core(void) { return 2; }\n")
        payload = run_index(root, [entry(root)])
        self.assertEqual(payload["entries"][0]["status"], "current_drift")
        self.assertEqual(payload["entries"][0]["claims"][0]["verdict"], "drift")
        self.assertEqual(payload["summary"]["current_drift"], 1)

    def test_missing_claimed_file_is_missing_private(self):
        root = make_tree(self)
        (root / "runtime" / "src" / "core.c").unlink()
        payload = run_index(root, [entry(root)])
        self.assertEqual(payload["entries"][0]["status"], "missing_private")
        self.assertEqual(payload["entries"][0]["claims"][0]["verdict"], "missing")

    def test_missing_required_evidence_is_missing_private(self):
        root = make_tree(self)
        (root / "build" / "run-1" / "gcc.log").unlink()
        payload = run_index(root, [entry(root)])
        self.assertEqual(payload["entries"][0]["status"], "missing_private")

    def test_optional_evidence_missing_stays_frozen(self):
        root = make_tree(self)
        ent = entry(root, evidence=[
            {"path": "build/run-1/gcc.log", "role": "log", "required": True},
            {"path": "build/run-1/optional.json", "role": "extra", "required": False},
        ])
        payload = run_index(root, [ent])
        self.assertEqual(payload["entries"][0]["status"], "frozen")
        optional = payload["entries"][0]["evidence"][1]
        self.assertFalse(optional["present"])
        self.assertNotIn("observed_sha256", optional)

    def test_unclaimed_evidence_is_availability_only(self):
        root = make_tree(self)
        payload = run_index(root, [entry(root, claims=[])])
        self.assertEqual(payload["entries"][0]["status"], "frozen")
        ev = payload["entries"][0]["evidence"][0]
        self.assertTrue(ev["present"])
        self.assertFalse(ev["claimed"])
        self.assertEqual(ev["observed_sha256"], sha("12/12 PASS\n"))

    def test_pending_integration(self):
        root = make_tree(self)
        payload = run_index(root, [entry(root, integration="pending")])
        self.assertEqual(payload["entries"][0]["status"], "pending_integration")
        self.assertEqual(payload["summary"]["pending_integration"], 1)

    def test_drift_outranks_pending_integration(self):
        root = make_tree(self)
        (root / "runtime" / "src" / "core.c").write_text("drifted\n")
        payload = run_index(root, [entry(root, integration="pending")])
        self.assertEqual(payload["entries"][0]["status"], "current_drift")

    def test_report_missing_is_missing_private(self):
        root = make_tree(self)
        (root / "docs" / "fleet" / "REPORT.md").unlink()
        payload = run_index(root, [entry(root)])
        self.assertEqual(payload["entries"][0]["status"], "missing_private")
        self.assertFalse(payload["entries"][0]["report"]["present"])


class FactsTest(unittest.TestCase):
    def results_file(self, root: Path, rows: list[dict]) -> str:
        build = root / "build" / "agg"
        build.mkdir(parents=True, exist_ok=True)
        (build / "results.json").write_text(json.dumps({"results": rows}))
        return "build/agg/results.json"

    def test_counter_match(self):
        root = make_tree(self)
        path = self.results_file(root, [{"status": "PASS"}] * 103 + [{"status": "INCOMPLETE"}] * 2)
        ent = entry(root, claims=[], evidence=[], facts=[
            {"path": path, "list_key": "results", "status_key": "status",
             "expect": {"PASS": 103, "INCOMPLETE": 2}, "claim_source": "report"},
        ])
        payload = run_index(root, [ent])
        self.assertEqual(payload["entries"][0]["status"], "frozen")
        self.assertEqual(payload["entries"][0]["facts"][0]["verdict"], "match")

    def test_counter_drift(self):
        root = make_tree(self)
        path = self.results_file(root, [{"status": "PASS"}] * 102 + [{"status": "INCOMPLETE"}] * 2)
        ent = entry(root, claims=[], evidence=[], facts=[
            {"path": path, "list_key": "results", "status_key": "status",
             "expect": {"PASS": 103}, "claim_source": "report"},
        ])
        payload = run_index(root, [ent])
        self.assertEqual(payload["entries"][0]["status"], "current_drift")

    def test_unreadable_facts_are_missing_private(self):
        root = make_tree(self)
        (root / "build" / "agg").mkdir(parents=True, exist_ok=True)
        (root / "build" / "agg" / "results.json").write_text("{not json")
        ent = entry(root, claims=[], evidence=[], facts=[
            {"path": "build/agg/results.json", "list_key": "results",
             "status_key": "status", "expect": {"PASS": 1}, "claim_source": "report"},
        ])
        payload = run_index(root, [ent])
        self.assertEqual(payload["entries"][0]["status"], "missing_private")
        self.assertEqual(payload["entries"][0]["facts"][0]["verdict"], "unreadable")


class ValidationTest(unittest.TestCase):
    def test_requires_explicit_accepted_true(self):
        root = make_tree(self)
        for accepted in (None, False, "yes"):
            ent = entry(root)
            if accepted is None:
                ent.pop("accepted")
            else:
                ent["accepted"] = accepted
            with self.assertRaises(fai.ManifestError):
                run_index(root, [ent])

    def test_requires_root_context(self):
        root = make_tree(self)
        with self.assertRaises(fai.ManifestError):
            run_index(root, [entry(root, root_context="   ")])

    def test_rejects_duplicate_ids(self):
        root = make_tree(self)
        with self.assertRaises(fai.ManifestError):
            run_index(root, [entry(root), entry(root)])

    def test_rejects_bad_sha_and_missing_provenance(self):
        root = make_tree(self)
        bad_sha = entry(root)
        bad_sha["claims"][0]["sha256"] = "deadbeef"
        with self.assertRaises(fai.ManifestError):
            run_index(root, [bad_sha])
        no_source = entry(root)
        no_source["claims"][0].pop("claim_source")
        with self.assertRaises(fai.ManifestError):
            run_index(root, [no_source])

    def test_rejects_unsafe_paths(self):
        root = make_tree(self)
        for path in ("/etc/passwd", "../outside.md", "runtime/../runtime/x"):
            bad = entry(root, claims=[])
            bad["evidence"] = [{"path": path, "role": "x", "required": True}]
            if path.endswith("x"):
                with self.assertRaises(fai.ManifestError):
                    run_index(root, [bad])
        abs_bad = entry(root, claims=[{"path": "/abs/file.c", "sha256": sha("x"),
                                       "claim_source": "s"}])
        with self.assertRaises(fai.ManifestError):
            run_index(root, [abs_bad])

    def test_rejects_unknown_integration(self):
        root = make_tree(self)
        with self.assertRaises(fai.ManifestError):
            run_index(root, [entry(root, integration="auto")])

    def test_rejects_wrong_schema_and_empty_entries(self):
        with self.assertRaises(fai.ManifestError):
            fai.validate_manifest({"schema": "other/1", "entries": []})
        with self.assertRaises(fai.ManifestError):
            fai.validate_manifest({"schema": fai.SCHEMA, "entries": []})


class NoAutodetectTest(unittest.TestCase):
    def test_ready_text_outside_manifest_is_never_indexed(self):
        root = make_tree(self)
        payload = run_index(root, [entry(root)])
        self.assertEqual([e["id"] for e in payload["entries"]], ["synthetic-acceptance"])
        rendered = json.dumps(payload)
        self.assertNotIn("OTHER.md", rendered)
        self.assertNotIn("other.c", rendered)

    def test_empty_claim_list_is_explicit_and_valid(self):
        root = make_tree(self)
        payload = run_index(root, [entry(root, claims=[])])
        self.assertEqual(payload["entries"][0]["claims"], [])


class OutputTest(unittest.TestCase):
    def test_output_is_private_json_and_inputs_untouched(self):
        root = make_tree(self)
        before = {
            p: sha(p.read_text()) for p in (
                root / "docs" / "fleet" / "REPORT.md",
                root / "runtime" / "src" / "core.c",
                root / "build" / "run-1" / "gcc.log",
            )
        }
        payload = run_index(root, [entry(root)])
        out = root / "build" / "out" / "index.json"
        fai.write_json(out, payload)
        after = {
            p: sha(p.read_text()) for p in (
                root / "docs" / "fleet" / "REPORT.md",
                root / "runtime" / "src" / "core.c",
                root / "build" / "run-1" / "gcc.log",
            )
        }
        self.assertEqual(before, after)
        self.assertEqual(sorted(p.name for p in out.parent.iterdir()), ["index.json"])
        loaded = json.loads(out.read_text())
        self.assertEqual(loaded["schema"], fai.SCHEMA)
        self.assertEqual(list(loaded["summary"]), list(fai.STATUSES))

    def test_main_stdout_writes_nothing_and_check_exit_codes(self):
        root = make_tree(self)
        holder = tempfile.TemporaryDirectory()
        self.addCleanup(holder.cleanup)
        manifest_path = Path(holder.name) / "m.json"
        manifest_path.write_text(json.dumps(manifest([entry(root)])))
        argv = ["--repo-root", str(root), "--stdout", "--check",
                "--manifest", str(manifest_path)]
        buf = io.StringIO()
        tree_before = sorted(p.name for p in root.iterdir())
        with contextlib.redirect_stdout(buf):
            self.assertEqual(fai.main(argv), 0)
        self.assertEqual(json.loads(buf.getvalue())["summary"]["frozen"], 1)
        self.assertEqual(sorted(p.name for p in root.iterdir()), tree_before)  # unchanged tree

        (root / "runtime" / "src" / "core.c").write_text("drifted\n")
        err = io.StringIO()
        with contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(err):
            self.assertEqual(fai.main(argv), 3)
        self.assertIn("non-frozen", err.getvalue())

    def test_main_rejects_invalid_manifest_with_exit_2(self):
        root = make_tree(self)
        bad = root / "bad.json"
        bad.write_text(json.dumps(manifest([entry(root, accepted=False)])))
        err = io.StringIO()
        with contextlib.redirect_stderr(err):
            self.assertEqual(fai.main(["--repo-root", str(root), "--stdout",
                                       "--manifest", str(bad)]), 2)
        self.assertIn("explicitly accepted", err.getvalue())


class DefaultManifestTest(unittest.TestCase):
    """Shape checks plus light live-repo path checks (tracked reports exist)."""

    def test_default_manifest_is_valid_explicit_selection(self):
        entries = fai.validate_manifest(fai.DEFAULT_MANIFEST)
        self.assertEqual(len(entries), 8)
        self.assertEqual({e["domain"] for e in entries},
                         {"world/save", "input", "aggregate", "memory", "bink",
                          "cine", "audio"})
        for e in entries:
            self.assertIs(e["accepted"], True)
            self.assertTrue(e["root_context"].strip())

    def test_wave29_aggregate_freeze_entry_is_the_current_selection(self):
        by_id = {e["id"]: e for e in fai.DEFAULT_MANIFEST["entries"]}
        cur = by_id["aggregate-117-4"]
        old = by_id["aggregate-103-2"]
        # Current selection: the root-observed wave-29 freeze, counts anchored
        # to actual rows, sources anchored to the freeze's own hash manifest.
        self.assertIn("20261007T193307Z-cvv62sc3", cur["root_context"])
        self.assertEqual(cur["integration"], "integrated")
        self.assertEqual(cur["facts"][0]["path"],
                         "build/privatebuild/aggregate/20261007T193307Z-cvv62sc3/results.json")
        self.assertEqual(cur["facts"][0]["expect"], {"PASS": 117, "INCOMPLETE": 4})
        self.assertLessEqual(len(cur["claims"]), 8)   # bounded, not a tree walk
        self.assertLessEqual(len(cur["evidence"]), 9)
        self.assertTrue(any(ev["required"] for ev in cur["evidence"]))
        # Old record kept historical, recorded hashes never rehashed.
        self.assertIn("HISTORICAL", old["title"])
        self.assertIn("historical record", old["root_context"])
        self.assertIn("cvv62sc3", old["root_context"])
        self.assertEqual(old["claims"][0]["sha256"],
                         "f2a000d55500625127167198b44bc71e8d5f87176309b5e03e5f2096c9ba8cbd")

    def test_input_entry_is_integrated_with_freeze_anchored_provenance(self):
        by_id = {e["id"]: e for e in fai.DEFAULT_MANIFEST["entries"]}
        e = by_id["input-fix-edge"]
        self.assertEqual(e["integration"], "integrated")
        self.assertIn("cvv62sc3", e["root_context"])
        self.assertTrue(any("game-input-path" in ev["path"] or "w28-input-fix" in ev["path"]
                            for ev in e["evidence"] if ev["required"]))

    def test_wave31_entries_are_bounded_and_explicitly_unintegrated(self):
        by_id = {e["id"]: e for e in fai.DEFAULT_MANIFEST["entries"]}
        for eid in ("cine-rate-exact", "audio-async-lifecycle"):
            self.assertIn(eid, by_id)
            e = by_id[eid]
            self.assertEqual(e["integration"], "pending")  # not flipped by READY text
            self.assertTrue(e["claims"], "wave-31 entries must claim sources")
            self.assertTrue(any(ev["required"] for ev in e["evidence"]))
            self.assertLessEqual(len(e["claims"]), 8)  # bounded, not a tree walk
            # Bounded: base evidence plus root's availability-only focused-
            # lane artifacts (cine: binary; audio: binary + expected-fail
            # log) — still explicitly listed, never a tree walk.
            self.assertLessEqual(len(e["evidence"]), 11)
        # The root_context must name the root-verified run, not just the report.
        self.assertIn("verify-4bugrgdp", by_id["cine-rate-exact"]["root_context"])
        self.assertIn("run-araid1ng", by_id["audio-async-lifecycle"]["root_context"])

    def test_root_focused_media_run_is_availability_only_and_not_integration(self):
        by_id = {e["id"]: e for e in fai.DEFAULT_MANIFEST["entries"]}
        run = "build/root-media-verification-20261007"
        for eid in ("cine-rate-exact", "audio-async-lifecycle"):
            e = by_id[eid]
            # Root's successful focused registered-lane run (2026-10-07) is
            # provenance and availability evidence only: integration stays
            # pending, and the notes keep the freeze-row fact.
            self.assertEqual(e["integration"], "pending")
            self.assertIn(run, e["root_context"])
            self.assertIn("no lane in the wave-29 freeze", e["notes"])
            self.assertIn("no immutable hash manifest", e["root_context"])
            root_ev = [ev for ev in e["evidence"] if ev["path"].startswith(run + "/")]
            self.assertTrue(root_ev, f"{eid}: expected root-run evidence entries")
            for ev in root_ev:
                self.assertFalse(ev["required"])  # availability only, never status-gating
        self.assertIn(run + "/cine_rate_test",
                      {ev["path"] for ev in by_id["cine-rate-exact"]["evidence"]})
        self.assertIn(run + "/audio_async_lifecycle_test",
                      {ev["path"] for ev in by_id["audio-async-lifecycle"]["evidence"]})
        self.assertIn(run + "/audio_async_skip_close.log",
                      {ev["path"] for ev in by_id["audio-async-lifecycle"]["evidence"]})
        # No hash is invented for the manifest-less run: no claim anywhere
        # cites it as its source.
        for e in by_id.values():
            for c in e.get("claims", []):
                self.assertNotIn(run, c["claim_source"])

    def test_default_manifest_reports_exist_in_repo(self):
        for e in fai.DEFAULT_MANIFEST["entries"]:
            self.assertTrue((REPO / e["report"]).is_file(), e["report"])

    def test_live_index_statuses_are_valid(self):
        payload = fai.build_index(REPO, fai.DEFAULT_MANIFEST)
        self.assertEqual({e["id"] for e in payload["entries"]},
                         {"world-save-real-parse", "input-fix-edge",
                          "aggregate-117-4", "aggregate-103-2",
                          "memory-admission-review",
                          "bink-binding-review", "cine-rate-exact",
                          "audio-async-lifecycle"})
        for e in payload["entries"]:
            self.assertIn(e["status"], fai.STATUSES)
            self.assertTrue(e["report"]["present"])
        # Aggregate rows stay anchored: the wave-29 freeze's row counts must
        # still recount exactly 117 PASS / 4 INCOMPLETE (121 rows) whenever
        # its private evidence is present.
        cur = next(e for e in payload["entries"] if e["id"] == "aggregate-117-4")
        if cur["facts"] and cur["facts"][0]["verdict"] != "missing":
            self.assertEqual(cur["facts"][0]["verdict"], "match")
            self.assertEqual(cur["facts"][0]["observed"],
                             {"PASS": 117, "INCOMPLETE": 4})
        self.assertEqual(sum(payload["summary"].values()), 8)


if __name__ == "__main__":
    unittest.main(verbosity=2)
