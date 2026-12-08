#!/usr/bin/env python3
"""Source-only smoke for the curated wave-35 stdlib tool set.

Proves, with Python stdlib only and NO C compiler step, NO game bytes and
NO priv/ access, that the three curated source-only items work from a
minimal explicitly-staged tree:

  1. gameplay input generator  — tools/recomp/make_gameplay_input_plan.py
     (--list + byte-identical regeneration; owner suite green in the
     staged tree)
  2. ownership index           — tools/fleet_owner_index.py
     (--stdout read-only over the staged tree with an authored manifest;
     embedded roster never lists a priv/ path)
  3. save fixture runner planning — tools/run_fleet_fixture.py
     (--list allowlist planning; owner self-test green in the staged tree;
     real compile lanes stay out of scope, see docs/fleet/FOCUSED_FIXTURES.md)

Honesty contract:

  * The staged tree is copied from the CURRENT WORKTREE bytes. This is an
    explicit current-worktree claim, never a "HEAD clean checkout" claim:
    `platform/host/boot_probe.c` is staged as a named DEPENDENCY because
    the gameplay owner suite pins input_load() schema facts that do not
    exist at HEAD (w34-commit-closure-check evidence).
  * A manifest file that is missing from the worktree raises a named
    MISSING_DEPENDENCY classification (test skipped with the path named),
    which is distinct from a smoke failure.
  * The staged tree contains no priv/ directory at all, so no smoke step
    can scan private game evidence; the smoke passes without it, which is
    the point: missing private evidence is not a failure here.
  * All outputs go to one unique per-run directory under
    build/w35-source-only-smoke/smoke/ (gitignored); the ownership index
    is only ever run with --stdout (it writes nothing); nothing outside
    the run directory and the staged tree is written.

Run: python3 tests/astra_wave35/test_source_only_smoke.py
"""

from __future__ import annotations

import hashlib
import json
import os
import secrets
import shutil
import subprocess
import sys
import tempfile
import time
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]

# (path, role, note) — role is "package" (the curated item itself) or
# "dependency" (needed by a package, staged explicitly from worktree
# bytes, never claimed to be HEAD content).
MANIFEST = [
    ("tools/recomp/make_gameplay_input_plan.py", "package",
     "IP1 gameplay input generator (emits bootrunner --input plans; "
     "private output only, never runs the game)"),
    ("tests/astra_wave29/test_gameplay_input_plan.py", "package",
     "IP1 owner suite (parser mirror, determinism, metadata, negatives)"),
    ("docs/fleet/GAMEPLAY_INPUT_PLANS.md", "package",
     "IP1 recipe + frozen hash table (reference documentation)"),
    ("platform/host/boot_probe.c", "dependency",
     "MODIFIED worktree bytes (M vs HEAD 80c922e, boot lineage owner "
     "w33-combat-observation): the owner suite's SchemaCrossCheckTests pin "
     "input_load() schema facts that exist only in the modified file. "
     "Staging it is an explicit current-worktree claim, NOT a "
     "clean-checkout claim."),
    ("tools/fleet_owner_index.py", "package",
     "fleet ownership index tool (stdlib, read-only; --stdout writes "
     "nothing)"),
    ("tests/astra_wave33/test_fleet_owner_index.py", "package",
     "ownership index self-test (synthetic trees + embedded-roster facts)"),
    ("docs/fleet/OWNER_INDEX.md", "package",
     "ownership index doc (roster honesty contract)"),
    ("tools/run_fleet_fixture.py", "package",
     "focused fixture runner (allowlisted published link sets; --list "
     "planning needs no compiler)"),
    ("tests/astra_wave26/test_run_fleet_fixture.py", "package",
     "runner self-test (synthetic planning; real-compile classes skip "
     "when no C compiler is on PATH)"),
    ("docs/fleet/FOCUSED_FIXTURES.md", "package",
     "runner allowlist doc (exact published link sets)"),
    ("docs/fleet/AUDIO_INTEGRATION_GAPS.md", "dependency",
     "published evidence doc pinned by the runner allowlist self-test "
     "(reference-only, staged from worktree bytes)"),
    ("docs/fleet/DISPATCH_INTEGRATION_GAPS.md", "dependency",
     "published evidence doc pinned by the runner allowlist self-test, "
     "also the dispatch-negative-remove control's reference"),
    ("docs/fleet/SAVE_BOUNDARY_RESULTS.md", "dependency",
     "published evidence doc pinned by the runner allowlist self-test"),
    ("docs/reversing/D2S_INITIAL.md", "dependency",
     "published evidence doc pinned by the runner allowlist self-test"),
    ("docs/fleet/CINE_FRAME_COPY.md", "dependency",
     "published evidence doc pinned by the runner allowlist self-test"),
    ("docs/fleet/CINE_FRAME_SESSION.md", "dependency",
     "published evidence doc pinned by the runner allowlist self-test"),
]

