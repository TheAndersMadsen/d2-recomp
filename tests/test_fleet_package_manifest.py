#!/usr/bin/env python3
"""Self-test for tools/fleet_package_manifest.py — synthetic trees only.

Builds throwaway docs/fleet/status trees in a tmpdir and checks the READY
parser (bullets, numbered items, annotations, fences, headings), hashing,
missing-file and overlap warnings, snapshot-driven ownership marking,
staging-block semantics (unknown / ambiguous / superseded / completed-prior /
overlap), wave validation, snapshot loading, deterministic rendering, the
--check CLI, and that the tool never stages (its only subprocess use is a
read-only `git rev-parse`). No live docs/fleet content is parsed here and no
git command beyond rev-parse is required.

Run: python3 tests/test_fleet_package_manifest.py
"""

from __future__ import annotations

import hashlib
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

TOOLS = Path(__file__).resolve().parent.parent / "tools"
if str(TOOLS) not in sys.path:
    sys.path.insert(0, str(TOOLS))

import fleet_package_manifest as fpm  # noqa: E402

SYNTHETIC_ROSTER = {
    "w17-fake": {
        "tier": "active",
        "source_text": "synthetic",
        "owned": [
            "runtime/src/fake.c",
            "docs/gen/*.md",
        ],
        "expansion_note": "synthetic roster for tests",
    },
}


def make_tree(test: unittest.TestCase, **statuses: str) -> Path:
    tmp = tempfile.TemporaryDirectory()
    test.addCleanup(tmp.cleanup)
    root = Path(tmp.name)
    (root / "docs" / "fleet" / "status").mkdir(parents=True)
    for name, text in statuses.items():
        (root / "docs" / "fleet" / "status" / f"{name}.md").write_text(text)
    return root


class TokenTest(unittest.TestCase):
    def test_path_like_tokens(self):
        for tok in (
            "runtime/src/winshim.c",
            "docs/fleet/status/x.md",
            "`runtime/src/winshim.c`",
            "Makefile",
            "README.md",
            ".github/workflows/ci.yml",
            "metadata/names/game114b_names.toml",
        ):
            self.assertTrue(fpm.is_path_token(tok), tok)

    def test_non_path_tokens(self):
        for tok in (
            "(new)",
            "new",
            "annotations:",
            "fix)",
            "PASS",
            "--out",
            "v1.14b",
            "etc.",
            "make",
            "12,345",
            "PE/MPQ/adapter",
            "boundary/checksum",
            "b4de0746b7b289ea01b2b3018775548c1e0102b858983ed44466f6d6151fd1f6",
        ):
            self.assertFalse(fpm.is_path_token(tok), tok)

    def test_trailing_punctuation_stripped(self):
        self.assertTrue(fpm.is_path_token("docs/x.md,"))
        self.assertEqual("docs/x.md", "docs/x.md,".strip(fpm.TOKEN_STRIP))


