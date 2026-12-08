#!/usr/bin/env python3
"""Self-test for check_d2s_bundle.py — authored synthetic fixtures, no network.

Builds tiny throwaway table files and schema-valid manifests in a tmpdir and
checks that the validator: passes an intact bundle, reports tampered
(equal-size) and truncated files as distinct CHANGED failures, reports
absent files as MISSING (distinct exit code, and MISSING outranks CHANGED),
rejects ambiguous case-variant filenames instead of picking one, honours
explicit --file mappings, enforces the target executable only in explicit
mode, rejects schema-invalid manifests, never modifies any input file, and
never prints table bytes. One final test runs the tool read-only against the
real in-tree manifest + extracted tables + target when they are accessible.

Run: python3 tests/test_d2s_bundle.py
"""

from __future__ import annotations

import hashlib
import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = next(
    (p for p in [HERE, *HERE.parents] if (p / "tools" / "check_d2s_bundle.py").is_file()),
    None,
)
if ROOT is None:  # keep the failure local and obvious
    raise SystemExit("test_d2s_bundle: cannot locate tools/check_d2s_bundle.py above %s" % HERE)
TOOL = ROOT / "tools" / "check_d2s_bundle.py"
sys.path.insert(0, str(TOOL.parent))

import check_d2s_bundle as cdb  # noqa: E402

REAL_MANIFEST = ROOT / "metadata" / "assets" / "d2s_114b_tables.json"
REAL_TABLE_DIR = ROOT / "build" / "naming" / "ext" / "libd2" / "packages" / "data" / "src" / "excel"
REAL_TARGET = ROOT / "priv" / "game" / "1.14b" / "PC" / "Game.exe"

# Distinctive bytes planted inside every synthetic table; the validator must
# never echo any of this back on stdout/stderr.
MARKER = "PLANTEDTABLEBYTE-TOKEN9f2"


def fake_table(seed: int, length: int = 64) -> bytes:
    body = bytearray()
    counter = seed * 0x9E3779B9 & 0xFFFFFFFF
    while len(body) < length:
        counter = (counter * 1103515245 + 12345) & 0xFFFFFFFF
        body.append(counter >> 24 & 0xFF)
    body[: len(MARKER)] = MARKER.encode()
    return bytes(body)


class BundleFixture:
    """Author a tiny schema-valid bundle: 3 tables + optional target."""

    TABLES = ("Alpha", "Beta", "Gamma")

    def __init__(self, root: Path, with_target: bool = True):
        self.root = root
        self.tables_dir = root / "tables"
        self.tables_dir.mkdir(parents=True)
        self.blobs: dict[str, bytes] = {name: fake_table(i + 1)
                                        for i, name in enumerate(self.TABLES)}
        if with_target:
            self.target_blob = fake_table(99, length=32)
            (root / "Game.exe").write_bytes(self.target_blob)
        else:
            self.target_blob = None
        for name, blob in self.blobs.items():
            (self.tables_dir / f"{name}.txt").write_bytes(blob)
        self.manifest_path = root / "bundle.json"
        self.write_manifest(with_target=with_target)

    def manifest_dict(self, with_target: bool = True) -> dict:
        tables = [
            {
                "name": name,
                "member": f"data\\global\\excel\\{name}.txt",
                "size": len(blob),
                "sha256": hashlib.sha256(blob).hexdigest(),
            }
            for name, blob in self.blobs.items()
        ]
        manifest = {"schema_version": 1, "status": "synthetic-test", "tables": tables}
        if with_target and self.target_blob is not None:
            manifest["target"] = {
                "path": "Game.exe",
                "size": len(self.target_blob),
                "sha256": hashlib.sha256(self.target_blob).hexdigest(),
            }
        return manifest

    def write_manifest(self, with_target: bool = True, **overrides) -> None:
        manifest = self.manifest_dict(with_target=with_target)
        manifest.update(overrides)
        self.manifest_path.write_text(json.dumps(manifest, indent=2), encoding="utf-8")

    def table_path(self, name: str) -> Path:
        return self.tables_dir / f"{name}.txt"

    def target_path(self) -> Path:
        assert self.target_blob is not None
        return self.root / "Game.exe"


