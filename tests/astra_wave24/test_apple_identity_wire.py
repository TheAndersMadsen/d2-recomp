#!/usr/bin/env python3
"""CMake wiring tests for the build-time Apple game identity recheck.

Verifies the platform/apple integration of tools/check_apple_game_identity.py
(w23-apple-identity's validator) as wired by w24-apple-identity-wire:

  * source mode (D2R_GAME_SOURCE_DIR): configure with an authored synthetic
    image + shards, build d2r-apple-identity-check and game114b -> the check
    passes and the configured manifest records the configure-time sha256/size.
  * post-configure mutation is rejected: appending one byte to the image after
    configure must fail the game114b build with the validator's sha256
    mismatch finding and must not compile any shard (build-time recheck, not
    a configure-time-only file(SHA256)).
  * missing input fails closed: deleting the image after configure must fail
    the build (validator exit 2, or the generator's missing-prerequisite
    error — fail closed either way).
  * stale generated header is rejected: replacing the generated
    game_identity.h with a different valid hash must fail with the validator's
    stale (exit 4) finding.
  * archive mode (D2R_GAME_ARCHIVE): same OK/mutated behaviour with an
    imported game114b static archive.
  * manifest JSON robustness: an image path containing JSON-special
    characters (quotes/spaces) is escaped into valid game_identity.json.
  * OFF configs unchanged: D2R_APPLE_GAME=OFF (default) configures as before,
    has no d2r-apple-identity-check target or identity artifacts, and the
    D2R_APPLE_BUILD_RESOURCES optional gates behave exactly as w22-apple-cmake
    left them (ON requires MPQ; default OFF registers nothing).

Everything is authored synthetic fixture bytes under a unique per-run
gitignored build/w24-apple-identity-wire/run-* directory; no priv/ access and
no real game data. One compiler at a time (D2R_IDENTITY_WIRE_CC, default gcc).
The cmake binary is D2R_IDENTITY_WIRE_CMAKE, else the repo's private tools
venv, else `cmake` from PATH. This suite only exercises Linux configuration
paths; it makes no Apple SDK, launch or runtime claim, and the
D2R_APPLE_GAME launch fatal gate stays closed.

Artifact retention: on a green run the per-run tree is removed. When any test
fails or errors, the tree is KEPT (logs, CMakeCache.txt, CMake configure
logs, generated manifest/header) and its path is printed, so a flaky
configure/build failure can be diagnosed afterwards instead of being
destroyed by cleanup. D2R_IDENTITY_WIRE_KEEP=1 keeps the tree even on
success. Failure messages also carry the tail of the captured tool output
inline, so the console alone already shows the failing layer.

Run: PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 tests/astra_wave24/test_apple_identity_wire.py
"""

from __future__ import annotations

import hashlib
import json
import os
import shutil
import subprocess
import sys
import time
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = next(
    (p for p in [HERE, *HERE.parents]
     if (p / "platform" / "apple" / "CMakeLists.txt").is_file()),
    None,
)
if ROOT is None:  # keep the failure local and obvious
    raise SystemExit(
        "test_apple_identity_wire: cannot locate the repo root above %s" % HERE)

APPLE = ROOT / "platform" / "apple"
CMAKE = Path(os.environ.get(
    "D2R_IDENTITY_WIRE_CMAKE",
    str(ROOT / "build/apple-shell/tools-venv/bin/cmake")))
if not CMAKE.is_file():
    CMAKE = Path("cmake")  # fall back to PATH
COMPILER = os.environ.get("D2R_IDENTITY_WIRE_CC", "gcc")
VALIDATOR = ROOT / "tools" / "check_apple_game_identity.py"

# Run tree retention is decided once the final test result is known; this
# module-level handle lets the __main__ hook below clean up or retain it.
RUN_TREE: Path | None = None


def _running_as_script() -> bool:
    """True when this module is the executed script (the retention hook)."""
    main_file = getattr(sys.modules.get("__main__"), "__file__", None)
    return bool(main_file) and Path(main_file).resolve() == Path(__file__).resolve()