class ExtractTest(unittest.TestCase):
    READY = """# owner — status

Some preamble.

## READY TO COMMIT — exact file list

- runtime/src/a.c (new)
- runtime/inc/b.h
- docs/x.md, docs/y.md
1. tools/z.py
2) Makefile
- `nice -n 10 python3 tools/recomp/test_pcodelift_flags.py` — skipped command
- lonely annotation mentions build/cache.o and priv/secret.dat, never staged

lonely prose line mentions runtime/src/maybe.c but is not a list item

    indented code: make build/a.o
```sh
nice -n 10 python3 tools/recomp/test_pcodelift_flags.py
```

## Verification

- this bullet belongs to the NEXT heading and must not be extracted
"""
    # the trailing bullet lives under "## Verification"; the parser must stop

    def test_extracts_exact_list(self):
        self.assertEqual(
            fpm.extract_ready_paths(self.READY),
            [
                "runtime/src/a.c",
                "runtime/inc/b.h",
                "docs/x.md",
                "docs/y.md",
                "tools/z.py",
                "Makefile",
            ],
        )

    def test_no_heading_returns_none(self):
        self.assertIsNone(fpm.extract_ready_paths("# status\n\ntext only\n"))

    def test_title_mentioning_ready_does_not_anchor(self):
        text = (
            "# owner — refresh complete, READY TO COMMIT\n\n"
            "## Results\n\n- not/a/list.md\n"
        )
        self.assertIsNone(fpm.extract_ready_paths(text))

    def test_plain_ready_line_anchors(self):
        text = (
            "# owner\n\n"
            "READY TO COMMIT (source package; limits above):\n\n"
            "- runtime/src/one.c\n- docs/two.md\n\n"
            "## Verification\n\n- ignored/after.c\n"
        )
        self.assertEqual(
            fpm.extract_ready_paths(text), ["runtime/src/one.c", "docs/two.md"]
        )

    def test_empty_ready_returns_empty_list(self):
        self.assertEqual(fpm.extract_ready_paths("## READY\n\n(none yet)\n"), [])

    def test_duplicate_tokens_deduped(self):
        text = "## READY\n\n- a/b.c\n- a/b.c  (dup)\n"
        self.assertEqual(fpm.extract_ready_paths(text), ["a/b.c"])

    def test_hash_ledger_lines_skipped(self):
        text = (
            "## READY\n\n"
            "- platform/host/cine.h\n"
            "Frozen-source sha256 at verification time:\n"
            "- cine.h           "
            "b4de0746b7b289ea01b2b3018775548c1e0102b858983ed44466f6d6151fd1f6\n"
            "- CINEMATICS.md    "
            "41565936c87871237255e00e23cbfb3847a982420a60992cf2463e052db7477b\n"
        )
        self.assertEqual(fpm.extract_ready_paths(text), ["platform/host/cine.h"])

    def test_prose_slashes_without_extension_rejected(self):
        text = (
            "## READY\n\n"
            "- runtime/src/d2s_test.c (modified: +26 boundary/checksum checks)\n"
            "- Boot owner must supply runtime PE/MPQ/adapter initialization\n"
        )
        self.assertEqual(
            fpm.extract_ready_paths(text), ["runtime/src/d2s_test.c"]
        )

    def test_multiline_annotation_continuation_ignored(self):
        text = (
            "## READY\n\n"
            "- runtime/src/mixer.c   (git state: UNTRACKED — inherited wave10\n"
            "  mixer + my 4-line fix; stage the whole file)\n"
            "- docs/x.md\n"
        )
        self.assertEqual(
            fpm.extract_ready_paths(text), ["runtime/src/mixer.c", "docs/x.md"]
        )