class BundleTestBase(unittest.TestCase):
    def setUp(self) -> None:
        tmp = tempfile.TemporaryDirectory(prefix="d2s_bundle_test_")
        self.addCleanup(tmp.cleanup)
        self.work = Path(tmp.name) / "case"
        self.work.mkdir()

    def run_tool(self, *args: str) -> subprocess.CompletedProcess:
        return subprocess.run(
            [sys.executable, str(TOOL), *args],
            capture_output=True, text=True, timeout=120,
        )

    def snapshot(self, *paths: Path) -> dict:
        return {
            str(p): (p.stat().st_size, p.stat().st_mtime_ns,
                     hashlib.sha256(p.read_bytes()).hexdigest())
            for p in paths
        }


class OkBundleTests(BundleTestBase):
    def test_intact_bundle_passes(self) -> None:
        fx = BundleFixture(self.work)
        run = self.run_tool("--manifest", str(fx.manifest_path),
                            "--table-dir", str(fx.tables_dir), "--json")
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        report = json.loads(run.stdout)
        self.assertEqual(report["result"], "pass")
        self.assertEqual([t["status"] for t in report["tables"]],
                         ["OK"] * len(BundleFixture.TABLES))

    def test_target_checked_only_when_provided(self) -> None:
        fx = BundleFixture(self.work)
        run = self.run_tool("--manifest", str(fx.manifest_path),
                            "--table-dir", str(fx.tables_dir),
                            "--target", str(fx.target_path()))
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("target", run.stdout)

    def test_require_target_mode_passes_on_match(self) -> None:
        fx = BundleFixture(self.work)
        run = self.run_tool("--manifest", str(fx.manifest_path),
                            "--table-dir", str(fx.tables_dir),
                            "--target", str(fx.target_path()),
                            "--require-target")
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)

    def test_require_target_without_target_is_usage_error(self) -> None:
        fx = BundleFixture(self.work)
        run = self.run_tool("--manifest", str(fx.manifest_path),
                            "--table-dir", str(fx.tables_dir),
                            "--require-target")
        self.assertEqual(run.returncode, cdb.EXIT_ERROR)
        self.assertIn("--require-target needs --target", run.stderr)

    def test_target_missing_fails_distinct(self) -> None:
        fx = BundleFixture(self.work)
        gone = self.work / "vanish.exe"
        fx.target_path().rename(gone)
        gone.unlink()
        run = self.run_tool("--manifest", str(fx.manifest_path),
                            "--table-dir", str(fx.tables_dir),
                            "--target", str(fx.target_path()))
        self.assertEqual(run.returncode, cdb.EXIT_MISSING)
        self.assertIn("target", run.stdout)
        self.assertIn("MISSING", run.stdout)

    def test_target_tampered_fails_changed(self) -> None:
        fx = BundleFixture(self.work)
        path = fx.target_path()
        path.write_bytes(fx.target_blob[:-1] + bytes([fx.target_blob[-1] ^ 0xFF]))
        run = self.run_tool("--manifest", str(fx.manifest_path),
                            "--table-dir", str(fx.tables_dir),
                            "--target", str(path))
        self.assertEqual(run.returncode, cdb.EXIT_CHANGED)
        self.assertIn("CHANGED", run.stdout)