# Authored synthetic image bytes: a minimal PE32-flavoured header (MZ
# signature, PE\0\0, i386 COFF, 0x10B optional magic, 0x400000 image base)
# followed by deterministic filler. No real game bytes are embedded or read;
# the validator is content-addressed, so only this file's own hash matters.
def synthetic_image(seed: int = 1, size: int = 0x400) -> bytes:
    dos = bytearray(0x40)
    dos[0:2] = b"MZ"
    dos[0x3C:0x40] = (0x40).to_bytes(4, "little")
    nt = bytearray(0x100)
    nt[0:4] = b"PE\0\0"
    nt[4:6] = (0x014C).to_bytes(2, "little")      # IMAGE_FILE_MACHINE_I386
    nt[24:26] = (0x010B).to_bytes(2, "little")    # PE32 optional magic
    nt[28:32] = (0x0100).to_bytes(4, "little")    # size of code
    nt[52:56] = (0x400000).to_bytes(4, "little")  # image base
    filler = bytes((seed * 0x9E + i) & 0xFF for i in range(size - len(dos) - len(nt)))
    return bytes(dos) + bytes(nt) + filler


def synthetic_shard(name: str) -> str:
    return (
        "/* Authored synthetic fixture for CMake wiring tests; no game bytes. */\n"
        "int d2r_wire_%s(int value) { return value + 1; }\n" % name
    )


class WireCase:
    """One configure+build lane in a unique private directory."""

    def __init__(self, tree: Path, name: str) -> None:
        self.dir = tree / ("b-" + name)
        self.logs = tree / "logs"
        self.name = name

    def configure(self, tree: Path, image: Path, extra=()):
        args = [str(CMAKE), "-S", str(APPLE), "-B", str(self.dir),
                "-G", "Unix Makefiles", "-DCMAKE_BUILD_TYPE=Debug",
                f"-DCMAKE_C_COMPILER={COMPILER}", *extra]
        if image is not None:
            args.append(f"-DD2R_GAME_IMAGE={image}")
        return self._run(tree, "configure-" + self.name, args)

    def build(self, tree: Path, *targets):
        args = [str(CMAKE), "--build", str(self.dir)]
        for target in targets:
            args += ["--target", target]
        args += ["--parallel", "1"]
        return self._run(tree, "build-" + self.name, args)

    def _run(self, tree: Path, label: str, args: list):
        self.logs.mkdir(parents=True, exist_ok=True)
        # Pin PWD to the cwd we pass: CMake resolves paths logically through
        # PWD, and an inherited alias path (symlink twin of the same tree)
        # would otherwise rewrite every configured path.
        env = dict(os.environ, PYTHONDONTWRITEBYTECODE="1", PWD=str(ROOT))
        proc = subprocess.run(args, capture_output=True, text=True,
                              timeout=600, env=env, cwd=str(ROOT))
        log = self.logs / (label + ".log")
        log.write_text(
            "$ %s\n\n--- stdout ---\n%s\n--- stderr ---\n%s\n"
            % (" ".join(args), proc.stdout, proc.stderr))
        return proc


