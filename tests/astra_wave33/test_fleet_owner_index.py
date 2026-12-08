#!/usr/bin/env python3
"""Self-test for tools/fleet_owner_index.py — synthetic trees only.

Builds throwaway repository trees in a tmpdir with authored ownership
manifests, then checks: explicit-roster validation (missing owner,
duplicate agent, unsafe or duplicated owned paths, self-supersession),
exact duplicate shared-path conflicts, stale-successor handoff detection
(predecessor still listed as active) versus clean terminal handoffs,
superseded-history provenance validation (old task ids preserved, no
active predecessor, successor must list the explicit supersedes link),
presence reporting where absence is NOT a conflict, no-inference
behaviour (status/outbox prose and READY markers are never read),
read-only guarantees with --stdout, private JSON output location,
--check/--manifest/--print-manifest exit codes, and the embedded fleet
roster's shape and key ownership facts against the live repository —
including the wave-34/35 handoffs (w33-combat-observation sole boot,
w34-build-media-lanes build rules, wave-35 ownerships) and their
preserved terminal task ids. No live docs/fleet content is parsed here.

Run: python3 tests/astra_wave33/test_fleet_owner_index.py
"""

from __future__ import annotations

import contextlib
import io
import json
import re
import sys
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parent.parent.parent / "tools"
REPO = Path(__file__).resolve().parent.parent.parent
if str(TOOLS) not in sys.path:
    sys.path.insert(0, str(TOOLS))

import fleet_owner_index as foi  # noqa: E402


def make_tree(test: unittest.TestCase) -> Path:
    tmp = tempfile.TemporaryDirectory()
    test.addCleanup(tmp.cleanup)
    root = Path(tmp.name)
    (root / "platform" / "host").mkdir(parents=True)
    (root / "build").mkdir(parents=True)
    (root / "platform" / "host" / "core.c").write_text("int core(void) { return 1; }\n")
    return root


def owner(agent: str, paths: list[str], **overrides) -> dict:
    base = {
        "agent": agent,
        "wave": 33,
        "role": f"{agent} role",
        "owned": paths,
        "task": "node:delegated-task:synthetic",
        "supersedes": [],
        "source": "docs/FLEET_SYNTHETIC.md",
    }
    base.update(overrides)
    return base


def manifest(owners: list[dict]) -> dict:
    return {"schema": foi.SCHEMA, "note": "synthetic", "owners": owners}


def run_index(root: Path, owners: list[dict]) -> dict:
    return foi.build_index(root, manifest(owners))


def conflict_kinds(payload: dict) -> list[str]:
    return [c["kind"] for c in payload["conflicts"]]


class ValidationTest(unittest.TestCase):
    def test_missing_owner_rejected(self):
        root = make_tree(self)
        bad = manifest([
            {"wave": 33, "role": "no agent here",
             "owned": ["platform/host/core.c"],
             "task": "t", "source": "docs/x.md"},
        ])
        with self.assertRaisesRegex(foi.ManifestError, "missing 'agent'"):
            foi.build_index(root, bad)

    def test_blank_agent_rejected(self):
        root = make_tree(self)
        with self.assertRaisesRegex(foi.ManifestError, "missing 'agent'"):
            foi.build_index(root, manifest([owner("  ", ["platform/host/core.c"])]))

    def test_duplicate_agent_rejected(self):
        root = make_tree(self)
        dup = manifest([
            owner("a", ["platform/host/core.c"]),
            owner("a", ["build/x.log"]),
        ])
        with self.assertRaisesRegex(foi.ManifestError, "duplicate agent entry"):
            foi.build_index(root, dup)

    def test_unsafe_owned_paths_rejected(self):
        root = make_tree(self)
        for bad_path in ["/etc/passwd", "../escape.c", "a/../../b"]:
            with self.assertRaisesRegex(foi.ManifestError, "unsafe owned path"):
                foi.build_index(root, manifest([owner("a", [bad_path])]))

    def test_path_repeated_within_owner_rejected(self):
        root = make_tree(self)
        dup = manifest([owner("a", ["platform/host/core.c", "platform/host/core.c"])])
        with self.assertRaisesRegex(foi.ManifestError, "duplicate owned path"):
            foi.build_index(root, dup)

    def test_self_supersession_rejected(self):
        root = make_tree(self)
        bad = manifest([owner("a", ["platform/host/core.c"], supersedes=["a"])])
        with self.assertRaisesRegex(foi.ManifestError, "supersede itself"):
            foi.build_index(root, bad)

    def test_wrong_schema_rejected(self):
        root = make_tree(self)
        bad = {"schema": "fleet-owner-index/0", "owners": [owner("a", ["x"])]}
        with self.assertRaisesRegex(foi.ManifestError, "schema"):
            foi.build_index(root, bad)

    def test_empty_roster_rejected(self):
        root = make_tree(self)
        with self.assertRaisesRegex(foi.ManifestError, "non-empty 'owners'"):
            foi.build_index(root, manifest([]))