class TamperMissingTests(BundleTestBase):
    def test_equal_size_tamper_is_changed_not_ok(self) -> None:
        """Same length, one flipped byte: size equality must not pass as identity."""
        fx = BundleFixture(self.work)
        path = fx.table_path("Beta")
        blob = fx.blobs["Beta"]
        path.write_bytes(blob[:-1] + bytes([blob[-1] ^ 0x01]))
        run = self.run_tool("--manifest", str(fx.manifest_path),
                            "--table-dir", str(fx.tables_dir), "--json")
        self.assertEqual(run.returncode, cdb.EXIT_CHANGED)
        report = json.loads(run.stdout)
        by_name = {t["name"]: t for t in report["tables"]}
        self.assertEqual(by_name["Beta"]["status"], "CHANGED")
        self.assertEqual(by_name["Beta"]["reason"], "changed:sha256")
        self.assertEqual(by_name["Beta"]["actual_size"], len(blob))
        self.assertEqual(by_name["Alpha"]["status"], "OK")
        self.assertEqual(by_name["Gamma"]["status"], "OK")

    def test_truncated_table_is_changed_with_size_reason(self) -> None:
        fx = BundleFixture(self.work)
        fx.table_path("Gamma").write_bytes(fx.blobs["Gamma"][:20])
        run = self.run_tool("--manifest", str(fx.manifest_path),
                            "--table-dir", str(fx.tables_dir), "--json")
        self.assertEqual(run.returncode, cdb.EXIT_CHANGED)
        report = json.loads(run.stdout)
        by_name = {t["name"]: t for t in report["tables"]}
        self.assertEqual(by_name["Gamma"]["reason"], "changed:size+sha256")

    def test_missing_table_exit_code_distinct_from_changed(self) -> None:
        fx = BundleFixture(self.work)
        fx.table_path("Alpha").unlink()
        run = self.run_tool("--manifest", str(fx.manifest_path),
                            "--table-dir", str(fx.tables_dir), "--json")
        self.assertEqual(run.returncode, cdb.EXIT_MISSING)
        self.assertNotEqual(cdb.EXIT_MISSING, cdb.EXIT_CHANGED)
        report = json.loads(run.stdout)
        by_name = {t["name"]: t for t in report["tables"]}
        self.assertEqual(by_name["Alpha"]["status"], "MISSING")
        self.assertEqual(by_name["Alpha"]["reason"], "absent")

    def test_missing_outranks_changed(self) -> None:
        fx = BundleFixture(self.work)
        fx.table_path("Alpha").unlink()
        blob = fx.blobs["Beta"]
        fx.table_path("Beta").write_bytes(blob[:-1] + bytes([blob[-1] ^ 0x01]))
        run = self.run_tool("--manifest", str(fx.manifest_path),
                            "--table-dir", str(fx.tables_dir))
        self.assertEqual(run.returncode, cdb.EXIT_MISSING)
        self.assertIn("Alpha", run.stdout)
        self.assertIn("Beta", run.stdout)

    def test_uncovered_table_is_missing(self) -> None:
        """No --file/--table-dir: every table is MISSING, not silently skipped."""
        fx = BundleFixture(self.work)
        run = self.run_tool("--manifest", str(fx.manifest_path))
        self.assertEqual(run.returncode, cdb.EXIT_MISSING)
        self.assertEqual(run.stdout.count("MISSING"), len(BundleFixture.TABLES))


class PathAmbiguityTests(BundleTestBase):
    def test_case_variant_pair_is_ambiguous_never_silent_pick(self) -> None:
        fx = BundleFixture(self.work)
        correct = fx.blobs["Alpha"]
        (fx.tables_dir / "alpha.txt").write_bytes(correct)  # case variant, right bytes
        (fx.tables_dir / "Alpha.txt").write_bytes(b"decoy")  # exact case, wrong bytes
        run = self.run_tool("--manifest", str(fx.manifest_path),
                            "--table-dir", str(fx.tables_dir), "--json")
        self.assertEqual(run.returncode, cdb.EXIT_AMBIGUOUS)
        report = json.loads(run.stdout)
        by_name = {t["name"]: t for t in report["tables"]}
        self.assertEqual(by_name["Alpha"]["status"], "AMBIGUOUS")
        self.assertIn("alpha.txt", by_name["Alpha"]["reason"])
        self.assertIn("Alpha.txt", by_name["Alpha"]["reason"])

    def test_single_case_insensitive_match_is_resolved_and_reported(self) -> None:
        fx = BundleFixture(self.work)
        fx.table_path("Gamma").rename(fx.tables_dir / "gamma.txt")
        run = self.run_tool("--manifest", str(fx.manifest_path),
                            "--table-dir", str(fx.tables_dir), "--json")
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        report = json.loads(run.stdout)
        by_name = {t["name"]: t for t in report["tables"]}
        self.assertEqual(by_name["Gamma"]["status"], "OK")
        self.assertTrue(by_name["Gamma"]["path"].endswith("gamma.txt"))