GAMEPLAY_PLANS = ["character-stats", "inventory-open-close",
                  "npc-dialogue", "save-exit", "town-movement"]
FIXTURE_NAMES = ["audio", "cine-frame-copy", "cine-frame-session",
                 "dispatch", "dispatch-negative-remove", "initial-save",
                 "save-boundary"]

MANIFEST_SCHEMA = "source-only-smoke-manifest/1"


class MissingDependency(Exception):
    """A manifest file is absent from the staging source (named, never
    silently treated as a smoke failure)."""


# ---- per-run unique output directory and staged tree (lazy singletons) ----

_STATE: dict = {}


def run_dir() -> Path:
    if "run_dir" not in _STATE:
        stamp = time.strftime("%Y%m%dT%H%M%SZ", time.gmtime())
        d = (REPO / "build" / "w35-source-only-smoke" / "smoke" /
             f"{stamp}-{secrets.token_hex(3)}")
        d.mkdir(parents=True)
        _STATE["run_dir"] = d
    return _STATE["run_dir"]


def stage_tree(dest: Path, source_root: Path = REPO) -> list[dict]:
    """Copy every manifest file from source_root into dest; return the
    recorded manifest entries (path, role, note, sha256, bytes)."""
    scaffolding = ["build", "docs/fleet", "docs/reversing", "platform/host",
                   "tools/recomp",
                   "tests/astra_wave26", "tests/astra_wave29",
                   "tests/astra_wave33"]
    for sub in scaffolding:
        (dest / sub).mkdir(parents=True, exist_ok=True)
    records = []
    for rel, role, note in MANIFEST:
        src = source_root / rel
        if not src.is_file():
            raise MissingDependency(f"{rel} — {role}: {note}")
        data = src.read_bytes()
        (dest / rel).write_bytes(data)
        records.append({
            "path": rel,
            "role": role,
            "note": note,
            "sha256": hashlib.sha256(data).hexdigest(),
            "bytes": len(data),
        })
    payload = {
        "schema": MANIFEST_SCHEMA,
        "generated_utc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
        "source": "current worktree (dirty) — explicit staged-bytes claim, "
                  "NOT a HEAD clean-checkout claim",
        "files": records,
    }
    (dest / "staged-manifest.json").write_text(
        json.dumps(payload, indent=2) + "\n")
    return records


def staged_tree() -> Path:
    if "tree_error" in _STATE:
        raise _STATE["tree_error"]
    if "tree" not in _STATE:
        dest = run_dir() / "tree"
        try:
            _STATE["records"] = stage_tree(dest)
        except MissingDependency as exc:
            _STATE["tree_error"] = exc
            raise
        _STATE["tree"] = dest
    return _STATE["tree"]


def require_tree(test: unittest.TestCase) -> Path:
    try:
        return staged_tree()
    except MissingDependency as exc:
        test.skipTest(f"MISSING_DEPENDENCY (not a smoke failure): {exc}")


def run_tool(tree: Path, args: list[str],
             timeout: int = 300) -> subprocess.CompletedProcess:
    """Run a python tool with cwd=tree; never through a shell."""
    cmd = []
    if shutil.which("nice"):
        cmd += ["nice", "-n", "10"]
    cmd += [sys.executable, "-B", *args]
    env = dict(os.environ, PYTHONDONTWRITEBYTECODE="1")
    return subprocess.run(cmd, cwd=str(tree), env=env, text=True,
                          capture_output=True, timeout=timeout)


def tail(text: str, lines: int = 30) -> str:
    kept = text.strip().splitlines()[-lines:]
    return "\n".join(kept)


def snapshot(root: Path) -> dict:
    return {
        str(p.relative_to(root)): p.read_bytes()
        for p in sorted(root.rglob("*")) if p.is_file()
    }