class SupersededHistoryTest(unittest.TestCase):
    """Optional explicit 'superseded' provenance section (w35 refresh)."""

    def history(self, agent="old-owner", by="new-owner", **overrides) -> dict:
        record = {
            "agent": agent,
            "task": "node:delegated-task:legacy-old-r1",
            "source": "docs/FLEET_WAVE_OLD.md",
            "superseded_by": by,
        }
        record.update(overrides)
        return record

    def test_history_roundtrip_preserves_old_task_id(self):
        root = make_tree(self)
        payload = foi.build_index(root, manifest([
            owner("new-owner", ["platform/host/core.c"],
                  supersedes=["old-owner"]),
        ]) | {"superseded": [self.history()]})
        self.assertTrue(payload["ok"])
        self.assertEqual(payload["summary"]["superseded_records"], 1)
        self.assertEqual(payload["superseded_history"], [{
            "agent": "old-owner",
            "task": "node:delegated-task:legacy-old-r1",
            "source": "docs/FLEET_WAVE_OLD.md",
            "superseded_by": "new-owner",
        }])
        self.assertEqual(payload["successions"], [{
            "successor": "new-owner",
            "superseded": "old-owner",
            "stale": False,
            "superseded_task": "node:delegated-task:legacy-old-r1",
            "superseded_source": "docs/FLEET_WAVE_OLD.md",
        }])

    def test_empty_history_section_is_valid(self):
        # An explicit empty 'superseded' section changes nothing.
        root = make_tree(self)
        payload = foi.build_index(root, manifest([
            owner("new-owner", ["platform/host/core.c"],
                  supersedes=["long-gone"]),
        ]) | {"superseded": []})
        self.assertTrue(payload["ok"])
        self.assertEqual(payload["superseded_history"], [])
        self.assertEqual(payload["summary"]["superseded_records"], 0)
        self.assertEqual(payload["successions"], [{
            "successor": "new-owner",
            "superseded": "long-gone",
            "stale": False,
        }])

    def test_history_agent_still_active_rejected(self):
        root = make_tree(self)
        bad = manifest([
            owner("old-owner", ["platform/host/core.c"]),
            owner("new-owner", ["build/new.log"], supersedes=["old-owner"]),
        ]) | {"superseded": [self.history()]}
        with self.assertRaisesRegex(foi.ManifestError, "still an active owner"):
            foi.build_index(root, bad)

    def test_history_successor_not_active_rejected(self):
        root = make_tree(self)
        bad = manifest([
            owner("a", ["platform/host/core.c"]),
        ]) | {"superseded": [self.history(by="ghost-owner")]}
        with self.assertRaisesRegex(foi.ManifestError, "not an active owner"):
            foi.build_index(root, bad)

    def test_history_without_explicit_supersedes_link_rejected(self):
        root = make_tree(self)
        bad = manifest([
            owner("new-owner", ["platform/host/core.c"]),
        ]) | {"superseded": [self.history()]}
        with self.assertRaisesRegex(foi.ManifestError, "explicit 'supersedes'"):
            foi.build_index(root, bad)

    def test_history_duplicate_record_rejected(self):
        root = make_tree(self)
        bad = manifest([
            owner("new-owner", ["platform/host/core.c"],
                  supersedes=["old-owner"]),
        ]) | {"superseded": [self.history(), self.history()]}
        with self.assertRaisesRegex(foi.ManifestError, "duplicate history record"):
            foi.build_index(root, bad)

    def test_history_requires_task_and_source_provenance(self):
        root = make_tree(self)
        base = manifest([
            owner("new-owner", ["platform/host/core.c"],
                  supersedes=["old-owner"]),
        ])
        for drop in ("task", "source"):
            record = self.history()
            record.pop(drop)
            with self.assertRaisesRegex(foi.ManifestError, "old-owner"):
                foi.build_index(root, base | {"superseded": [record]})
        with self.assertRaisesRegex(foi.ManifestError, "superseded_by"):
            foi.build_index(root, base | {"superseded": [
                self.history(superseded_by="")]})

    def test_history_must_not_supersede_itself(self):
        root = make_tree(self)
        bad = manifest([
            owner("new-owner", ["platform/host/core.c"]),
        ]) | {"superseded": [self.history(agent="new-owner",
                                          by="new-owner")]}
        # The active-owner guard fires first: a record naming an active
        # agent is invalid regardless of the named successor.
        with self.assertRaisesRegex(foi.ManifestError, "still an active owner"):
            foi.build_index(root, bad)

    def test_history_self_reference_with_inactive_agent_rejected(self):
        root = make_tree(self)
        bad = manifest([
            owner("new-owner", ["platform/host/core.c"],
                  supersedes=["old-owner"]),
        ]) | {"superseded": [self.history(by="old-owner")]}
        # 'old-owner' is neither active nor a valid successor of itself.
        with self.assertRaisesRegex(foi.ManifestError, "superseded by itself"):
            foi.build_index(root, bad)