class ExplicitMappingTests(BundleTestBase):
    def test_explicit_mapping_overrides_directory(self) -> None:
        fx = BundleFixture(self.work)
        copy_dir = self.work / "other"
        copy_dir.mkdir()
        (copy_dir / "Beta.txt").write_bytes(fx.blobs["Beta"])
        fx.table_path("Beta").write_bytes(b"tampered in table-dir")
        run = self.run_tool("--manifest", str(fx.manifest_path),
                            "--table-dir", str(fx.tables_dir),
                            "--file", f"Beta={copy_dir / 'Beta.txt'}", "--json")
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        report = json.loads(run.stdout)
        by_name = {t["name"]: t for t in report["tables"]}
        self.assertEqual(by_name["Beta"]["source"], "explicit")
        self.assertTrue(by_name["Beta"]["path"].startswith(str(copy_dir)))

    def test_explicit_mapping_by_member_path(self) -> None:
        fx = BundleFixture(self.work)
        run = self.run_tool("--manifest", str(fx.manifest_path),
                            "--file",
                            f"data\\global\\excel\\Gamma.txt={fx.table_path('Gamma')}")
        self.assertEqual(run.returncode, 2)  # Alpha/Beta uncovered -> MISSING

    def test_unknown_explicit_key_is_usage_error(self) -> None:
        fx = BundleFixture(self.work)
        run = self.run_tool("--manifest", str(fx.manifest_path),
                            "--file", f"Nonexistent={fx.table_path('Alpha')}")
        self.assertEqual(run.returncode, cdb.EXIT_ERROR)
        self.assertIn("matches no manifest table", run.stderr)

    def test_ambiguous_explicit_key_is_usage_error(self) -> None:
        fx = BundleFixture(self.work)
        manifest = fx.manifest_dict()
        manifest["tables"].append({
            "name": "AlphaAlt",
            "member": "data\\other\\Alpha.txt",
            "size": len(fx.blobs["Alpha"]),
            "sha256": hashlib.sha256(fx.blobs["Alpha"]).hexdigest(),
        })
        fx.manifest_path.write_text(json.dumps(manifest), encoding="utf-8")
        run = self.run_tool("--manifest", str(fx.manifest_path),
                            "--file", f"Alpha.txt={fx.table_path('Alpha')}")
        self.assertEqual(run.returncode, cdb.EXIT_ERROR)
        self.assertIn("2 manifest tables", run.stderr)

    def test_explicit_missing_path_is_missing(self) -> None:
        fx = BundleFixture(self.work)
        run = self.run_tool("--manifest", str(fx.manifest_path),
                            "--file", f"Alpha={self.work / 'nope.txt'}")
        self.assertEqual(run.returncode, cdb.EXIT_MISSING)
        self.assertIn("Alpha", run.stdout)


class ManifestSchemaTests(BundleTestBase):
    def test_wrong_schema_version_rejected(self) -> None:
        fx = BundleFixture(self.work)
        fx.write_manifest(schema_version=2)
        run = self.run_tool("--manifest", str(fx.manifest_path),
                            "--table-dir", str(fx.tables_dir))
        self.assertEqual(run.returncode, cdb.EXIT_ERROR)
        self.assertIn("schema_version", run.stderr)

    def test_non_json_manifest_rejected(self) -> None:
        fx = BundleFixture(self.work)
        fx.manifest_path.write_text("not json {", encoding="utf-8")
        run = self.run_tool("--manifest", str(fx.manifest_path),
                            "--table-dir", str(fx.tables_dir))
        self.assertEqual(run.returncode, cdb.EXIT_ERROR)

    def test_missing_table_field_rejected(self) -> None:
        fx = BundleFixture(self.work)
        manifest = fx.manifest_dict()
        del manifest["tables"][1]["sha256"]
        fx.manifest_path.write_text(json.dumps(manifest), encoding="utf-8")
        run = self.run_tool("--manifest", str(fx.manifest_path),
                            "--table-dir", str(fx.tables_dir))
        self.assertEqual(run.returncode, cdb.EXIT_ERROR)
        self.assertIn("sha256", run.stderr)

    def test_bad_hash_format_rejected(self) -> None:
        fx = BundleFixture(self.work)
        manifest = fx.manifest_dict()
        manifest["tables"][0]["sha256"] = "DEADBEEF"
        fx.manifest_path.write_text(json.dumps(manifest), encoding="utf-8")
        run = self.run_tool("--manifest", str(fx.manifest_path),
                            "--table-dir", str(fx.tables_dir))
        self.assertEqual(run.returncode, cdb.EXIT_ERROR)

    def test_duplicate_table_names_rejected(self) -> None:
        fx = BundleFixture(self.work)
        manifest = fx.manifest_dict()
        manifest["tables"].append(dict(manifest["tables"][0]))
        fx.manifest_path.write_text(json.dumps(manifest), encoding="utf-8")
        run = self.run_tool("--manifest", str(fx.manifest_path),
                            "--table-dir", str(fx.tables_dir))
        self.assertEqual(run.returncode, cdb.EXIT_ERROR)
        self.assertIn("duplicate table name", run.stderr)

    def test_missing_manifest_file_is_usage_error(self) -> None:
        fx = BundleFixture(self.work)
        run = self.run_tool("--manifest", str(self.work / "absent.json"),
                            "--table-dir", str(fx.tables_dir))
        self.assertEqual(run.returncode, cdb.EXIT_ERROR)