class ManifestTest(unittest.TestCase):
    """The exact dependency manifest, staged from the current worktree."""

    def test_manifest_stages_exactly_and_records_sha256(self):
        tree = require_tree(self)
        payload = json.loads((tree / "staged-manifest.json").read_text())
        self.assertEqual(payload["schema"], MANIFEST_SCHEMA)
        self.assertIn("NOT a HEAD clean-checkout claim", payload["source"])
        self.assertEqual(len(payload["files"]), len(MANIFEST))
        for entry in payload["files"]:
            self.assertIn(entry["role"], ("package", "dependency"))
            staged = tree / entry["path"]
            self.assertTrue(staged.is_file(), entry["path"])
            # Hard: the staged tree contains exactly the recorded bytes.
            self.assertEqual(
                hashlib.sha256(staged.read_bytes()).hexdigest(),
                entry["sha256"], entry["path"])
            # Live-worktree cross-check: other owners edit this shared tree
            # concurrently, so a mismatch is a NAMED STAGE_DRIFT skip (the
            # manifest stays the record of the bytes this run staged), never
            # a silent pass or a mystery failure.
            live = REPO / entry["path"]
            live_sha = hashlib.sha256(live.read_bytes()).hexdigest()
            if live_sha != entry["sha256"]:
                self.skipTest(
                    f"STAGE_DRIFT (not a smoke failure): {entry['path']} "
                    f"changed in the worktree during the run "
                    f"(staged {entry['sha256'][:12]}…, live {live_sha[:12]}…); "
                    f"re-run to re-pin")

    def test_missing_dependency_is_named_not_silent(self):
        # A staging source with only the first manifest file must produce a
        # named MISSING_DEPENDENCY for the second, never a partial tree.
        scratch = tempfile.mkdtemp(dir=run_dir())
        sparse = Path(scratch) / "src"
        (sparse / "tools" / "recomp").mkdir(parents=True)
        first = MANIFEST[0][0]
        (sparse / first).write_text("# stub\n")
        with self.assertRaises(MissingDependency) as ctx:
            stage_tree(Path(scratch) / "tree", source_root=sparse)
        self.assertIn(MANIFEST[1][0], str(ctx.exception))
        self.assertFalse((Path(scratch) / "tree" / MANIFEST[1][0]).exists())


class GameplayGeneratorTest(unittest.TestCase):
    """Item 1: gameplay input generator, source-only, priv-free."""

    def test_list_names_exactly_five_plans(self):
        tree = require_tree(self)
        proc = run_tool(tree, [str(tree / "tools/recomp/make_gameplay_input_plan.py"),
                               "--list"])
        self.assertEqual(proc.returncode, 0, tail(proc.stderr))
        names = set(proc.stdout.split())
        self.assertEqual(names, set(GAMEPLAY_PLANS))

    def test_regeneration_is_deterministic_and_stays_private(self):
        tree = require_tree(self)
        tool = str(tree / "tools/recomp/make_gameplay_input_plan.py")
        out_a = tree / "build" / "plans-a"
        out_b = tree / "build" / "plans-b"
        for prefix, out in (("none", out_a), ("none", out_b),
                            ("reload", out_a), ("reload", out_b)):
            proc = run_tool(tree, [tool, "--prefix", prefix,
                                   "--out", str(out / f"plans-{prefix}")])
            self.assertEqual(proc.returncode, 0, tail(proc.stderr))
        for prefix in ("none", "reload"):
            names_a = sorted(p.name for p in (out_a / f"plans-{prefix}").iterdir())
            names_b = sorted(p.name for p in (out_b / f"plans-{prefix}").iterdir())
            self.assertEqual(names_a, names_b)
            self.assertEqual(len(names_a), 2 * len(GAMEPLAY_PLANS),
                             f"{prefix}: 5 scripts + 5 metadata sidecars")
            for name in names_a:
                self.assertEqual(
                    (out_a / f"plans-{prefix}" / name).read_bytes(),
                    (out_b / f"plans-{prefix}" / name).read_bytes(),
                    f"{prefix}/{name}: regeneration not byte-identical")
        # Metadata sha256 binds the emitted script bytes.
        for prefix in ("none", "reload"):
            for meta in sorted((out_a / f"plans-{prefix}").glob("*.meta.json")):
                payload = json.loads(meta.read_text())
                script = meta.with_name(
                    meta.name.removesuffix(".meta.json") + ".txt")
                self.assertEqual(
                    hashlib.sha256(script.read_bytes()).hexdigest(),
                    payload["sha256"], meta.name)
        # The staged tree never needed a priv/ directory.
        self.assertFalse((tree / "priv").exists())

    def test_owner_suite_green_in_staged_tree(self):
        tree = require_tree(self)
        proc = run_tool(tree, [str(tree / "tests/astra_wave29/"
                                    "test_gameplay_input_plan.py")])
        self.assertEqual(
            proc.returncode, 0,
            f"owner suite failed in staged tree (dependency "
            f"platform/host/boot_probe.c is staged; see manifest note)\n"
            f"{tail(proc.stdout)}\n{tail(proc.stderr)}")
        self.assertIn("OK", proc.stderr)