class ConflictTest(unittest.TestCase):
    def test_clean_roster_has_no_conflicts(self):
        root = make_tree(self)
        payload = run_index(root, [
            owner("a", ["platform/host/core.c"]),
            owner("b", ["build/run.log"]),
        ])
        self.assertTrue(payload["ok"])
        self.assertEqual(payload["conflicts"], [])
        self.assertEqual(payload["summary"]["owners"], 2)

    def test_exact_duplicate_shared_path_is_conflict(self):
        root = make_tree(self)
        payload = run_index(root, [
            owner("a", ["platform/host/core.c", "build/a.log"]),
            owner("b", ["platform/host/core.c"]),
            owner("c", ["platform/host/core.c"]),
        ])
        self.assertFalse(payload["ok"])
        self.assertEqual(conflict_kinds(payload), ["duplicate_path"])
        conflict = payload["conflicts"][0]
        self.assertEqual(conflict["path"], "platform/host/core.c")
        self.assertEqual(conflict["owners"], ["a", "b", "c"])
        # The non-conflicted paths are still indexed.
        self.assertEqual(payload["summary"]["owned_paths"], 4)
        self.assertEqual(payload["summary"]["conflicts"], 1)

    def test_stale_successor_conflict(self):
        root = make_tree(self)
        payload = run_index(root, [
            owner("old-owner", ["platform/host/core.c"]),
            owner("new-owner", ["build/new.log"], supersedes=["old-owner"]),
        ])
        self.assertFalse(payload["ok"])
        self.assertEqual(conflict_kinds(payload), ["stale_successor"])
        conflict = payload["conflicts"][0]
        self.assertEqual(conflict["superseded"], "old-owner")
        self.assertEqual(conflict["successor"], "new-owner")
        self.assertEqual(payload["summary"]["successions"], 1)

    def test_clean_handoff_to_terminal_predecessor_is_not_conflict(self):
        root = make_tree(self)
        # The superseded agent is NOT in the manifest (terminal long ago):
        # recorded as a succession, never as a conflict.
        payload = run_index(root, [
            owner("new-owner", ["platform/host/core.c"],
                  supersedes=["w99-long-gone"]),
        ])
        self.assertTrue(payload["ok"])
        self.assertEqual(payload["conflicts"], [])
        self.assertEqual(payload["successions"], [
            {"successor": "new-owner", "superseded": "w99-long-gone", "stale": False},
        ])

    def test_supersession_never_guessed(self):
        root = make_tree(self)
        # Two owners with wave-number ordering and a successor-looking
        # name but NO explicit supersedes: nothing may be inferred.
        payload = run_index(root, [
            owner("w31-old", ["platform/host/core.c"]),
            owner("w32-new", ["build/new.log"]),
        ])
        self.assertTrue(payload["ok"])
        self.assertEqual(payload["successions"], [])

    def test_absent_owned_path_is_not_a_conflict(self):
        root = make_tree(self)
        payload = run_index(root, [
            owner("a", ["platform/host/core.c"]),
            owner("b", ["platform/host/not_created_yet.c"]),
        ])
        self.assertTrue(payload["ok"])
        entries = {e["agent"]: e for e in payload["owners"]}
        self.assertTrue(entries["a"]["owned"][0]["present"])
        self.assertFalse(entries["b"]["owned"][0]["present"])
        self.assertEqual(payload["summary"]["paths_present"], 1)
        self.assertEqual(payload["summary"]["paths_absent"], 1)
        self.assertEqual(payload["summary"]["conflicts"], 0)