class BuildTest(unittest.TestCase):
    def _manifest(self, root: Path) -> dict:
        return fpm.build_manifest(root, snapshot=SYNTHETIC_ROSTER)

    def test_hash_present_missing_flagged(self):
        root = make_tree(self,
            owner="## READY TO COMMIT\n\n- present/a.c\n- absent/b.c\n"
        )
        (root / "present").mkdir()
        (root / "present" / "a.c").write_bytes(b"hello\n")
        m = self._manifest(root)
        ready = {e["path"]: e for e in m["packages"]["owner"]["ready"]}
        self.assertEqual(
            ready["present/a.c"]["sha256"],
            fpm.hashlib.sha256(b"hello\n").hexdigest(),
        )
        self.assertEqual(ready["present/a.c"]["bytes"], 6)
        self.assertNotIn("missing", ready["present/a.c"])
        self.assertTrue(ready["absent/b.c"]["missing"])
        self.assertNotIn("sha256", ready["absent/b.c"])
        self.assertEqual(
            m["warnings"]["missing"],
            [{"owner": "owner", "path": "absent/b.c"}],
        )
        self.assertEqual(m["counts"]["missing_files"], 1)

    def test_overlap_warning_across_owners(self):
        root = make_tree(self,
            alice="## READY\n\n- shared/x.c\n- alice/only.c\n",
            bob="## READY\n\n- shared/x.c\n",
        )
        (root / "shared").mkdir()
        (root / "shared" / "x.c").write_text("x\n")
        m = self._manifest(root)
        self.assertEqual(
            m["warnings"]["ready_overlap"],
            [{"path": "shared/x.c", "owners": ["alice", "bob"]}],
        )

    def test_active_owner_marked_and_recorded(self):
        root = make_tree(self,
            terminal="## READY\n\n- runtime/src/fake.c\n- normal/keep.c\n"
        )
        (root / "runtime" / "src").mkdir(parents=True)
        (root / "runtime" / "src" / "fake.c").write_text("f\n")
        (root / "normal").mkdir()
        (root / "normal" / "keep.c").write_text("k\n")
        m = self._manifest(root)
        ready = {e["path"]: e for e in m["packages"]["terminal"]["ready"]}
        self.assertEqual(ready["runtime/src/fake.c"]["active_owner"], "w17-fake")
        self.assertNotIn("active_owner", ready["normal/keep.c"])
        self.assertEqual(
            m["warnings"]["active_owner_claims"],
            [{"path": "runtime/src/fake.c", "ready_owner": "terminal",
              "active_owner": "w17-fake"}],
        )
        # claimant differs from the snapshot owner: superseded + blocked
        self.assertTrue(ready["runtime/src/fake.c"]["staging_blocked"])
        self.assertTrue(any(
            r.startswith("superseded-claim")
            for r in ready["runtime/src/fake.c"]["staging_block_reasons"]
        ))
        self.assertEqual(len(m["warnings"]["superseded_claims"]), 1)
        # unowned path: blocked as ownership-unknown
        self.assertEqual(ready["normal/keep.c"]["ownership"], "unowned")
        self.assertTrue(ready["normal/keep.c"]["staging_blocked"])

    def test_roster_glob_pattern(self):
        root = make_tree(self, lane="## READY\n\n- docs/gen/one.md\n")
        (root / "docs" / "gen").mkdir(parents=True)
        (root / "docs" / "gen" / "one.md").write_text("1\n")
        m = self._manifest(root)
        self.assertEqual(
            m["packages"]["lane"]["ready"][0]["active_owner"], "w17-fake"
        )

    def test_counts_and_no_ready_lists(self):
        root = make_tree(self,
            good="## READY\n\n- a/b.c\n",
            empty="## READY\n\n(none yet)\n",
            bare="# no ready section here\n",
        )
        m = self._manifest(root)
        self.assertEqual(m["counts"]["status_files_scanned"], 3)
        self.assertEqual(m["counts"]["packages_with_ready_files"], 1)
        self.assertEqual(m["counts"]["status_without_ready_section"], ["bare"])
        self.assertEqual(m["counts"]["status_with_empty_ready"], ["empty"])

    def test_deterministic_rendering(self):
        text = "## READY\n\n- b/b.c\n- a/a.c\n"
        m1 = fpm.render_json(self._manifest(make_tree(self, x=text)))
        m2 = fpm.render_json(self._manifest(make_tree(self, x=text)))
        self.assertEqual(m1, m2)
        parsed = json.loads(m1)
        self.assertEqual(parsed["schema"], fpm.SCHEMA)
        self.assertIn("not acceptance", parsed["disclaimer"])

    def test_manifest_self_entry_not_hashed(self):
        # the manifest file itself is a READY file of its own lane; its entry
        # must carry "self": true and no sha256, or --check could never pass
        root = make_tree(self, owner="## READY\n\n- docs/fleet/PACKAGES.json\n")
        (root / "docs" / "fleet").mkdir(parents=True, exist_ok=True)
        (root / "docs" / "fleet" / "PACKAGES.json").write_text("{}\n")
        m = fpm.build_manifest(root, snapshot=SYNTHETIC_ROSTER,
                               manifest_out="docs/fleet/PACKAGES.json")
        entry = m["packages"]["owner"]["ready"][0]
        self.assertTrue(entry["self"])
        self.assertNotIn("sha256", entry)
        self.assertNotIn("bytes", entry)
        # rendering is stable even though the file's own bytes differ per write
        r1 = fpm.render_json(fpm.build_manifest(root, snapshot=SYNTHETIC_ROSTER,
                                                manifest_out="docs/fleet/PACKAGES.json"))
        (root / "docs" / "fleet" / "PACKAGES.json").write_text('{"bigger": true}\n')
        r2 = fpm.render_json(fpm.build_manifest(root, snapshot=SYNTHETIC_ROSTER,
                                                manifest_out="docs/fleet/PACKAGES.json"))
        self.assertEqual(r1, r2)

    def test_git_head_none_outside_repo(self):
        m = self._manifest(make_tree(self, x="## READY\n\n- a/b.c\n"))
        self.assertIsNone(m["git_head"])