class OwnershipIndexTest(unittest.TestCase):
    """Item 2: ownership index — read-only, priv-free, --stdout only."""

    def authored_manifest(self, tree: Path) -> Path:
        printed = run_tool(tree, [str(tree / "tools/fleet_owner_index.py"),
                                  "--print-manifest"])
        self.assertEqual(printed.returncode, 0, tail(printed.stderr))
        embedded = json.loads(printed.stdout)
        owners = [
            {"agent": "smoke-owner-a", "wave": 35, "role": "synthetic a",
             "owned": ["platform/host/core.c"],
             "task": "node:delegated-task:synthetic", "supersedes": [],
             "source": "docs/FLEET_SYNTHETIC.md"},
            {"agent": "smoke-owner-b", "wave": 35, "role": "synthetic b",
             "owned": ["build/run.log"],
             "task": "node:delegated-task:synthetic", "supersedes": [],
             "source": "docs/FLEET_SYNTHETIC.md"},
        ]
        path = run_dir() / "authored-manifest.json"
        path.write_text(json.dumps({"schema": embedded["schema"],
                                    "note": "synthetic smoke manifest",
                                    "owners": owners}, indent=2) + "\n")
        return path

    def test_stdout_is_read_only_over_staged_tree(self):
        tree = require_tree(self)
        manifest = self.authored_manifest(tree)
        before = snapshot(tree)
        proc = run_tool(tree, [str(tree / "tools/fleet_owner_index.py"),
                               "--stdout", "--manifest", str(manifest),
                               "--repo-root", str(tree)])
        self.assertEqual(proc.returncode, 0, tail(proc.stderr))
        self.assertEqual(snapshot(tree), before, "tool wrote something")
        payload = json.loads(proc.stdout)
        self.assertTrue(payload["ok"])
        self.assertEqual(payload["conflicts"], [])
        self.assertEqual(payload["summary"]["owners"], 2)
        # Neither owned path exists in the minimal staged tree: absence is
        # informational, never a conflict — and no priv/ was needed.
        for entry in payload["owners"]:
            for owned in entry["owned"]:
                self.assertFalse(owned["present"])
        self.assertFalse((tree / "priv").exists())

    def test_embedded_roster_never_lists_priv_paths(self):
        tree = require_tree(self)
        printed = run_tool(tree, [str(tree / "tools/fleet_owner_index.py"),
                                  "--print-manifest"])
        self.assertEqual(printed.returncode, 0, tail(printed.stderr))
        embedded = json.loads(printed.stdout)
        self.assertGreaterEqual(len(embedded["owners"]), 1)
        for owner in embedded["owners"]:
            for rel in owner["owned"]:
                self.assertFalse(rel.startswith("priv/"),
                                 f"{owner['agent']} lists {rel}")
                self.assertFalse("game/" in Path(rel).parts and
                                 rel.startswith("priv"),
                                 rel)


class FixtureRunnerPlanningTest(unittest.TestCase):
    """Item 3: save fixture runner planning (no C compile in this smoke)."""

    def test_list_allowlist_in_staged_tree(self):
        tree = require_tree(self)
        proc = run_tool(tree, [str(tree / "tools/run_fleet_fixture.py"),
                               "--list"])
        self.assertEqual(proc.returncode, 0, tail(proc.stderr))
        names = {line.split()[0] for line in proc.stdout.splitlines()
                 if line.strip()}
        self.assertEqual(names, set(FIXTURE_NAMES))
        self.assertIn("EXPECTED-FAIL", proc.stdout,
                      "the opt-in control must stay labelled")

    def test_owner_self_test_green_in_staged_tree(self):
        tree = require_tree(self)
        proc = run_tool(tree, [str(tree / "tests/astra_wave26/"
                                    "test_run_fleet_fixture.py")])
        self.assertEqual(
            proc.returncode, 0,
            f"runner self-test failed in staged tree\n"
            f"{tail(proc.stdout)}\n{tail(proc.stderr)}")
        self.assertIn("OK", proc.stderr)
        if "skipped" in proc.stderr:
            # No C compiler on PATH: real-compile classes skip. That is
            # dependency absence (the runner's own DEPENDENCY_MISSING
            # semantics), never a smoke failure.
            self.assertIn("skipped", proc.stderr)


class NoPrivateScanTest(unittest.TestCase):
    """The staged tree is small and carries no private game evidence."""

    def test_staged_tree_is_small_and_priv_free(self):
        tree = require_tree(self)
        self.assertFalse((tree / "priv").exists())
        self.assertFalse((tree / "build" / "game").exists())
        total = sum(p.stat().st_size for p in tree.rglob("*") if p.is_file())
        # Ten text sources + manifest: well under 2 MiB. This pins the
        # "no all-tree copy" bound of the smoke.
        self.assertLess(total, 2 * 1024 * 1024,
                        f"staged tree grew to {total} bytes")


if __name__ == "__main__":
    print(f"run dir: {run_dir()}")
    unittest.main(verbosity=2)