class NoInferenceTest(unittest.TestCase):
    def test_status_prose_and_ready_markers_never_read(self):
        clean = make_tree(self)
        noisy = make_tree(self)
        # Plant exactly the kind of prose that must never imply liveness:
        # a READY status for a manifest-listed agent, a status file for an
        # unlisted agent, and a fake claim of a path handoff.
        fleet = noisy / "docs" / "fleet"
        (fleet / "status").mkdir(parents=True)
        (fleet / "outbox").mkdir(parents=True)
        (fleet / "status" / "a.md").write_text(
            "# a\n\nREADY TO COMMIT\n- platform/host/core.c handed to zzz\n")
        (fleet / "status" / "zzz-not-in-manifest.md").write_text(
            "# zzz\n\nREADY TO COMMIT\n- platform/host/core.c\n")
        (fleet / "outbox" / "zzz-not-in-manifest.md").write_text(
            "### TO a — I own platform/host/core.c now\n")

        owners = [
            owner("a", ["platform/host/core.c"]),
            owner("b", ["build/run.log"]),
        ]
        left = run_index(clean, owners)
        right = run_index(noisy, owners)
        for payload in (left, right):
            payload.pop("generated_utc")
            payload.pop("repo_root")
        self.assertEqual(left, right)
        self.assertEqual(
            sorted(e["agent"] for e in right["owners"]), ["a", "b"])

    def test_presence_change_alone_flips_only_presence(self):
        root = make_tree(self)
        owners = [owner("b", ["build/run.log"])]
        before = run_index(root, owners)
        self.assertFalse(before["owners"][0]["owned"][0]["present"])
        (root / "build" / "run.log").write_text("log\n")
        after = run_index(root, owners)
        self.assertTrue(after["owners"][0]["owned"][0]["present"])
        self.assertEqual(before["conflicts"], after["conflicts"])