class IdentityWireTest(unittest.TestCase):
    """Each test gets its own unique run tree under build/w24-apple-identity-wire/."""

    @classmethod
    def setUpClass(cls):
        stamp = time.strftime("%Y%m%d-%H%M%S")
        cls.tree = ROOT / "build" / "w24-apple-identity-wire" / (
            "run-%d-%s" % (os.getpid(), stamp))
        cls.tree.mkdir(parents=True, exist_ok=True)
        cls.fixture = cls.tree / "fixture"
        cls.image = cls.fixture / "Game.exe"
        cls.shards = cls.fixture / "shards"
        cls.archive = cls.fixture / "libgame114b.a"
        # Deterministic authored bytes; the tests that mutate the image append
        # to a saved copy so each test starts from the identical base image.
        cls.base_image = synthetic_image()
        cls.fixture.mkdir(parents=True, exist_ok=True)
        cls.shards.mkdir(parents=True, exist_ok=True)
        for shard in ("game_001", "game_thunks", "targets", "contracts"):
            (cls.shards / (shard + ".c")).write_text(synthetic_shard(shard))
        obj = cls.tree / "shard_001.o"
        subprocess.run([COMPILER, "-std=c11", "-c",
                        str(cls.shards / "game_001.c"), "-o", str(obj)],
                       check=True, capture_output=True)
        subprocess.run(["ar", "rcs", str(cls.archive), str(obj)],
                       check=True, capture_output=True)
        print("run tree: %s (compiler %s, cmake %s)"
              % (cls.tree, COMPILER, CMAKE))

    @classmethod
    def tearDownClass(cls):
        global RUN_TREE
        RUN_TREE = cls.tree
        if not _running_as_script() and not os.environ.get("D2R_IDENTITY_WIRE_KEEP"):
            # Loaded by another runner: no result-aware hook below exists, so
            # fall back to the old always-clean behaviour.
            shutil.rmtree(cls.tree, ignore_errors=True)

    # -- helpers ------------------------------------------------------------

    def fresh_image(self) -> Path:
        self.image.write_bytes(self.base_image)
        return self.image

    @staticmethod
    def output_tail(proc, limit: int = 1600) -> str:
        """The tail of a tool's combined output for inline diagnostics."""
        text = (proc.stdout or "") + "\n" + (proc.stderr or "")
        text = text.strip()
        if len(text) > limit:
            text = "...(truncated)...\n" + text[-limit:]
        return text

    def configure_source(self, name: str, image: Path | None = None) -> WireCase:
        case = WireCase(self.tree, name)
        proc = case.configure(self.tree, image or self.image,
                              ["-DD2R_APPLE_GAME=ON",
                               f"-DD2R_GAME_SOURCE_DIR={self.shards}"])
        self.assertEqual(
            proc.returncode, 0,
            "%s configure failed (exit %d); log %s/configure-%s.log; "
            "output tail:\n%s"
            % (name, proc.returncode, case.logs, name, self.output_tail(proc)))
        return case

    def configure_archive(self, name: str) -> WireCase:
        case = WireCase(self.tree, name)
        proc = case.configure(self.tree, self.image,
                              ["-DD2R_APPLE_GAME=ON",
                               f"-DD2R_GAME_ARCHIVE={self.archive}"])
        self.assertEqual(
            proc.returncode, 0,
            "%s configure failed (exit %d); log %s/configure-%s.log; "
            "output tail:\n%s"
            % (name, proc.returncode, case.logs, name, self.output_tail(proc)))
        return case

    @staticmethod
    def combined(proc) -> str:
        return proc.stdout + "\n" + proc.stderr

    def assert_manifest_matches(self, case: WireCase) -> dict:
        manifest = case.dir / "game_identity.json"
        self.assertTrue(manifest.is_file())
        doc = json.loads(manifest.read_text())
        self.assertEqual(doc["schema_version"], 1)
        # CMake canonicalises the image path (file(REAL_PATH) inside
        # d2r_private_path), so compare against the resolved real path.
        self.assertEqual(doc["image"]["path"], os.path.realpath(self.image))
        self.assertEqual(doc["image"]["sha256"],
                         hashlib.sha256(self.base_image).hexdigest())
        self.assertEqual(doc["image"]["size_bytes"], len(self.base_image))
        # The generated header must carry exactly the configure-time hash too.
        header = (case.dir / "game_identity.h").read_text()
        self.assertIn(doc["image"]["sha256"], header)
        return doc

    # -- source mode ---------------------------------------------------------

    def test_source_mode_ok_and_recheck_reruns(self):
        """Configured manifest/header match; the check re-runs on every build."""
        self.fresh_image()
        case = self.configure_source("src-ok")
        first = case.build(self.tree, "d2r-apple-identity-check")
        self.assertEqual(first.returncode, 0,
                         "identity check failed; see %s" % case.logs)
        self.assertIn("apple game identity: OK", self.combined(first))
        self.assert_manifest_matches(case)
        comment = "Verifying the game image matches its configure-time identity"
        self.assertIn(comment, self.combined(first))
        # A no-change incremental rebuild must still re-execute the check.
        second = case.build(self.tree, "d2r-apple-identity-check")
        self.assertEqual(second.returncode, 0)
        self.assertIn(comment, self.combined(second))
        self.assertIn("apple game identity: OK", self.combined(second))

    def test_source_mode_mutated_image_rejected_before_compile(self):
        """Post-configure image mutation fails game114b before any shard builds."""
        self.fresh_image()
        case = self.configure_source("src-mutated")
        self.assertEqual(case.build(self.tree, "d2r-apple-identity-check").returncode, 0)
        with self.image.open("ab") as f:  # one byte: same name, different bytes
            f.write(b"\x7f")
        proc = case.build(self.tree, "game114b")
        out = self.combined(proc)
        self.assertNotEqual(proc.returncode, 0,
                            "mutated image built game114b; see %s" % case.logs)
        self.assertIn("sha256 mismatch", out)
        self.assertIn("mismatched", out)
        # The gate runs before compilation: no shard was compiled.
        self.assertNotIn("Building C object", out)

    def test_source_mode_missing_image_fails_closed(self):
        """Deleting the image after configure must fail the build."""
        self.fresh_image()
        case = self.configure_source("src-missing")
        self.image.unlink()
        proc = case.build(self.tree, "d2r-apple-identity-check")
        out = self.combined(proc)
        self.assertNotEqual(proc.returncode, 0,
                            "missing image passed the gate; see %s" % case.logs)
        # Either the validator's exit-2 wording or the generator's
        # missing-prerequisite error: the gate is closed either way.
        self.assertTrue("missing or not a regular file" in out
                        or "No rule to make target" in out,
                        "unexpected failure mode; see %s" % case.logs)

    def test_stale_generated_header_rejected(self):
        """A generated header from a different image generation fails with exit 4."""
        self.fresh_image()
        case = self.configure_source("src-stale")
        header = case.dir / "game_identity.h"
        other = hashlib.sha256(synthetic_image(seed=99)).hexdigest()
        header.write_text(
            "#ifndef D2R_APPLE_GAME_IDENTITY_H\n"
            "#define D2R_APPLE_GAME_IDENTITY_H\n"
            '/* Hash metadata only; never an embedded PE or game asset. */\n'
            '#define D2R_GAME_PE_SHA256 "%s"\n'
            "#endif\n" % other)
        proc = case.build(self.tree, "d2r-apple-identity-check")
        out = self.combined(proc)
        self.assertNotEqual(proc.returncode, 0,
                            "stale header passed the gate; see %s" % case.logs)
        self.assertIn("stale identity: header define", out)

    # -- manifest JSON robustness ---------------------------------------------

    def test_manifest_json_escapes_quote_path_characters(self):
        """An image path with JSON-special characters yields a valid manifest.

        A quote is a valid POSIX filename character; configured verbatim it
        would terminate the JSON string in game_identity.json. CMake's typed
        FILEPATH cache handling also strips literal backslashes from -D
        values before this suite's arguments arrive (a TranslatedGame.cmake
        declaration layer outside these files) — such paths fail closed at
        the EXISTS check there, so the quote+space case below is the deepest
        special-character path that can reach the manifest standalone.
        """
        weird_dir = self.tree / 'we"ird dir'
        weird_dir.mkdir(parents=True, exist_ok=True)
        weird_image = weird_dir / "Game.exe"
        weird_image.write_bytes(self.base_image)
        case = self.configure_source("src-json-escape", image=weird_image)
        first = case.build(self.tree, "d2r-apple-identity-check")
        self.assertEqual(first.returncode, 0,
                         "identity check failed on special-character path; "
                         "see %s" % case.logs)
        self.assertIn("apple game identity: OK", self.combined(first))
        manifest = case.dir / "game_identity.json"
        self.assertTrue(manifest.is_file())
        doc = json.loads(manifest.read_text())  # invalid escapes would raise
        self.assertEqual(doc["schema_version"], 1)
        self.assertEqual(doc["image"]["path"], os.path.realpath(weird_image))
        self.assertEqual(doc["image"]["sha256"],
                         hashlib.sha256(self.base_image).hexdigest())
        self.assertEqual(doc["image"]["size_bytes"], len(self.base_image))

    # -- archive mode --------------------------------------------------------

    def test_archive_mode_ok_and_mutated_image_rejected(self):
        """Archive mode wires the same check on the imported game114b."""
        self.fresh_image()
        case = self.configure_archive("arc-ok")
        first = case.build(self.tree, "d2r-apple-identity-check")
        self.assertEqual(first.returncode, 0,
                         "archive-mode identity check failed; see %s" % case.logs)
        self.assertIn("apple game identity: OK", self.combined(first))
        self.assert_manifest_matches(case)
        # The archive lane also registers the recheck ahead of the linkage
        # consumer when checks are enabled (imported targets are never built,
        # so d2r-game-link-check carries the dependency in this mode).
        makefiles = case.dir / "Makefile"
        self.assertTrue(makefiles.is_file())
        self.assertIn("d2r-apple-identity-check", makefiles.read_text())
        with self.image.open("ab") as f:
            f.write(b"\x7f")
        proc = case.build(self.tree, "d2r-apple-identity-check")
        out = self.combined(proc)
        self.assertNotEqual(proc.returncode, 0,
                            "mutated image passed in archive mode; see %s" % case.logs)
        self.assertIn("sha256 mismatch", out)

    # -- unchanged OFF configs and optional resource gates --------------------

    def test_default_off_config_unchanged(self):
        """D2R_APPLE_GAME=OFF: no identity target, artifacts, or tests."""
        case = WireCase(self.tree, "off-default")
        proc = case.configure(self.tree, None)
        self.assertEqual(proc.returncode, 0,
                         "default OFF configure failed; see %s" % case.logs)
        build = case.build(self.tree, "d2r-apple-identity-check")
        self.assertNotEqual(build.returncode, 0,
                            "identity target must not exist when D2R_APPLE_GAME=OFF")
        makefile = (case.dir / "Makefile").read_text()
        self.assertNotIn("d2r-apple-identity-check", makefile)
        self.assertNotIn("check_apple_game_identity", makefile)
        self.assertFalse((case.dir / "game_identity.json").exists())
        self.assertFalse((case.dir / "game_identity.h").exists())
        ctest = (case.dir / "CTestTestfile.cmake").read_text()
        self.assertNotIn("apple-translated-linkage", ctest)
        self.assertNotIn("apple-resource-preparation", ctest)

    def test_optional_resource_gates_preserved(self):
        """D2R_APPLE_BUILD_RESOURCES behaves exactly as w22-apple-cmake left it."""
        # ON with the default MPQ=ON configures and registers the resource test.
        case = WireCase(self.tree, "res-on")
        proc = case.configure(self.tree, None, ["-DD2R_APPLE_BUILD_RESOURCES=ON"])
        self.assertEqual(proc.returncode, 0,
                         "resources ON configure failed; see %s" % case.logs)
        ctest = (case.dir / "CTestTestfile.cmake").read_text()
        self.assertIn("apple-resource-preparation", ctest)
        self.assertNotIn("d2r-apple-identity-check",
                         (case.dir / "Makefile").read_text())
        # ON with MPQ=OFF must still fail with w22's exact guard.
        invalid = WireCase(self.tree, "res-invalid")
        proc = invalid.configure(self.tree, None,
                                 ["-DD2R_APPLE_BUILD_RESOURCES=ON",
                                  "-DD2R_APPLE_BUILD_MPQ=OFF"])
        self.assertNotEqual(proc.returncode, 0,
                            "resources ON + MPQ OFF must fail configuration")
        out = self.combined(proc)
        self.assertIn("Resource preparation requires D2R_APPLE_BUILD_MPQ=ON", out)


if __name__ == "__main__":
    result = unittest.main(verbosity=2, exit=False).result
    if RUN_TREE is not None:
        if not result.wasSuccessful():
            print("\nrun tree retained for diagnosis (failed tests keep "
                  "logs/caches): %s" % RUN_TREE)
        elif os.environ.get("D2R_IDENTITY_WIRE_KEEP"):
            print("\nrun tree retained (D2R_IDENTITY_WIRE_KEEP=1): %s" % RUN_TREE)
        else:
            shutil.rmtree(RUN_TREE, ignore_errors=True)
    sys.exit(0 if result.wasSuccessful() else 1)