class SnapshotTest(unittest.TestCase):
    """Ownership comes only from the explicit machine-readable snapshot."""

    def test_normalize_task_name(self):
        self.assertEqual(
            fpm.normalize_task_name(
                "wave17-20261007-w17-package-manifest-r1"),
            "w17-package-manifest",
        )
        self.assertEqual(
            fpm.normalize_task_name("wave18-20261007-w18-build-r1"),
            "w18-build",
        )
        self.assertEqual(fpm.normalize_task_name("w19-world-target"),
                         "w19-world-target")

    def test_roster_json_conversion(self):
        root = make_tree(self, x="# nothing\n")
        snap_path = root / "build" / "fleet-wave20" / "roster.json"
        snap_path.parent.mkdir(parents=True)
        raw = {
            "tasks": [
                {"name": "w20-lane", "kind": "flash",
                 "owned": "tools/a.py, tests/test_a.py, docs/A.md"},
                {"name": "w20-pathless", "owned": None},
            ],
            "prior": [
                {"name": "wave17-20261007-w17-package-manifest-r1",
                 "status": "completed"},
                {"name": "wave19-20261007-w19-world-target-r1",
                 "status": "running"},
            ],
        }
        snap_path.write_text(json.dumps(raw))
        snap = fpm.load_roster_snapshot(snap_path, root)
        self.assertIsNone(snap["wave"])  # snapshot declares no wave
        self.assertEqual(snap["source"], "build/fleet-wave20/roster.json")
        self.assertEqual(
            snap["snapshot_sha256"],
            hashlib.sha256(snap_path.read_bytes()).hexdigest(),
        )
        self.assertEqual(
            snap["owners"]["w20-lane"]["owned"],
            ["tools/a.py", "tests/test_a.py", "docs/A.md"],
        )
        self.assertEqual(snap["owners"]["w20-lane"]["tier"], "active")
        self.assertEqual(snap["owners"]["w20-lane"]["kind"], "flash")
        # pathless lane recorded, not guessed
        self.assertEqual(
            snap["ignored_tasks"],
            [{"name": "w20-pathless",
              "reason": "owned is not a non-empty string"}],
        )
        self.assertEqual(
            snap["prior"],
            [
                {"name": "w17-package-manifest", "status": "completed"},
                {"name": "w19-world-target", "status": "running"},
            ],
        )

    def test_roster_json_all_tasks_pathless_is_unusable(self):
        root = make_tree(self, x="# nothing\n")
        snap_path = root / "snap.json"
        snap_path.write_text(json.dumps(
            {"tasks": [{"name": "w", "owned": None}]}))
        with self.assertRaises(fpm.SnapshotError):
            fpm.load_roster_snapshot(snap_path, root)

    def test_unusable_snapshots_raise(self):
        root = make_tree(self, x="# nothing\n")
        path = root / "snap.json"
        path.write_text("{not json")
        with self.assertRaises(fpm.SnapshotError):
            fpm.load_roster_snapshot(path, root)
        path.write_text('{"tasks": []}')
        with self.assertRaises(fpm.SnapshotError):
            fpm.load_roster_snapshot(path, root)
        path.write_text(json.dumps(
            {"tasks": [{"name": "w", "owned": "build/x.o"}]}))
        with self.assertRaises(fpm.SnapshotError):
            fpm.load_roster_snapshot(path, root)
        path.write_text(json.dumps({"tasks": [{"name": "w"}]}))
        with self.assertRaises(fpm.SnapshotError):
            fpm.load_roster_snapshot(path, root)

    def test_outdated_wave_rejected(self):
        # the original bug: a wave-18 snapshot must not be silently reused
        # as "current" — under require_wave it is a hard error.
        snap = {"wave": 18, "owners": {
            "w18-old": {"tier": "active", "owned": ["a/b.c"],
                        "source_text": "s", "expansion_note": "e"},
        }, "prior": []}
        root = make_tree(self, x="## READY\n\n- a/b.c\n")
        with self.assertRaises(fpm.SnapshotError) as ctx:
            fpm.build_manifest(root, snapshot=snap, require_wave=20)
        self.assertIn("outdated snapshot wave 18", str(ctx.exception))
        # matching wave is accepted
        m = fpm.build_manifest(root, snapshot=snap, require_wave=18)
        self.assertEqual(m["roster"]["wave"], 18)

    def test_missing_wave_rejected_under_require(self):
        root = make_tree(self, x="## READY\n\n- a/b.c\n")
        with self.assertRaises(fpm.SnapshotError) as ctx:
            fpm.build_manifest(root, snapshot=SYNTHETIC_ROSTER,
                               require_wave=20)
        self.assertIn("declares no wave", str(ctx.exception))
        with self.assertRaises(fpm.SnapshotError):
            fpm.build_manifest(root, snapshot=None, require_wave=20)

    def test_unknown_ownership_blocks_staging(self):
        root = make_tree(self, owner="## READY\n\n- legacy/kept.c\n")
        (root / "legacy").mkdir()
        (root / "legacy" / "kept.c").write_text("k\n")
        m = fpm.build_manifest(root, snapshot=SYNTHETIC_ROSTER)
        entry = m["packages"]["owner"]["ready"][0]
        self.assertEqual(entry["ownership"], "unowned")
        self.assertTrue(entry["staging_blocked"])
        self.assertTrue(any(
            r.startswith("ownership-unknown")
            for r in entry["staging_block_reasons"]
        ))
        self.assertEqual(m["counts"]["active_owner_marked"], 0)
        self.assertEqual(m["counts"]["staging_unblocked_paths"], 0)
        self.assertEqual(m["counts"]["staging_blocked_paths"], 1)

    def test_ambiguous_snapshot_ownership_blocks(self):
        snap = {"wave": 20, "owners": {
            "lane-a": {"tier": "active", "owned": ["shared/x.c"],
                       "source_text": "s", "expansion_note": "e"},
            "lane-b": {"tier": "active", "owned": ["shared/*"],
                       "source_text": "s", "expansion_note": "e"},
        }, "prior": []}
        root = make_tree(self, lane_c="## READY\n\n- shared/x.c\n")
        (root / "shared").mkdir()
        (root / "shared" / "x.c").write_text("x\n")
        m = fpm.build_manifest(root, snapshot=snap)
        entry = m["packages"]["lane_c"]["ready"][0]
        self.assertEqual(entry["ownership"], "snapshot-ambiguous")
        self.assertNotIn("active_owner", entry)
        self.assertTrue(entry["staging_blocked"])
        self.assertTrue(any(
            r.startswith("ownership-ambiguous")
            for r in entry["staging_block_reasons"]
        ))
        self.assertEqual(m["counts"]["active_owner_marked"], 0)

    def test_inherited_active_owner_blocks_prior_owner_claim(self):
        # w19-world-target inherited boot paths through the w17-world chain;
        # an old w12-boot READY list must not stage them.
        snap = {"wave": 20, "owners": {
            "w19_world_target": {
                "tier": "active", "owned": ["platform/host/boot_probe.c"],
                "source_text": "s", "expansion_note": "e",
                "inherited_from": ["w17-world", "w12-boot"],
            },
        }, "prior": [{"name": "w12_boot", "status": "completed"}]}
        root = make_tree(self,
            w19_world_target="## READY\n\n- platform/host/boot_probe.c\n",
            w12_boot="## READY\n\n- platform/host/boot_probe.c\n",
        )
        (root / "platform" / "host").mkdir(parents=True)
        (root / "platform" / "host" / "boot_probe.c").write_text("b\n")
        m = fpm.build_manifest(root, snapshot=snap)
        w19 = {e["path"]: e for e in m["packages"]["w19_world_target"]["ready"]}
        w12 = {e["path"]: e for e in m["packages"]["w12_boot"]["ready"]}
        self.assertEqual(
            w19["platform/host/boot_probe.c"]["active_owner"],
            "w19_world_target",
        )
        # the current owner's claim is blocked only by the overlap itself
        self.assertEqual(
            w19["platform/host/boot_probe.c"]["staging_block_reasons"],
            ["ready-overlap: also claimed by w12_boot"],
        )
        # the superseded prior owner's claim is blocked for three reasons
        self.assertTrue(w12["platform/host/boot_probe.c"]["staging_blocked"])
        self.assertEqual(
            w12["platform/host/boot_probe.c"]["staging_block_reasons"],
            sorted([
                "claimant-completed: w12_boot is marked completed in the "
                "snapshot prior list",
                "ready-overlap: also claimed by w19_world_target",
                "superseded-claim: snapshot owner is w19_world_target "
                "(inherited via w12-boot, w17-world)",
            ]),
        )
        self.assertIn(
            {"path": "platform/host/boot_probe.c",
             "ready_owner": "w12_boot", "active_owner": "w19_world_target"},
            m["warnings"]["superseded_claims"],
        )

    def test_terminal_successor_takes_only_ceeded_paths(self):
        # w17-file-preflight is terminal; the successor took exactly two of
        # its three paths. The terminal owner keeps the rest.
        snap = {"wave": 19, "owners": {
            "w17_file_preflight": {
                "tier": "completed-retained",
                "owned": ["runtime/src/kernel32_files_adapters.c",
                          "tests/astra_wave17/file_access_test.c"],
                "source_text": "s", "expansion_note": "e",
            },
            "w18_file_fixture": {
                "tier": "active",
                "owned": ["tests/claude_wave4/kernel32_files_test.c",
                          "docs/reversing/adapters/KERNEL32_FILES.md"],
                "source_text": "s", "expansion_note": "e",
                "succeeds": "w17_file_preflight",
            },
        }, "prior": [{"name": "w17_file_preflight", "status": "completed"}]}
        root = make_tree(self,
            w17_file_preflight="## READY\n\n"
                "- runtime/src/kernel32_files_adapters.c\n"
                "- tests/astra_wave17/file_access_test.c\n"
                "- docs/reversing/adapters/KERNEL32_FILES.md\n",
            w18_file_fixture="## READY\n\n"
                "- docs/reversing/adapters/KERNEL32_FILES.md\n",
        )
        m = fpm.build_manifest(root, snapshot=snap)
        w17 = {e["path"]: e
               for e in m["packages"]["w17_file_preflight"]["ready"]}
        w18 = {e["path"]: e
               for e in m["packages"]["w18_file_fixture"]["ready"]}
        # ceeded path: active owner is the successor; the terminal lane's
        # claim is superseded + overlap + completed-prior blocked
        self.assertEqual(
            w17["docs/reversing/adapters/KERNEL32_FILES.md"]["active_owner"],
            "w18_file_fixture",
        )
        self.assertTrue(
            w17["docs/reversing/adapters/KERNEL32_FILES.md"]["staging_blocked"])
        # successor's own claim on the ceeded path: blocked only by overlap
        self.assertEqual(
            w18["docs/reversing/adapters/KERNEL32_FILES.md"]["active_owner"],
            "w18_file_fixture",
        )
        self.assertEqual(
            w18["docs/reversing/adapters/KERNEL32_FILES.md"]
            ["staging_block_reasons"],
            ["ready-overlap: also claimed by w17_file_preflight"],
        )
        # terminal paths nobody took: the completed-retained owner stands
        self.assertEqual(
            w17["runtime/src/kernel32_files_adapters.c"]["active_owner"],
            "w17_file_preflight",
        )
        self.assertFalse(
            w17["runtime/src/kernel32_files_adapters.c"]["staging_blocked"])
        self.assertFalse(
            w17["tests/astra_wave17/file_access_test.c"]["staging_blocked"])

    def test_completed_prior_claimant_blocked(self):
        snap = {"wave": 20, "owners": {
            "w20_manifest_roster": {
                "tier": "active",
                "owned": ["tools/fleet_package_manifest.py"],
                "source_text": "s", "expansion_note": "e",
            },
        }, "prior": [{"name": "w17_package_manifest", "status": "completed"}]}
        root = make_tree(self,
            w17_package_manifest="## READY\n\n"
                "- tools/fleet_package_manifest.py\n"
                "- docs/fleet/outbox/w17-package-manifest.md\n",
            w20_manifest_roster="## READY\n\n"
                "- tools/fleet_package_manifest.py\n",
        )
        m = fpm.build_manifest(root, snapshot=snap)
        w17 = {e["path"]: e
               for e in m["packages"]["w17_package_manifest"]["ready"]}
        w20 = {e["path"]: e
               for e in m["packages"]["w20_manifest_roster"]["ready"]}
        # historical READY list of a completed prior lane: superseded + blocked
        self.assertEqual(
            w17["tools/fleet_package_manifest.py"]["active_owner"],
            "w20_manifest_roster",
        )
        self.assertTrue(w17["tools/fleet_package_manifest.py"]
                        ["staging_blocked"])
        self.assertTrue(any(
            r.startswith("claimant-completed")
            for r in w17["tools/fleet_package_manifest.py"]
            ["staging_block_reasons"]
        ))
        self.assertTrue(any(
            r.startswith("superseded-claim")
            for r in w17["tools/fleet_package_manifest.py"]
            ["staging_block_reasons"]
        ))
        # its unowned extra claim: blocked too (unknown + completed-prior)
        self.assertEqual(
            w17["docs/fleet/outbox/w17-package-manifest.md"]["ownership"],
            "unowned",
        )
        self.assertTrue(
            w17["docs/fleet/outbox/w17-package-manifest.md"]
            ["staging_blocked"])
        # the wave-20 owner's own claim: blocked only by the overlap itself
        self.assertEqual(
            w20["tools/fleet_package_manifest.py"]["staging_block_reasons"],
            ["ready-overlap: also claimed by w17_package_manifest"],
        )
        self.assertEqual(m["counts"]["staging_unblocked_paths"], 0)

    def test_no_ownership_inference_from_ready_or_prose(self):
        # a status doc claiming "latest roster" prose must not move ownership
        snap = {"wave": 20, "owners": {
            "w-a": {"tier": "active", "owned": ["runtime/src/fake.c"],
                    "source_text": "s", "expansion_note": "e"},
        }, "prior": []}
        root = make_tree(self,
            w_b="# w-b — latest roster: w-b owns everything now\n\n"
                "## READY\n\n- runtime/src/fake.c\n- docs/other.md\n",
        )
        (root / "runtime" / "src").mkdir(parents=True)
        (root / "runtime" / "src" / "fake.c").write_text("f\n")
        m = fpm.build_manifest(root, snapshot=snap)
        ready = {e["path"]: e for e in m["packages"]["w_b"]["ready"]}
        self.assertEqual(ready["runtime/src/fake.c"]["active_owner"], "w-a")
        self.assertTrue(ready["runtime/src/fake.c"]["staging_blocked"])
        self.assertEqual(ready["docs/other.md"]["ownership"], "unowned")
        self.assertEqual(m["roster"]["source"], "inline")

    def test_snapshotless_run_blocks_all(self):
        root = make_tree(self, owner="## READY\n\n- a/b.c\n")
        m = fpm.build_manifest(root)
        self.assertIsNone(m["roster"])
        entry = m["packages"]["owner"]["ready"][0]
        self.assertEqual(entry["ownership"], "unowned")
        self.assertTrue(entry["staging_blocked"])
        self.assertEqual(m["counts"]["active_owner_marked"], 0)
        self.assertEqual(m["counts"]["staging_blocked_paths"], 1)
        self.assertEqual(m["warnings"]["superseded_claims"], [])