class CliTest(unittest.TestCase):
    def snapshot(self, root: Path) -> dict:
        return {
            str(p.relative_to(root)): p.read_bytes()
            for p in sorted(root.rglob("*")) if p.is_file()
        }

    def test_stdout_writes_nothing_and_is_read_only(self):
        root = make_tree(self)
        (root / "docs").mkdir()
        before = self.snapshot(root)
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf):
            rc = foi.main(["--stdout", "--repo-root", str(root)])
        self.assertEqual(rc, 0)
        self.assertEqual(self.snapshot(root), before)
        payload = json.loads(buf.getvalue())
        self.assertEqual(payload["schema"], foi.SCHEMA)
        self.assertTrue(payload["ok"])

    def test_check_exit_codes(self):
        root = make_tree(self)
        good = Path(tempfile.mkdtemp()) / "good.json"
        good.write_text(json.dumps(manifest([
            owner("a", ["platform/host/core.c"]),
            owner("b", ["build/run.log"]),
        ])))
        with contextlib.redirect_stderr(io.StringIO()), \
                contextlib.redirect_stdout(io.StringIO()):
            self.assertEqual(foi.main(
                ["--manifest", str(good), "--check",
                 "--stdout", "--repo-root", str(root)]), 0)

        shared = Path(tempfile.mkdtemp()) / "shared.json"
        shared.write_text(json.dumps(manifest([
            owner("a", ["platform/host/core.c"]),
            owner("b", ["platform/host/core.c"]),
        ])))
        err = io.StringIO()
        with contextlib.redirect_stderr(err), contextlib.redirect_stdout(io.StringIO()):
            rc = foi.main(["--manifest", str(shared), "--check",
                           "--stdout", "--repo-root", str(root)])
        self.assertEqual(rc, 3)
        self.assertIn("duplicate_path", err.getvalue())

    def test_invalid_manifest_file_exit_2(self):
        root = make_tree(self)
        missing = Path(tempfile.mkdtemp()) / "absent.json"
        with contextlib.redirect_stderr(io.StringIO()):
            self.assertEqual(foi.main(
                ["--manifest", str(missing), "--stdout",
                 "--repo-root", str(root)]), 2)
        broken = Path(tempfile.mkdtemp()) / "broken.json"
        broken.write_text("{not json")
        with contextlib.redirect_stderr(io.StringIO()):
            self.assertEqual(foi.main(
                ["--manifest", str(broken), "--stdout",
                 "--repo-root", str(root)]), 2)

    def test_private_json_output_location(self):
        root = make_tree(self)
        roster = Path(tempfile.mkdtemp()) / "roster.json"
        roster.write_text(json.dumps(manifest([owner("a", ["platform/host/core.c"])])))
        out = Path(tempfile.mkdtemp()) / "index.json"
        with contextlib.redirect_stdout(io.StringIO()):
            rc = foi.main(["--manifest", str(roster), "--out", str(out),
                           "--repo-root", str(root)])
        self.assertEqual(rc, 0)
        payload = json.loads(out.read_text())
        self.assertEqual(payload["summary"]["owners"], 1)

        # Default location must stay inside the gitignored private tree.
        self.assertTrue(str(foi.DEFAULT_OUT_PARENT).startswith("build/w35-owner-refresh/"))
        first = foi.default_out_path()
        second = foi.default_out_path()
        pattern = re.compile(
            r"build/w35-owner-refresh/owner-index/"
            r"\d{8}T\d{6}Z-[0-9a-z]{6}/index\.json")
        self.assertRegex(str(first), pattern)
        self.assertNotEqual(str(first), str(second))

    def test_print_manifest_flag(self):
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf):
            self.assertEqual(foi.main(["--print-manifest"]), 0)
        self.assertEqual(json.loads(buf.getvalue()), foi.DEFAULT_MANIFEST)


