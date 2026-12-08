#!/usr/bin/env python3
"""Self-test for tools/check_apple_game_identity.py — synthetic fixtures only.

Builds throwaway synthetic PE images, identity manifests and identity
headers in per-run temp directories and checks the full CLI contract of the
build-time validator: exact-match acceptance, missing identity (exit 2),
mismatched identity — hash, size, image_base, machine, non-PE facts
(exit 3), stale identity — header/manifest disagreement and its precedence
over mismatch (exit 4), operational errors — absent/invalid/duplicate-key
manifests and ambiguous headers (exit 1), the no-filename-inference rule
(bytes decide, names never do), --json metadata-only output, and that the
tool never writes anything.

No real game image, no priv/ access, no network, no writes outside tmpdir.

Run: python3 tests/test_apple_game_identity.py
"""

from __future__ import annotations

import hashlib
import json
import os
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

TOOL = Path(__file__).resolve().parent.parent / "tools" / "check_apple_game_identity.py"

EXIT_OK = 0
EXIT_OPERATIONAL = 1
EXIT_MISSING = 2
EXIT_MISMATCHED = 3
EXIT_STALE = 4


def synthetic_pe(payload: bytes, machine: int = 0x14C,
                 image_base: int = 0x400000) -> bytes:
    """Minimal authored PE32: DOS header, NT headers, arbitrary payload.

    Same fixed-offset shape as platform/apple/checks/assets_test.py's
    synthetic Game.exe fixture, with a payload that makes each image's
    bytes (and therefore hash/size) unique.
    """
    dos = bytearray(64)
    dos[:2] = b"MZ"
    struct.pack_into("<I", dos, 0x3C, 64)          # e_lfanew
    nt = bytearray(56)
    nt[:4] = b"PE\0\0"
    struct.pack_into("<H", nt, 4, machine)         # COFF Machine
    struct.pack_into("<H", nt, 24, 0x10B)          # OptionalHeader Magic PE32
    struct.pack_into("<I", nt, 52, image_base)     # OptionalHeader ImageBase
    return bytes(dos) + bytes(nt) + payload


def manifest_for(image: bytes, **extra) -> dict:
    recorded = {"schema_version": 1,
                "image": {"sha256": hashlib.sha256(image).hexdigest()}}
    recorded["image"].update(extra)
    return recorded