class NoStagingTest(unittest.TestCase):
    def test_tool_never_stages_only_readonly_git(self):
        # The tool must not stage: its only subprocess use is a read-only
        # `git rev-parse HEAD` for provenance. Anything else fails the test.
        real_run = fpm.subprocess.run
        calls: list[list[str]] = []

        def guarded(cmd, *a, **k):
            calls.append(list(cmd))
            if list(cmd)[:2] != ["git", "rev-parse"]:
                raise AssertionError(f"non-read-only subprocess call: {cmd}")
            return real_run(cmd, *a, **k)

        root = make_tree(self, owner="## READY\n\n- data/f.txt\n")
        (root / "data").mkdir()
        (root / "data" / "f.txt").write_text("x\n")
        with mock.patch.object(fpm.subprocess, "run", guarded):
            fpm.build_manifest(root, snapshot=SYNTHETIC_ROSTER)
        self.assertTrue(all(c[:2] == ["git", "rev-parse"] for c in calls))


class CliTest(unittest.TestCase):
    def test_write_check_and_drift_detection(self):
        root = make_tree(self, owner="## READY\n\n- data/f.txt\n")
        (root / "data").mkdir()
        (root / "data" / "f.txt").write_text("v1\n")
        out = "docs/fleet/PACKAGES.json"
        r1 = subprocess.run(
            [sys.executable, str(TOOLS / "fleet_package_manifest.py"),
             "--root", str(root), "--out", out, "--no-default-roster"],
            capture_output=True, text=True,
        )
        self.assertEqual(r1.returncode, 0, r1.stderr)
        written = (root / out).read_text()
        parsed = json.loads(written)
        self.assertEqual(parsed["packages"]["owner"]["ready"][0]["bytes"], 3)

        r2 = subprocess.run(
            [sys.executable, str(TOOLS / "fleet_package_manifest.py"),
             "--root", str(root), "--out", out, "--check",
             "--no-default-roster"],
            capture_output=True, text=True,
        )
        self.assertEqual(r2.returncode, 0, r2.stderr)
        self.assertIn("CHECK PASS", r2.stdout)

        # a live edit without regeneration must flip --check to FAIL
        (root / "data" / "f.txt").write_text("v2-longer\n")
        r3 = subprocess.run(
            [sys.executable, str(TOOLS / "fleet_package_manifest.py"),
             "--root", str(root), "--out", out, "--check",
             "--no-default-roster"],
            capture_output=True, text=True,
        )
        self.assertEqual(r3.returncode, 1)
        self.assertIn("CHECK FAIL", r3.stderr)

    def test_missing_out_file_fails_check(self):
        root = make_tree(self, owner="## READY\n\n- a/b.c\n")
        r = subprocess.run(
            [sys.executable, str(TOOLS / "fleet_package_manifest.py"),
             "--root", str(root), "--out", "nope.json", "--check",
             "--no-default-roster"],
            capture_output=True, text=True,
        )
        self.assertEqual(r.returncode, 1)

    def test_explicit_roster_and_require_wave_cli(self):
        root = make_tree(self, owner="## READY\n\n- data/f.txt\n")
        (root / "data").mkdir()
        (root / "data" / "f.txt").write_text("v\n")
        snap = root / "snap.json"
        snap.write_text(json.dumps({
            "wave": 18,
            "tasks": [{"name": "owner", "owned": "data/f.txt"}],
            "prior": [],
        }))
        base = [sys.executable, str(TOOLS / "fleet_package_manifest.py"),
                "--root", str(root), "--out", "docs/fleet/PACKAGES.json"]
        r_old = subprocess.run(base + ["--roster", "snap.json",
                                       "--require-wave", "20"],
                               capture_output=True, text=True)
        self.assertEqual(r_old.returncode, 2)
        self.assertIn("outdated snapshot wave 18", r_old.stderr)
        r_ok = subprocess.run(base + ["--roster", "snap.json",
                                      "--require-wave", "18", "--stdout"],
                              capture_output=True, text=True)
        self.assertEqual(r_ok.returncode, 0, r_ok.stderr)
        parsed = json.loads(r_ok.stdout)
        self.assertEqual(parsed["roster"]["wave"], 18)
        self.assertEqual(parsed["roster"]["source"], "snap.json")
        entry = parsed["packages"]["owner"]["ready"][0]
        self.assertEqual(entry["active_owner"], "owner")
        self.assertFalse(entry["staging_blocked"])
        # a snapshot without a wave field is rejected under --require-wave
        snap.write_text(json.dumps(
            {"tasks": [{"name": "w", "owned": "data/f.txt"}], "prior": []}))
        r_nwave = subprocess.run(base + ["--roster", "snap.json",
                                         "--require-wave", "20"],
                                 capture_output=True, text=True)
        self.assertEqual(r_nwave.returncode, 2)
        self.assertIn("declares no wave", r_nwave.stderr)
        # an explicit but broken snapshot is a hard error
        snap.write_text("{broken")
        r_bad = subprocess.run(base + ["--roster", "snap.json"],
                               capture_output=True, text=True)
        self.assertEqual(r_bad.returncode, 2)
        self.assertIn("SNAPSHOT ERROR", r_bad.stderr)

    def test_default_snapshot_autoload_and_recording(self):
        root = make_tree(self, owner="## READY\n\n- docs/a.md\n")
        (root / "docs").mkdir(exist_ok=True)
        (root / "docs" / "a.md").write_text("a\n")
        snap_path = root / "build" / "fleet-wave20" / "roster.json"
        snap_path.parent.mkdir(parents=True)
        snap_path.write_text(json.dumps({
            "tasks": [{"name": "owner", "owned": "docs/a.md"}],
            "prior": [{"name": "wave19-20261007-w19-world-target-r1",
                       "status": "running"}],
        }))
        r = subprocess.run(
            [sys.executable, str(TOOLS / "fleet_package_manifest.py"),
             "--root", str(root), "--out", "docs/fleet/PACKAGES.json"],
            capture_output=True, text=True,
        )
        self.assertEqual(r.returncode, 0, r.stderr)
        parsed = json.loads((root / "docs" / "fleet" / "PACKAGES.json")
                            .read_text())
        self.assertEqual(parsed["roster"]["source"],
                         "build/fleet-wave20/roster.json")
        self.assertIsNone(parsed["roster"]["wave"])
        self.assertEqual(
            parsed["roster"]["snapshot_sha256"],
            hashlib.sha256(snap_path.read_bytes()).hexdigest(),
        )
        self.assertIn("owner", parsed["roster"]["owners"])
        self.assertEqual(
            parsed["roster"]["prior"],
            [{"name": "w19-world-target", "status": "running"}],
        )
        entry = parsed["packages"]["owner"]["ready"][0]
        self.assertEqual(entry["active_owner"], "owner")
        self.assertFalse(entry["staging_blocked"])

    def test_default_snapshot_unusable_warns_and_continues(self):
        root = make_tree(self, owner="## READY\n\n- docs/a.md\n")
        (root / "docs").mkdir(exist_ok=True)
        (root / "docs" / "a.md").write_text("a\n")
        snap_path = root / "build" / "fleet-wave20" / "roster.json"
        snap_path.parent.mkdir(parents=True)
        snap_path.write_text("{broken")
        r = subprocess.run(
            [sys.executable, str(TOOLS / "fleet_package_manifest.py"),
             "--root", str(root), "--out", "docs/fleet/PACKAGES.json"],
            capture_output=True, text=True,
        )
        self.assertEqual(r.returncode, 0)
        self.assertIn("SNAPSHOT WARNING", r.stderr)
        parsed = json.loads((root / "docs" / "fleet" / "PACKAGES.json")
                            .read_text())
        self.assertIsNone(parsed["roster"])
        self.assertTrue(
            parsed["packages"]["owner"]["ready"][0]["staging_blocked"])


if __name__ == "__main__":
    unittest.main(verbosity=2)