class EmbeddedRosterTest(unittest.TestCase):
    """The authored fleet roster against the live repository."""

    def setUp(self):
        self.payload = foi.build_index(REPO, foi.DEFAULT_MANIFEST)
        self.entries = {e["agent"]: e for e in self.payload["owners"]}

    def test_roster_is_valid_and_conflict_free(self):
        owners = foi.validate_manifest(foi.DEFAULT_MANIFEST)
        self.assertGreaterEqual(len(owners), 15)
        self.assertTrue(self.payload["ok"], self.payload["conflicts"])
        self.assertEqual(self.payload["conflicts"], [])
        paths = [p["path"] for e in self.payload["owners"] for p in e["owned"]]
        self.assertEqual(len(paths), len(set(paths)), "exact duplicate owned paths")

    def test_explicit_supersessions_only(self):
        expected = {
            # w33-combat succession: roster sentence "Sole boot/canonical
            # successor to completed w32-bridge-exit" (docs/FLEET_WAVE33.md).
            ("w33-combat-observation", "w32-bridge-exit"),
            # w34-build-media-lanes: "Succeed completedw32buildfinish as
            # solebuildrules owner" (docs/FLEET_WAVE34.md).
            ("w34-build-media-lanes", "w32-build-finish"),
            # w34-acceptance-snapshot: "Successor terminalw32refresh"
            # (docs/FLEET_WAVE34.md).
            ("w34-acceptance-snapshot", "w32-acceptance-refresh"),
            # w34-gallery-bloodmoor: "Successor terminalw32gallery..."
            # (docs/FLEET_WAVE34.md).
            ("w34-gallery-bloodmoor", "w32-gallery-current"),
            # w35-owner-refresh (this worker): "Successor
            # terminalw33ownership..." (docs/FLEET_WAVE35.md).
            ("w35-owner-refresh", "w33-ownership-index"),
            # w35-ci-media-preflight: "Succeed completedw28 CIowner"
            # (docs/FLEET_WAVE35.md); the w28 CI owner was w28-ci-next.
            ("w35-ci-media-preflight", "w28-ci-next"),
        }
        recorded = {
            (s["successor"], s["superseded"])
            for s in self.payload["successions"]
        }
        self.assertEqual(recorded, expected)
        self.assertFalse(any(s["stale"] for s in self.payload["successions"]))
        # Superseded agents must not be active owners (explicit-only rule).
        active = set(self.entries)
        for superseded in ("w32-bridge-exit", "w32-build-finish",
                           "w32-acceptance-refresh", "w32-gallery-current",
                           "w33-ownership-index", "w28-ci-next"):
            self.assertNotIn(superseded, active)

    def test_latest_handoff_claims_replaced(self):
        # The outdated wave-33 claims (w32-bridge-exit sole boot,
        # w32-build-finish build rules) are fixed to the current owners.
        boot = self.entries["w33-combat-observation"]
        self.assertEqual(boot["role"], "boot/canonical (sole)")
        artifact = REPO / "build" / "game" / "libgame114b.a"
        if artifact.exists():
            self.assertEqual(boot["owned"],
                             [{"path": "build/game/libgame114b.a",
                               "present": True}])
        else:
            # build/ is round-scoped hygiene (AGENTS.md): the canonical
            # boot artifact is pruned evidence between rounds. The index
            # must still carry the ownership claim and report disk truth.
            self.assertEqual([p["path"] for p in boot["owned"]],
                             ["build/game/libgame114b.a"])
            self.assertFalse(boot["owned"][0]["present"])
        build = {p["path"] for p in self.entries["w34-build-media-lanes"]["owned"]}
        self.assertIn("Makefile", build)
        self.assertIn("tools/check_all.sh", build)
        # Exactly one boot/canonical owner exists.
        boot_owners = [agent for agent, e in self.entries.items()
                       if "boot/canonical" in e["role"]]
        self.assertEqual(boot_owners, ["w33-combat-observation"])

    def test_wave35_ownerships_indexed_without_duplicates(self):
        # Wave-35 workers are indexed even though their outputs are
        # still being written by root during launch; absence is not a
        # conflict and never drops an owner from the snapshot.
        membership = self.entries["w35-thread-membership"]
        self.assertIn("runtime/src/winshim.c",
                      {p["path"] for p in membership["owned"]})
        self.assertIn("runtime/include/d2r/winshim.h",
                      {p["path"] for p in membership["owned"]})
        ci = self.entries["w35-ci-media-preflight"]
        self.assertIn(".github/workflows/ci.yml",
                      {p["path"] for p in ci["owned"]})
        myself = self.entries["w35-owner-refresh"]
        self.assertEqual(
            {p["path"] for p in myself["owned"]},
            {"tools/fleet_owner_index.py",
             "tests/astra_wave33/test_fleet_owner_index.py",
             "docs/fleet/OWNER_INDEX.md"})
        # w33-runtime-prepare stays a separate pre-entry new module: it
        # does not own winshim, and w35-exit-boundary-design owns no
        # production source.
        prepare = {p["path"] for p in self.entries["w33-runtime-prepare"]["owned"]}
        self.assertNotIn("runtime/src/winshim.c", prepare)
        self.assertIn("NOT boot", self.entries["w33-runtime-prepare"]["notes"])
        exit_boundary = self.entries["w35-exit-boundary-design"]
        for owned in exit_boundary["owned"]:
            self.assertTrue(owned["path"].startswith(("docs/", "tests/")))

    def test_key_ownership_facts(self):
        # Sole boot/canonical owner checked in test_latest_handoff_claims_replaced.
        # Acceptance index and gallery moved to their wave-34 successors.
        self.assertIn("tools/fleet_acceptance_index.py",
                      {p["path"] for p in self.entries["w34-acceptance-snapshot"]["owned"]})
        self.assertIn("tools/fleet_progress_gallery.py",
                      {p["path"] for p in self.entries["w34-gallery-bloodmoor"]["owned"]})
        # New wave-34 modules and reviews.
        self.assertIn("metadata/win32-import-contracts.json",
                      {p["path"] for p in self.entries["w34-audio-contracts"]["owned"]})
        self.assertIn("platform/host/cine_binding.c",
                      {p["path"] for p in self.entries["w34-cine-playback-adapter"]["owned"]})
        self.assertIn("tests/astra_wave34/test_packaging_closure.py",
                      {p["path"] for p in self.entries["w34-commit-closure-check"]["owned"]})
        # Retained owners named by the wave-35 brief.
        self.assertIn("tests/astra_wave21/public_header_verify.py",
                      {p["path"] for p in self.entries["w31-headers-next"]["owned"]})
        # Every owner cites a root roster.
        for entry in self.payload["owners"]:
            self.assertTrue(entry["source"].startswith("docs/FLEET_WAVE"),
                            entry["agent"])

    def test_superseded_provenance_preserves_old_task_ids(self):
        history = {h["agent"]: h for h in self.payload["superseded_history"]}
        expected_history = {
            "w32-bridge-exit": ("w33-combat-observation", 32),
            "w32-build-finish": ("w34-build-media-lanes", 32),
            "w32-acceptance-refresh": ("w34-acceptance-snapshot", 32),
            "w32-gallery-current": ("w34-gallery-bloodmoor", 32),
            "w33-ownership-index": ("w35-owner-refresh", 33),
            "w28-ci-next": ("w35-ci-media-preflight", 28),
        }
        self.assertEqual(set(history), set(expected_history))
        for agent, (by, wave) in expected_history.items():
            record = history[agent]
            self.assertEqual(record["superseded_by"], by, agent)
            self.assertTrue(record["task"].startswith(foi._TASK_PREFIX_W31_33),
                            agent)
            self.assertRegex(record["task"],
                             rf"wave{wave}-20261007-{re.escape(agent)}-r1$")
            self.assertTrue(record["source"].startswith("docs/FLEET_WAVE"),
                            agent)
        # Every succession carries the old task id forward verbatim.
        for s in self.payload["successions"]:
            record = history[s["superseded"]]
            self.assertEqual(s.get("superseded_task"), record["task"])
            self.assertEqual(s.get("superseded_source"), record["source"])

    def test_snapshot_is_ownership_never_liveness(self):
        # The snapshot lists owners from the rosters regardless of file
        # presence, and states that prose/READY markers imply nothing.
        self.assertIn("never imply ownership or liveness",
                      self.payload["selection"])
        self.assertIn("never inferred", foi.DEFAULT_MANIFEST["note"])
        self.assertGreaterEqual(self.payload["summary"]["owners"], 15)
        self.assertEqual(self.payload["summary"]["successions"], 6)
        self.assertEqual(self.payload["summary"]["superseded_records"], 6)
        # In-flight wave-35 outputs may be absent; that is not a conflict.
        for entry in self.payload["owners"]:
            for owned in entry["owned"]:
                self.assertIn("present", owned)

    def test_every_task_id_is_verbatim_roster_form(self):
        for entry in self.payload["owners"]:
            # The delegated-task MCP instance changed at wave 34; each
            # roster entry uses the prefix its own roster states.
            prefix = (foi._TASK_PREFIX_W34_35 if entry["wave"] >= 34
                      else foi._TASK_PREFIX_W31_33)
            self.assertTrue(entry["task"].startswith(prefix), entry["agent"])
            self.assertRegex(entry["task"],
                             rf"wave{entry['wave']}-20261007-{re.escape(entry['agent'])}-r1$")
            self.assertTrue(entry["source"].startswith("docs/FLEET_WAVE"), entry["agent"])


if __name__ == "__main__":
    unittest.main(verbosity=2)