class PurityTests(BundleTestBase):
    def test_inputs_are_never_modified(self) -> None:
        fx = BundleFixture(self.work)
        inputs = [fx.manifest_path, fx.target_path()] + [
            fx.table_path(n) for n in BundleFixture.TABLES
        ]
        before = self.snapshot(*inputs)
        run = self.run_tool("--manifest", str(fx.manifest_path),
                            "--table-dir", str(fx.tables_dir),
                            "--target", str(fx.target_path()))
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertEqual(self.snapshot(*inputs), before)

    def test_no_table_bytes_in_output(self) -> None:
        fx = BundleFixture(self.work)
        # Tamper one table too: failures must also avoid echoing bytes.
        blob = fx.blobs["Gamma"]
        fx.table_path("Gamma").write_bytes(blob[:-1] + bytes([blob[-1] ^ 0x01]))
        run = self.run_tool("--manifest", str(fx.manifest_path),
                            "--table-dir", str(fx.tables_dir),
                            "--target", str(fx.target_path()))
        combined = run.stdout + run.stderr
        self.assertEqual(run.returncode, cdb.EXIT_CHANGED)
        self.assertNotIn(MARKER, combined)
        for name, blob in fx.blobs.items():
            self.assertNotIn(blob.hex(), combined)

    def test_json_output_has_no_bytes_either(self) -> None:
        fx = BundleFixture(self.work)
        run = self.run_tool("--manifest", str(fx.manifest_path),
                            "--table-dir", str(fx.tables_dir), "--json")
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertNotIn(MARKER, run.stdout + run.stderr)
        report = json.loads(run.stdout)  # pure metadata, still valid JSON
        self.assertEqual(report["result"], "pass")


def real_bundle_accessible() -> bool:
    if not REAL_MANIFEST.is_file() or not REAL_TARGET.is_file():
        return False
    if not REAL_TABLE_DIR.is_dir():
        return False
    try:
        manifest = json.loads(REAL_MANIFEST.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return False
    names = {t.get("name") for t in manifest.get("tables", [])}
    expected = {"Armor", "Weapons", "Misc", "ItemTypes", "ItemStatCost"}
    if names != expected:
        return False
    return all((REAL_TABLE_DIR / f"{n}.txt").is_file() for n in expected)


@unittest.skipUnless(real_bundle_accessible(), "real bundle not accessible")
class RealBundleTests(BundleTestBase):
    def test_real_manifest_tables_and_target_read_only(self) -> None:
        """The one actual check: real manifest, real tables, real target.

        Read-only end to end: manifest and every input file must be
        byte-identical (size, mtime, sha256) after the run.
        """
        inputs = [REAL_MANIFEST, REAL_TARGET,
                  *(REAL_TABLE_DIR / f"{n}.txt"
                    for n in ("Armor", "Weapons", "Misc", "ItemTypes", "ItemStatCost"))]
        before = self.snapshot(*inputs)
        run = self.run_tool(
            "--manifest", str(REAL_MANIFEST),
            "--table-dir", str(REAL_TABLE_DIR),
            "--target", str(REAL_TARGET), "--require-target",
        )
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("RESULT: pass", run.stdout)
        self.assertIn("sha256 ok", run.stdout)
        self.assertEqual(self.snapshot(*inputs), before)

    def test_real_manifest_detects_one_tampered_copy(self) -> None:
        """Copy the real tables to a tmpdir, tamper one, expect exit 3."""
        tmp = tempfile.TemporaryDirectory(prefix="d2s_bundle_real_tamper_")
        self.addCleanup(tmp.cleanup)
        tables = Path(tmp.name) / "tables"
        tables.mkdir()
        tampered = "Misc"
        for name in ("Armor", "Weapons", "Misc", "ItemTypes", "ItemStatCost"):
            blob = (REAL_TABLE_DIR / f"{name}.txt").read_bytes()
            if name == tampered:
                blob = blob[:-1] + bytes([blob[-1] ^ 0x01])
            (tables / f"{name}.txt").write_bytes(blob)
        run = self.run_tool("--manifest", str(REAL_MANIFEST), "--table-dir", str(tables))
        self.assertEqual(run.returncode, cdb.EXIT_CHANGED)
        self.assertIn(tampered, run.stdout)
        self.assertIn("Armor", run.stdout)  # the other four still pass
        self.assertIn("RESULT: fail", run.stdout)


if __name__ == "__main__":
    unittest.main(verbosity=2)