class IdentityTestCase(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory(prefix="apple-identity-test-")
        self.addCleanup(tmp.cleanup)
        self.dir = Path(tmp.name)
        self.runs = 0

    # -- fixture helpers ---------------------------------------------------
    def write_image(self, name: str, image: bytes) -> Path:
        path = self.dir / name
        path.write_bytes(image)
        return path

    def write_manifest(self, name: str, doc) -> Path:
        path = self.dir / name
        path.write_text(json.dumps(doc) if not isinstance(doc, str) else doc)
        return path

    def write_header(self, name: str, sha: str | None) -> Path:
        path = self.dir / name
        if sha is None:  # unconfigured game_identity.h.in template shape
            path.write_text('#define D2R_GAME_PE_SHA256 "@D2R_GAME_PE_SHA256@"\n')
        else:
            path.write_text(
                "#ifndef D2R_APPLE_GAME_IDENTITY_H\n"
                "#define D2R_APPLE_GAME_IDENTITY_H\n"
                "/* Hash metadata only; never an embedded PE or game asset. */\n"
                f'#define D2R_GAME_PE_SHA256 "{sha}"\n'
                "#endif\n")
        return path

    # -- CLI driver --------------------------------------------------------
    def run_tool(self, *args: str) -> subprocess.CompletedProcess:
        self.runs += 1
        return subprocess.run(
            [sys.executable, str(TOOL), *args],
            capture_output=True, text=True, timeout=60, cwd=self.dir)

    def expect(self, image: bytes, manifest, want: int,
               header: bytes | None = None, name: str = "image.bin") -> subprocess.CompletedProcess:
        exe = self.write_image(name, image)
        man = self.write_manifest("manifest.json", manifest)
        args = ["--executable", str(exe), "--manifest", str(man)]
        if header is not None:
            hdr = self.dir / "game_identity.h"
            hdr.write_bytes(header)
            args += ["--identity-header", str(hdr)]
        done = self.run_tool(*args)
        self.assertEqual(done.returncode, want,
                         f"exit {done.returncode} != {want}\n"
                         f"stdout: {done.stdout}\nstderr: {done.stderr}")
        return done


# -- acceptance -------------------------------------------------------------
class TestExactMatch(IdentityTestCase):
    def test_full_record_passes(self):
        image = synthetic_pe(b"authored-image-one")
        done = self.expect(image, manifest_for(
            image, size_bytes=len(image), image_base=0x400000, machine=0x14C,
            path="provenance-only/Game.exe"), EXIT_OK)
        self.assertIn("OK", done.stdout)

    def test_pass_with_matching_identity_header(self):
        image = synthetic_pe(b"authored-image-two")
        sha = hashlib.sha256(image).hexdigest()
        header = (b"#ifndef D2R_APPLE_GAME_IDENTITY_H\n"
                  b'#define D2R_GAME_PE_SHA256 "' + sha.encode() + b'"\n#endif\n')
        done = self.expect(image, manifest_for(image), EXIT_OK, header=header)
        self.assertIn("identity header matches", done.stdout)

    def test_hash_only_manifest_passes_non_pe_bytes(self):
        # Identity is content-addressed; header facts are optional. When the
        # manifest records no image_base/machine, byte identity alone decides.
        blob = b"not a PE at all, but exactly the recorded bytes"
        self.expect(blob, manifest_for(blob), EXIT_OK)

    def test_short_pe32plus_and_alt_base_parse(self):
        # PE32+ magic puts a uint64 ImageBase at a different offset; a real
        # x64-shaped image with recorded facts must still validate exactly.
        dos = bytearray(64); dos[:2] = b"MZ"; struct.pack_into("<I", dos, 0x3C, 64)
        nt = bytearray(56); nt[:4] = b"PE\0\0"
        struct.pack_into("<H", nt, 4, 0x8664)
        struct.pack_into("<H", nt, 24, 0x20B)
        struct.pack_into("<Q", nt, 48, 0x140000000)
        image = bytes(dos) + bytes(nt) + b"peplus-payload"
        self.expect(image, manifest_for(
            image, image_base=0x140000000, machine=0x8664), EXIT_OK)


# -- missing identity (exit 2) ------------------------------------------------
class TestMissing(IdentityTestCase):
    def test_missing_executable(self):
        image = synthetic_pe(b"authored-image")
        man = self.write_manifest("manifest.json", manifest_for(image))
        done = self.run_tool("--executable", str(self.dir / "absent.bin"),
                             "--manifest", str(man))
        self.assertEqual(done.returncode, EXIT_MISSING)
        self.assertIn("missing", done.stderr)

    def test_directory_and_fifo_executable_rejected(self):
        image = synthetic_pe(b"authored-image")
        man = self.write_manifest("manifest.json", manifest_for(image))
        subdir = self.dir / "adir"; subdir.mkdir()
        done = self.run_tool("--executable", str(subdir), "--manifest", str(man))
        self.assertEqual(done.returncode, EXIT_MISSING)
        fifo = self.dir / "apipe"
        os.mkfifo(fifo)
        done = self.run_tool("--executable", str(fifo), "--manifest", str(man))
        self.assertEqual(done.returncode, EXIT_MISSING)

    def test_missing_identity_header_file(self):
        image = synthetic_pe(b"authored-image")
        man = self.write_manifest("manifest.json", manifest_for(image))
        done = self.run_tool("--executable", self.write_image("i.bin", image),
                             "--manifest", str(man),
                             "--identity-header", str(self.dir / "absent.h"))
        self.assertEqual(done.returncode, EXIT_MISSING)
        self.assertIn("identity header", done.stderr)

    def test_header_without_define(self):
        image = synthetic_pe(b"authored-image")
        header = b"/* generated elsewhere; no define here */\n"
        done = self.expect(image, manifest_for(image), EXIT_MISSING, header=header)
        self.assertIn("no D2R_GAME_PE_SHA256 define", done.stderr)

    def test_unconfigured_template_header_rejected(self):
        image = synthetic_pe(b"authored-image")
        header = b'#define D2R_GAME_PE_SHA256 "@D2R_GAME_PE_SHA256@"\n'
        done = self.expect(image, manifest_for(image), EXIT_MISSING, header=header)
        self.assertIn("unconfigured template", done.stderr)

    def test_header_define_not_hex64(self):
        image = synthetic_pe(b"authored-image")
        header = b'#define D2R_GAME_PE_SHA256 "0680e266"\n'
        self.expect(image, manifest_for(image), EXIT_MISSING, header=header)


# -- mismatched identity (exit 3) ----------------------------------------------
class TestMismatched(IdentityTestCase):
    def test_hash_mismatch(self):
        good = synthetic_pe(b"authored-image-one")
        other = synthetic_pe(b"authored-image-two")
        done = self.expect(other, manifest_for(good), EXIT_MISMATCHED)
        self.assertIn("sha256 mismatch", done.stderr)

    def test_renamed_executable_still_rejected_by_bytes(self):
        # No filename inference: a file named Game.exe with the wrong bytes
        # must fail exactly like any other wrong-bytes file.
        good = synthetic_pe(b"authored-image-one")
        other = synthetic_pe(b"authored-image-two")
        done = self.expect(other, manifest_for(good), EXIT_MISMATCHED,
                           name="Game.exe")
        self.assertIn("sha256 mismatch", done.stderr)

    def test_size_mismatch(self):
        image = synthetic_pe(b"authored-image")
        done = self.expect(image, manifest_for(image, size_bytes=len(image) + 1),
                           EXIT_MISMATCHED)
        self.assertIn("size mismatch", done.stderr)

    def test_image_base_mismatch(self):
        image = synthetic_pe(b"authored-image", image_base=0x400000)
        done = self.expect(image, manifest_for(image, image_base=0x400001),
                           EXIT_MISMATCHED)
        self.assertIn("image_base mismatch", done.stderr)

    def test_machine_mismatch(self):
        image = synthetic_pe(b"authored-image", machine=0x14C)
        done = self.expect(image, manifest_for(image, machine=0x8664),
                           EXIT_MISMATCHED)
        self.assertIn("machine mismatch", done.stderr)

    def test_non_pe_bytes_with_recorded_facts(self):
        blob = b"plain bytes, no PE header, but recorded facts claim one"
        done = self.expect(blob, manifest_for(blob, image_base=0x400000,
                                              machine=0x14C), EXIT_MISMATCHED)
        self.assertIn("not a readable PE image", done.stderr)

    def test_truncated_pe_with_recorded_facts(self):
        blob = synthetic_pe(b"authored-image")[:32]  # cut inside the DOS header
        done = self.expect(blob, manifest_for(blob, image_base=0x400000,
                                              machine=0x14C), EXIT_MISMATCHED)
        self.assertIn("not a readable PE image", done.stderr)


# -- stale identity (exit 4) ----------------------------------------------------
class TestStale(IdentityTestCase):
    def test_header_older_than_manifest_is_stale(self):
        image = synthetic_pe(b"authored-image")
        other = synthetic_pe(b"different-authored-image")
        stale_sha = hashlib.sha256(other).hexdigest()
        header = (b'#define D2R_GAME_PE_SHA256 "' + stale_sha.encode() + b'"\n')
        done = self.expect(image, manifest_for(image), EXIT_STALE, header=header)
        self.assertIn("stale identity", done.stderr)

    def test_stale_outranks_mismatch_and_both_reported(self):
        image = synthetic_pe(b"authored-image")
        other = synthetic_pe(b"different-authored-image")
        header = (b'#define D2R_GAME_PE_SHA256 "'
                  + b"a" * 64 + b'"\n')
        done = self.expect(image, manifest_for(other), EXIT_STALE, header=header)
        self.assertIn("stale identity", done.stderr)
        self.assertIn("sha256 mismatch", done.stderr)


# -- operational errors (exit 1) -------------------------------------------------
class TestOperational(IdentityTestCase):
    def run_with_manifest_text(self, text: str) -> subprocess.CompletedProcess:
        image = synthetic_pe(b"authored-image")
        exe = self.write_image("i.bin", image)
        man = self.dir / "manifest.json"
        man.write_text(text)
        return self.run_tool("--executable", str(exe), "--manifest", str(man))

    def test_missing_manifest_file(self):
        image = synthetic_pe(b"authored-image")
        done = self.run_tool("--executable", self.write_image("i.bin", image),
                             "--manifest", str(self.dir / "absent.json"))
        self.assertEqual(done.returncode, EXIT_OPERATIONAL)
        self.assertIn("cannot read identity manifest", done.stderr)

    def test_manifest_not_json(self):
        done = self.run_with_manifest_text("{not json")
        self.assertEqual(done.returncode, EXIT_OPERATIONAL)

    def test_manifest_duplicate_key_rejected(self):
        done = self.run_with_manifest_text(
            '{"schema_version": 1, "schema_version": 1, "image": {}}')
        self.assertEqual(done.returncode, EXIT_OPERATIONAL)
        self.assertIn("duplicate JSON key", done.stderr)

    def test_manifest_unsupported_schema_version(self):
        doc = {"schema_version": 2, "image": {"sha256": "a" * 64}}
        done = self.run_with_manifest_text(json.dumps(doc))
        self.assertEqual(done.returncode, EXIT_OPERATIONAL)
        self.assertIn("schema_version", done.stderr)

    def test_manifest_missing_sha(self):
        doc = {"schema_version": 1, "image": {"size_bytes": 3}}
        done = self.run_with_manifest_text(json.dumps(doc))
        self.assertEqual(done.returncode, EXIT_OPERATIONAL)
        self.assertIn("sha256", done.stderr)

    def test_manifest_uppercase_or_short_sha_rejected(self):
        for sha in ("A" * 64, "a" * 63):
            doc = {"schema_version": 1, "image": {"sha256": sha}}
            done = self.run_with_manifest_text(json.dumps(doc))
            self.assertEqual(done.returncode, EXIT_OPERATIONAL)

    def test_manifest_non_integer_facts_rejected(self):
        doc = {"schema_version": 1, "image": {"sha256": "a" * 64,
                                              "image_base": "0x400000"}}
        done = self.run_with_manifest_text(json.dumps(doc))
        self.assertEqual(done.returncode, EXIT_OPERATIONAL)
        self.assertIn("integer", done.stderr)

    def test_ambiguous_header_defines(self):
        image = synthetic_pe(b"authored-image")
        sha = hashlib.sha256(image).hexdigest()
        header = (f'#define D2R_GAME_PE_SHA256 "{sha}"\n'
                  f'#define D2R_GAME_PE_SHA256 "{"b" * 64}"\n').encode()
        done = self.expect(image, manifest_for(image), EXIT_OPERATIONAL,
                           header=header)
        self.assertIn("ambiguous identity header", done.stderr)

    def test_usage_error_without_args(self):
        done = self.run_tool()
        self.assertEqual(done.returncode, EXIT_OPERATIONAL)


# -- output and purity -----------------------------------------------------------
class TestOutputAndPurity(IdentityTestCase):
    def test_json_output_is_metadata_only(self):
        image = synthetic_pe(b"authored-image", image_base=0x400000,
                             machine=0x14C)
        man = self.write_manifest("manifest.json", manifest_for(
            image, size_bytes=len(image), image_base=0x400000, machine=0x14C))
        exe = self.write_image("i.bin", image)
        done = self.run_tool("--executable", str(exe), "--manifest", str(man),
                             "--json")
        payload = json.loads(done.stdout)
        self.assertEqual(payload["status"], "ok")
        self.assertEqual(payload["executable"]["sha256"],
                         hashlib.sha256(image).hexdigest())
        self.assertEqual(payload["executable"]["size_bytes"], len(image))
        allowed = {"status", "findings", "manifest", "executable",
                   "identity_header"}
        self.assertLessEqual(set(payload), allowed)
        blob = done.stdout
        self.assertNotIn(b"authored-image".decode("utf-8", "replace"), blob,
                         "fixture payload bytes must never be printed")

    def test_tool_never_writes(self):
        image = synthetic_pe(b"authored-image")
        man = self.write_manifest("manifest.json", manifest_for(image))
        exe = self.write_image("i.bin", image)
        before = sorted((p, p.stat().st_mtime_ns, hashlib.sha256(p.read_bytes()).hexdigest())
                        for p in self.dir.rglob("*") if p.is_file())
        done = self.run_tool("--executable", str(exe), "--manifest", str(man))
        self.assertEqual(done.returncode, EXIT_OK)
        after = sorted((p, p.stat().st_mtime_ns, hashlib.sha256(p.read_bytes()).hexdigest())
                       for p in self.dir.rglob("*") if p.is_file())
        self.assertEqual(before, after, "validator must not create or alter files")


if __name__ == "__main__":
    unittest.main(verbosity=2)
