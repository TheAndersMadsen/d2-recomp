#!/usr/bin/env python3
"""Synthetic production-build regressions; no game/export/Unicorn inputs needed.

Uses a one-function PE/P-code fixture and real host compilation for CLI and
cache checks. Proof subprocess doubles exercise fail-closed orchestration.
All generated fixtures and artifacts live in ignored build/.
"""
from __future__ import annotations

import contextlib
import copy
import io
import json
import os
import shlex
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

import build_game as build
from make_fib_pe import build_pe
from import_contracts import ContractError
from test_import_contracts import fixture_catalogue, fixture_row


class ContractEmissionTests(unittest.TestCase):
    """Authored malformed inputs must fail at the production emitter boundary."""

    def setUp(self):
        parent = build.ROOT / "build/w23-overlay-build/tests"
        parent.mkdir(parents=True, exist_ok=True)
        temp = tempfile.TemporaryDirectory(prefix="contracts-", dir=parent)
        self.addCleanup(temp.cleanup)
        self.path = Path(temp.name) / "catalogue.json"

    def emit(self, text):
        self.path.write_text(text, encoding="utf-8")
        with patch.object(build, "CONTRACTS", self.path):
            return build.emit_contracts()

    def test_malformed_catalogues_rejected(self):
        good = fixture_catalogue(fixture_row(widths=(4, 8)))
        cases = []
        duplicate = copy.deepcopy(good)
        duplicate["contracts"].append(copy.deepcopy(duplicate["contracts"][0]))
        cases.append((json.dumps(duplicate), "duplicate contract"))
        conflict = copy.deepcopy(duplicate)
        conflict["contracts"][1]["stack_bytes"] = 8
        cases.append((json.dumps(conflict), "conflicting contracts"))
        widths = copy.deepcopy(good)
        widths["contracts"][0]["stack_bytes"] = 8
        cases.append((json.dumps(widths), "stack_bytes/parameter widths mismatch"))
        schema = copy.deepcopy(good)
        schema["schema_version"] = 999
        cases.append((json.dumps(schema), "unsupported schema_version"))
        cases.append((json.dumps(good).replace('"schema_version": 1',
                      '"schema_version": 999, "schema_version": 1'), "duplicate JSON"))
        for text, reason in cases:
            with self.subTest(reason=reason), self.assertRaisesRegex(ContractError, reason):
                self.emit(text)

    def test_valid_named_ordinal_and_unknown_rows_preserve_order(self):
        unknown = fixture_row("Unresolved")
        unknown.update(status="unverified", calling_convention="unknown",
                       argument_count=None, stack_bytes=None, parameters=None)
        unknown["return"] = None
        unknown["evidence"] = []
        text = self.emit(json.dumps(fixture_catalogue(
            fixture_row(widths=(4, 8)), fixture_row(9, convention="cdecl"), unknown)))
        rows = [line.strip() for line in text.splitlines() if line.startswith("    {")]
        self.assertEqual(rows, [
            '{ "foo.dll", "Alpha", 0u, D2R_CONTRACT_STDCALL, 12 },',
            '{ "foo.dll", NULL, 9u, D2R_CONTRACT_CDECL, 4 },',
            '{ "foo.dll", "Unresolved", 0u, D2R_CONTRACT_UNKNOWN, -1 },'])
        self.assertIn("g_d2r_import_contract_count = 3u;", text)


class BuildGameTests(unittest.TestCase):
    def setUp(self):
        parent = build.ROOT / "build/w23-overlay-build/tests"
        parent.mkdir(parents=True, exist_ok=True)
        temp = tempfile.TemporaryDirectory(prefix="synthetic-", dir=parent)
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.cc = shutil.which("cc") or shutil.which("clang")
        self.assertIsNotNone(self.cc, "a C compiler is required for these tests")

    def write(self, path, text):
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text)
        return path

    def command(self, args):
        out, err = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            rc = build.main(args)
        return rc, out.getvalue(), err.getvalue()

    def fixture(self):
        image = self.root / "synthetic.exe"
        image.write_bytes(build_pe(b"\xb8\x07\0\0\0\xc3"))
        const = {"space": "const", "offset": 7, "size": 4}
        function = {"entry": 0x401000, "name": "synthetic", "ops": [
            {"pc": 0x401000, "next": 0x401005, "seq": 0, "op": "COPY",
             "inputs": [const], "out": [{"space": "register", "offset": 0, "size": 4}]},
            {"pc": 0x401005, "next": 0x401006, "seq": 0, "op": "RETURN",
             "inputs": [const], "out": None}]}
        pcode = self.write(self.root / "synthetic.jsonl", json.dumps(function) + "\n")
        meta = self.write(self.root / "synthetic_meta.json", '{"functions": []}')
        return pcode, meta, image

    def manifest_fixture(self):
        pcode, meta, image = self.fixture()
        function = json.loads(pcode.read_text())
        function["entry"] += 0x10
        function["name"] = "authored_recovered"
        for op in function["ops"]:
            op["pc"] += 0x10
            op["next"] += 0x10
        supplement = self.write(self.root / "recovered.jsonl", json.dumps(function))
        evidence = self.write(self.root / "review.json", '{"authored": true}')
        doc = {"schema_version": 1, "pcode_sha256": build.file_sha256(pcode),
               "meta_sha256": build.file_sha256(meta),
               "image": {"sha256": build.file_sha256(image),
                         "image_base": 0x400000, "machine": 0x14c},
               "supplements": [{"path": supplement.name,
                   "sha256": build.file_sha256(supplement), "entries": [0x401010],
                   "provenance": {"path": evidence.name,
                       "sha256": build.file_sha256(evidence),
                       "description": "Authored recovery fixture, no game bytes"}}]}
        manifest = self.write(self.root / "manifest.json", json.dumps(doc))
        return pcode, meta, image, supplement, manifest, doc

    def manifest_load(self, fixture):
        pcode, meta, image, _, manifest, doc = fixture
        manifest.write_text(json.dumps(doc))
        with contextlib.redirect_stdout(io.StringIO()):
            return build.load_manifest_inputs(manifest, pcode, meta, image,
                                              self.root / "manifest-output")

    def test_manifest_cli_preserves_recovered_dispatch_and_provenance(self):
        pcode, meta, image, _, manifest, _ = self.manifest_fixture()
        out = self.root / "manifest-cli"
        rc, stdout, err = self.command(["--pcode", str(pcode), "--meta", str(meta),
            "--image", str(image), "--supplement-manifest", str(manifest),
            "--out", str(out), "-j", "1"])
        self.assertEqual(rc, 0, stdout + err)
        targets = (out / "src/targets.c").read_text()
        self.assertIn("0x00401000u", targets)
        self.assertIn("0x00401010u", targets)
        report = json.loads((out / "build_report.json").read_text())
        self.assertEqual(report["functions"], 2)
        self.assertEqual(report["status"], "archived")
        self.assertEqual(report["warnings"], 0)
        self.assertTrue((out / build.LIBNAME).is_file())
        prov = report["provenance"]["supplement_manifest"]
        self.assertEqual(prov["manifest"]["sha256"], build.file_sha256(manifest))
        self.assertEqual(prov["unique_supplements"], 1)
        self.assertFalse(list(out.glob("manifest-*")))

    def test_manifest_deduplicates_identical_files_in_stable_first_seen_order(self):
        fixture = self.manifest_fixture()
        doc = fixture[-1]
        row = copy.deepcopy(doc["supplements"][0])
        alias = self.root / "alias.jsonl"
        alias.write_bytes(fixture[3].read_bytes())
        row["path"] = alias.name
        doc["supplements"].extend([row, copy.deepcopy(row)])
        (module, _, _, _), prov = self.manifest_load(fixture)
        self.assertEqual(sorted(module.functions), [0x401000, 0x401010])
        self.assertEqual(prov["unique_supplements"], 1)
        self.assertEqual([r["deduplicated"] for r in prov["supplements"]],
                         [False, True, True])

    def test_manifest_keeps_jump_tables_and_alternate_seeds(self):
        fixture = self.manifest_fixture()
        sup, doc = fixture[3], fixture[-1]
        sup.write_text(json.dumps({"jumptables": {"0x401000": [0x401010]},
                                  "alt_seeds": [0x401015]}) + "\n" + sup.read_text())
        doc["supplements"][0]["sha256"] = build.file_sha256(sup)
        (module, _, _, _), _ = self.manifest_load(fixture)
        self.assertEqual(module.jumptables[0x401000], [0x401010])
        self.assertIn(0x401015, module.alt_seeds)

    def test_manifest_rejects_hash_and_identity_drift(self):
        for field in ("image", "pcode_sha256", "meta_sha256", "supplement", "evidence",
                      "image_base", "machine", "entries", "schema_version"):
            with self.subTest(field=field):
                fixture = self.manifest_fixture()
                doc = fixture[-1]
                if field == "image":
                    doc["image"]["sha256"] = "0" * 64
                elif field in ("pcode_sha256", "meta_sha256"):
                    doc[field] = "0" * 64
                elif field == "supplement":
                    doc["supplements"][0]["sha256"] = "0" * 64
                elif field == "evidence":
                    doc["supplements"][0]["provenance"]["sha256"] = "0" * 64
                elif field in ("image_base", "machine"):
                    doc["image"][field] += 1
                elif field == "entries":
                    doc["supplements"][0]["entries"] = []
                else:
                    doc[field] = 2
                with self.assertRaises(ValueError):
                    self.manifest_load(fixture)

    def test_manifest_rejects_entry_instruction_and_internal_duplicates(self):
        for kind in ("entry", "instruction", "internal", "other_supplement"):
            with self.subTest(kind=kind):
                fixture = self.manifest_fixture()
                sup, doc = fixture[3], fixture[-1]
                function = json.loads(sup.read_text())
                if kind == "entry":
                    function["entry"] = 0x401000
                    doc["supplements"][0]["entries"] = [0x401000]
                elif kind == "instruction":
                    function["ops"][0]["pc"] = 0x401000
                elif kind == "other_supplement":
                    second = copy.deepcopy(doc["supplements"][0])
                    other = self.write(self.root / "other.jsonl", sup.read_text() + "\n")
                    second.update(path=other.name, sha256=build.file_sha256(other))
                    doc["supplements"].append(second)
                sup.write_text(json.dumps(function) + ("\n" + json.dumps(function)
                                                       if kind == "internal" else ""))
                doc["supplements"][0]["sha256"] = build.file_sha256(sup)
                with self.assertRaises(ValueError):
                    self.manifest_load(fixture)

    def test_manifest_consumes_frozen_bytes_after_source_changes(self):
        fixture = self.manifest_fixture()
        original = build.load_inputs
        def mutate_then_load(*args):
            fixture[3].write_text("changed after validated snapshot")
            return original(*args)
        with patch.object(build, "load_inputs", side_effect=mutate_then_load):
            (module, _, _, _), _ = self.manifest_load(fixture)
        self.assertIn(0x401010, module.functions)

    def test_manifest_missing_evidence_and_duplicate_keys_fail(self):
        fixture = self.manifest_fixture()
        (self.root / "review.json").unlink()
        with self.assertRaisesRegex(ValueError, "required input missing"):
            self.manifest_load(fixture)
        fixture = self.manifest_fixture()
        fixture[4].write_text('{"schema_version":1,"schema_version":1}')
        with self.assertRaisesRegex(ValueError, "duplicate JSON key"):
            build.load_manifest_inputs(fixture[4], *fixture[:3], self.root / "output")

    def test_legacy_gap_defaults_and_manifest_complete_list(self):
        pcode, meta, image, supplement, manifest, doc = self.manifest_fixture()
        doc["supplements"] = []
        manifest.write_text(json.dumps(doc))
        with patch.object(build, "CANON_PCODE", pcode), \
             patch.object(build, "CANON_META", meta), \
             patch.object(build, "CANON_GAPS", supplement):
            for index, (options, count) in enumerate([
                    ([], 2), (["--no-supplement"], 1),
                    (["--supplement", str(supplement)], 2),
                    (["--supplement-manifest", str(manifest)], 1)]):
                out = self.root / f"defaults-{index}"
                rc, stdout, err = self.command(["--image", str(image), "--out", str(out),
                                                "--lift-only", "-j", "1", *options])
                self.assertEqual(rc, 0, stdout + err)
                report = json.loads((out / "build_report.json").read_text())
                self.assertEqual(report["functions"], count)

    def test_manifest_conflicting_cli_options_rejected(self):
        for option in (["--no-supplement"], ["--supplement", "unused"], ["--proof-only"]):
            with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit) as exc:
                build.main(["--supplement-manifest", "unused", *option])
            self.assertEqual(exc.exception.code, 2)

    def test_cli_build_relative_paths_from_another_cwd_and_reuses_cache(self):
        pcode, meta, image = self.fixture()
        args = [sys.executable, str(build.HERE / "build_game.py"),
                "--pcode", pcode.name, "--meta", meta.name, "--image", image.name,
                "--out", "output", "-j", "1", "--per-tu", "1"]
        for attempt in range(2):
            result = subprocess.run(args, cwd=self.root, text=True, capture_output=True,
                                    env={**os.environ, "CC": self.cc}, timeout=60)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            report = json.loads((self.root / "output/build_report.json").read_text())
            self.assertEqual(report["status"], "archived")
            self.assertEqual(report["compiled"], 4 if attempt == 0 else 0)
            self.assertTrue((self.root / "output" / build.LIBNAME).is_file())
            self.assertIn("-dumpmachine", report["provenance"]["compiler"]["probes"])
            self.assertEqual(report["library"]["sha256"],
                             build.file_sha256(self.root / "output" / build.LIBNAME))

    def test_guest_hook_wraps_the_public_symbol_and_runs_under_the_host(self):
        pcode, meta, image = self.fixture()
        out = self.root / "hooked"
        base = ["--pcode", str(pcode), "--meta", str(meta), "--image", str(image),
                "--out", str(out), "-j", "1", "--per-tu", "1"]
        with patch.dict(os.environ, {"CC": self.cc}):
            rc, stdout, stderr = self.command([*base, "--guest-hook", "0x401000"])
        self.assertEqual(rc, 0, stdout + stderr)
        shard = (out / "src/game_000.c").read_text()
        self.assertIn("void f_00401000__lifted(d2r_cpu *c) {", shard)
        self.assertNotIn("void f_00401000(d2r_cpu *c) {", shard)
        self.assertIn("void f_00401000__lifted(d2r_cpu *c);",
                      (out / "src" / build.PROTO_HEADER).read_text())
        wrapper = (out / "src" / build.GUEST_HOOK_SOURCE).read_text()
        self.assertTrue(wrapper.startswith(build.GUEST_HOOK_MARK))
        self.assertIn("if (d2r_guest_hook_run(0x00401000u, c)) return;", wrapper)
        report = json.loads((out / "build_report.json").read_text())
        self.assertEqual(report["provenance"]["guest_hooks"], ["0x00401000"])
        self.assertEqual(report["compiled"], 5)

        # The archive, the runtime and a host that answers the call.
        driver = self.write(self.root / "hook_driver.c", """
#include "game_protos.h"
#include <stdio.h>
static int answer;
static int hook(d2r_cpu *c, void *user) {
    ++*(int *)user;
    if (!answer) return 0;
    d2r_reg_put(c, 0x0u, 4u, 42u);
    return 1;
}
static unsigned call(d2r_cpu *c) {
    d2r_reg_put(c, 0x0u, 4u, 0u);
    f_00401000(c);
    return (unsigned)d2r_reg_get(c, 0x0u, 4u);
}
int main(void) {
    static d2r_cpu cpu;
    int seen = 0;
    unsigned plain = call(&cpu);
    if (d2r_guest_hook_set(0x00401000u, hook, &seen)) return 2;
    unsigned declined = call(&cpu);
    answer = 1;
    unsigned answered = call(&cpu);
    printf("%u %u %u %d %llu\\n", plain, declined, answered, seen,
           (unsigned long long)d2r_guest_hook_calls(0x00401000u));
    return 0;
}
""")
        exe = self.root / "hook_driver"
        subprocess.run([self.cc, "-std=c11", "-O1", "-I", str(build.ROOT / "runtime/include"),
                        "-I", str(out / "src"), str(driver), str(out / build.LIBNAME),
                        str(build.ROOT / "runtime/src/cpu.c"),
                        str(build.ROOT / "runtime/src/address_space.c"), "-lm",
                        "-o", str(exe)], check=True, capture_output=True, text=True, timeout=60)
        result = subprocess.run([str(exe)], capture_output=True, text=True, timeout=30)
        self.assertEqual((result.returncode, result.stdout), (0, "7 7 42 2 3\n"), result.stderr)

        # A later build without the hook takes the wrapper away again.
        with patch.dict(os.environ, {"CC": self.cc}):
            rc, stdout, stderr = self.command(base)
        self.assertEqual(rc, 0, stdout + stderr)
        self.assertFalse((out / "src" / build.GUEST_HOOK_SOURCE).exists())
        self.assertIn("void f_00401000(d2r_cpu *c) {", (out / "src/game_000.c").read_text())
        self.assertNotIn("__lifted", (out / "src" / build.PROTO_HEADER).read_text())
        self.assertNotIn("guest_hooks",
                         json.loads((out / "build_report.json").read_text())["provenance"])

    def test_guest_hook_rejects_what_it_cannot_wrap(self):
        pcode, meta, image = self.fixture()
        base = ["--pcode", str(pcode), "--meta", str(meta), "--image", str(image),
                "-j", "1", "--lift-only"]
        rc, _, stderr = self.command([*base, "--out", str(self.root / "missing"),
                                      "--guest-hook", "401004"])
        self.assertEqual(rc, 1)
        self.assertIn("0x00401004 is not a plain lifted function entry", stderr)
        for option in (["--cooperative-certificates"], ["--proof-only"]):
            with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit) as exc:
                build.main([*base, "--out", str(self.root / "conflict"),
                            "--guest-hook", "401000", *option])
            self.assertEqual(exc.exception.code, 2)
        with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit) as exc:
            build.main([*base, "--out", str(self.root / "bad"), "--guest-hook", "entry"])
        self.assertEqual(exc.exception.code, 2)
        # An authored file under the generated name is never deleted.
        authored = self.write(self.root / "authored/src" / build.GUEST_HOOK_SOURCE,
                              "/* authored */\n")
        rc, _, stderr = self.command([*base, "--out", str(self.root / "authored")])
        self.assertEqual(rc, 1)
        self.assertIn("is not a generated hook source", stderr)
        self.assertEqual(authored.read_text(), "/* authored */\n")

    def test_default_input_pairing_follows_canonical_and_fallback_symlinks(self):
        pcode, meta, image = self.fixture()
        linked_pcode = self.root / "canonical_pcode.jsonl"
        linked_meta = self.root / "canonical_meta.json"
        linked_pcode.symlink_to(pcode)
        linked_meta.symlink_to(meta)
        for canonical in (True, False):
            with self.subTest(canonical=canonical), \
                 patch.object(build, "CANON_PCODE", linked_pcode if canonical
                              else self.root / "missing_canonical.jsonl"), \
                 patch.object(build, "CANON_META", linked_meta), \
                 patch.object(build, "CANON_GAPS", self.root / "missing-gaps.jsonl"), \
                 patch.object(build, "SEEDED_PCODE", linked_pcode), \
                 patch.object(build, "SEEDED_META", linked_meta):
                rc, _, err = self.command(["--image", str(image), "--out",
                                          str(self.root / f"paired-{canonical}"),
                                          "--lift-only", "-j", "1"])
                self.assertEqual(rc, 0, err)

    def test_outputs_reject_traversal_priv_and_external_paths(self):
        for out in (build.ROOT / "tools", build.ROOT / "priv/test-build-game",
                    build.ROOT / "build/../tools", Path("/tmp/build-game-output")):
            with self.subTest(out=out):
                rc, _, err = self.command(["--proof-only", "--out", str(out)])
                self.assertEqual(rc, 1)
                self.assertIn("ignored build/", err)
        self.assertEqual(build.private_destination(self.root / "safe"), self.root / "safe")

    def test_symlinked_output_directory_and_source_directory_cannot_escape(self):
        outside = self.root / "outside"
        outside.mkdir()
        # Model an external location without creating files outside build/.
        with patch.object(build, "ROOT", self.root):
            permitted = self.root / "build"
            permitted.mkdir()
            link = permitted / "redirect"
            link.symlink_to(outside, target_is_directory=True)
            rc, _, err = self.command(["--proof-only", "--out", str(link)])
            self.assertEqual(rc, 1)
            self.assertIn("ignored build/", err)
            out = permitted / "output"
            out.mkdir()
            (out / "src").symlink_to(outside, target_is_directory=True)
            rc, _, _ = self.command(["--proof-only", "--out", str(out)])
            self.assertEqual(rc, 1)
        self.assertEqual(list(outside.iterdir()), [])

    def test_individual_output_symlinks_fail_before_writing(self):
        sentinel = self.write(self.root / "sentinel", "unchanged")
        with patch.object(build, "ROOT", self.root):
            out = self.root / "build/output"
            out.mkdir(parents=True)
            for name, action in (
                    ("generated.c", lambda: build.write_if_changed(out / "generated.c", "derived")),
                    (build.LIBNAME, lambda: build.archive([], out / build.LIBNAME)),
                    ("libgame114b.a.tmp", lambda: build.archive([], out / build.LIBNAME)),
                    ("m1_proof", lambda: build.run_proof(self.cc, out, out / build.LIBNAME,
                                                       self.root / "image")),
                    ("proof_report.json", lambda: build.run_proof(self.cc, out,
                                               out / build.LIBNAME, self.root / "image"))):
                with self.subTest(name=name):
                    link = out / name
                    link.symlink_to(sentinel)
                    with self.assertRaisesRegex(ValueError, "ignored build/"):
                        action()
                    link.unlink()
                    self.assertEqual(sentinel.read_text(), "unchanged")

    # ---- a second translated image (--image-name, ARCHITECTURE.md ADR-004) ----

    LEGACY_SYMBOLS = {"g_d2r_targets", "g_d2r_target_count",
                      "g_d2r_import_contracts", "g_d2r_import_contract_count"}

    def defined_symbols(self, lib):
        out = subprocess.check_output(["nm", "--defined-only", str(lib)], text=True)
        return {parts[-1] for line in out.splitlines()
                if len(parts := line.split()) == 3}

    def rebased_fixture(self):
        """The one-function fixture as a second image: base 0x10000000,
        function at 0x10001000 (same RVA)."""
        _pcode, _meta, image = self.fixture()
        function = json.loads(_pcode.read_text())
        function["entry"] += 0x0FC00000
        for op in function["ops"]:
            op["pc"] += 0x0FC00000
            op["next"] += 0x0FC00000
        pcode = self.write(self.root / "second.jsonl", json.dumps(function) + "\n")
        meta = self.write(self.root / "second_meta.json", '{"functions": []}')
        data = bytearray(image.read_bytes())
        pe_off = struct.unpack_from("<I", data, 0x3C)[0]
        struct.pack_into("<I", data, pe_off + 24 + 28, 0x10000000)   # ImageBase
        image2 = self.root / "second.exe"
        image2.write_bytes(bytes(data))
        return pcode, meta, image2

    def build_fixture(self, out, *extra):
        """Build the default fixture into `out` with `extra` options."""
        pcode, meta, image = self.fixture()
        with patch.dict(os.environ, {"CC": self.cc}):
            rc, stdout, stderr = self.command([
                "--pcode", str(pcode), "--meta", str(meta), "--image", str(image),
                "--out", str(out), "-j", "1", "--per-tu", "1", *extra])
        self.assertEqual(rc, 0, stdout + stderr)
        return json.loads((out / "build_report.json").read_text())

    def test_image_symbols_default_is_the_historical_set(self):
        names = build.pl.image_symbols()
        self.assertEqual(names._asdict(), {
            "name": "game", "targets": "g_d2r_targets",
            "target_count": "g_d2r_target_count",
            "contracts": "g_d2r_import_contracts",
            "contract_count": "g_d2r_import_contract_count",
            "certificates": "g_d2r_game_certificates",
            "certificate_count": "g_d2r_game_certificate_count",
            "validate_certificates": "d2r_game_validate_certificates",
            "create_guest_session": "d2r_game_create_guest_session",
            "proto_header": "game_protos.h", "proto_guard": "D2R_GAME_PROTOS_H"})
        self.assertEqual(build.PROTO_HEADER, names.proto_header)
        # the Makefile's emitter call (no argument) is the game's table, and
        # an explicit "game" changes nothing
        self.assertEqual(build.emit_contracts(),
                         build.emit_contracts(build.DEFAULT_SYMBOLS))
        self.assertEqual(build.emit_contracts(), build.emit_contracts(
            build.pl.image_symbols("game")))
        self.assertEqual(build.pl.image_symbols("checkrev").targets,
                         "g_d2r_checkrev_targets")
        for bad in ("Game", "", "1x", "a-b", "a.b", "a b", "x" * 33, "game.exe"):
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                build.pl.image_symbols(bad)

    def test_image_name_namespaces_every_link_symbol_and_co_links(self):
        names = build.pl.image_symbols("checkrev")
        game, explicit, second = (self.root / n for n in ("game", "explicit", "second"))
        self.build_fixture(game)
        self.build_fixture(explicit, "--image-name", "game")
        pcode, meta, image = self.rebased_fixture()
        with patch.dict(os.environ, {"CC": self.cc}):
            rc, stdout, stderr = self.command([
                "--pcode", str(pcode), "--meta", str(meta), "--image", str(image),
                "--out", str(second), "-j", "1", "--per-tu", "1",
                "--image-name", "checkrev", "--libname", "libcheckrev.a"])
        self.assertEqual(rc, 0, stdout + stderr)

        # the explicit default is the implicit default, file for file
        self.assertEqual(sorted(p.name for p in (game / "src").iterdir()),
                         sorted(p.name for p in (explicit / "src").iterdir()))
        for name in sorted(p.name for p in (game / "src").iterdir()):
            self.assertEqual((game / "src" / name).read_text(),
                             (explicit / "src" / name).read_text(), name)
        self.assertNotIn("image", json.loads((game / "build_report.json").read_text())
                         ["provenance"])

        # the second image: its own header, sources and link names
        src = second / "src"
        self.assertEqual(sorted(p.name for p in src.iterdir()), [
            "checkrev_000.c", "checkrev_contracts.c", "checkrev_protos.h",
            "checkrev_targets.c", "checkrev_thunks.c"])
        self.assertIn(f"#ifndef {names.proto_guard}",
                      (src / names.proto_header).read_text())
        targets = (src / "checkrev_targets.c").read_text()
        self.assertIn(f"const d2r_target {names.targets}[] = {{\n"
                      "    { 0x10001000u, f_10001000 },\n};", targets)
        self.assertIn(f"const uint32_t {names.target_count} = 1u;", targets)
        self.assertIn(f"const d2r_import_contract {names.contracts}[] = {{",
                      (src / "checkrev_contracts.c").read_text())
        report = json.loads((second / "build_report.json").read_text())
        self.assertEqual(report["provenance"]["image"]["symbols"]["targets"],
                         "g_d2r_checkrev_targets")
        self.assertEqual(report["provenance"]["image"]["proto_header"],
                         "checkrev_protos.h")

        # the archives: the game keeps its names, the second image owns its
        # own, and nothing else collides, so one host links both
        game_syms = self.defined_symbols(game / build.LIBNAME)
        second_syms = self.defined_symbols(second / "libcheckrev.a")
        own = {names.targets, names.target_count, names.contracts, names.contract_count}
        self.assertTrue(self.LEGACY_SYMBOLS <= game_syms, sorted(game_syms))
        self.assertTrue(own <= second_syms, sorted(second_syms))
        self.assertFalse(self.LEGACY_SYMBOLS & second_syms)
        self.assertFalse(own & game_syms)
        self.assertEqual(game_syms & second_syms, set())
        self.assertIn("f_00401000", game_syms)
        self.assertIn("f_10001000", second_syms)

        driver = self.write(self.root / "two_images.c", f"""
#include "game_protos.h"
#include "checkrev_protos.h"
#include <stdio.h>
extern const d2r_target g_d2r_targets[];
extern const uint32_t g_d2r_target_count;
extern const d2r_target {names.targets}[];
extern const uint32_t {names.target_count};
static uint32_t run(d2r_cpu *c, uint32_t entry) {{
    d2r_reg_put(c, 0x0u, 4u, 0u);
    d2r_dispatch(c, entry, 0u);
    return (uint32_t)d2r_reg_get(c, 0x0u, 4u);
}}
int main(void) {{
    /* what a host does: merge the sorted tables of both images */
    d2r_target merged[8];
    uint32_t n = 0u, i = 0u, j = 0u;
    while (i < g_d2r_target_count || j < {names.target_count}) {{
        merged[n++] = (j == {names.target_count} || (i < g_d2r_target_count &&
            g_d2r_targets[i].addr < {names.targets}[j].addr))
            ? g_d2r_targets[i++] : {names.targets}[j++];
    }}
    static d2r_cpu cpu;
    cpu.mem = d2r_mem_create(0x1000u);
    d2r_set_targets(merged, n);
    printf("%u %u %u\\n", n, run(&cpu, 0x00401000u), run(&cpu, 0x10001000u));
    return 0;
}}
""")
        exe = self.root / "two_images"
        link = subprocess.run(
            [self.cc, "-std=c11", "-O1", "-Wall", "-Wextra", "-Werror",
             "-I", str(build.ROOT / "runtime/include"), "-I", str(game / "src"),
             "-I", str(src), str(driver), str(game / build.LIBNAME),
             str(second / "libcheckrev.a"),
             str(build.ROOT / "runtime/src/cpu.c"),
             str(build.ROOT / "runtime/src/address_space.c"), "-lm", "-o", str(exe)],
            capture_output=True, text=True, timeout=60)
        self.assertEqual(link.returncode, 0, link.stderr)
        result = subprocess.run([str(exe)], capture_output=True, text=True, timeout=30)
        self.assertEqual((result.returncode, result.stdout), (0, "2 7 7\n"), result.stderr)

    def test_image_name_rejects_what_belongs_to_the_game_only(self):
        with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit) as exc:
            build.main(["--image-name", "Check", "--out", "unused"])
        self.assertEqual(exc.exception.code, 2)
        for option in (["--proof"], ["--proof-only"]):
            with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit) as exc:
                build.main(["--image-name", "checkrev", "--out", "unused", *option])
            self.assertEqual(exc.exception.code, 2)

    def test_image_name_namespaces_the_cooperative_catalogue(self):
        pcode, meta, image = self.fixture()
        out = self.root / "coop"
        rc, stdout, stderr = self.command([
            "--pcode", str(pcode), "--meta", str(meta), "--image", str(image),
            "--out", str(out), "-j", "1", "--lift-only", "--cooperative-certificates",
            "--image-name", "checkrev"])
        self.assertEqual(rc, 0, stdout + stderr)
        names = build.pl.image_symbols("checkrev")
        catalogue = (out / "src/cooperative_certificates.c").read_text()
        self.assertIn(f"const d2r_guest_certificate *const {names.certificates}[] = {{",
                      catalogue)
        self.assertIn(f"int {names.validate_certificates}(void) {{", catalogue)
        self.assertIn(f"d2r_guest_session *{names.create_guest_session}(void) {{",
                      catalogue)
        self.assertIn(f"extern const d2r_target {names.targets}[];", catalogue)
        self.assertNotIn("g_d2r_game_", catalogue)
        header = (out / "src" / names.proto_header).read_text()
        self.assertIn(f"int {names.validate_certificates}(void);", header)

    def test_required_build_inputs_fail_instead_of_skip(self):
        paths = self.fixture()
        args = ["--pcode", str(paths[0]), "--meta", str(paths[1]),
                "--image", str(paths[2]), "--out", str(self.root / "output"), "--lift-only"]
        for path in paths:
            with self.subTest(path=path):
                backup = path.read_bytes()
                path.unlink()
                rc, _, err = self.command(args)
                self.assertEqual(rc, 1)
                self.assertIn("required input missing", err)
                path.write_bytes(backup)
        with patch.object(build, "CONTRACTS", self.root / "absent-contracts.json"):
            rc, _, err = self.command(args)
            self.assertEqual(rc, 1)
            self.assertIn("absent-contracts.json", err)
        rc, _, err = self.command(["--pcode", str(paths[0]), "--lift-only",
                                  "--out", str(self.root / "output")])
        self.assertEqual(rc, 1)
        self.assertIn("--meta is required", err)

    def test_missing_proof_library_or_image_fails_and_clears_stale_pass(self):
        out = self.root / "output"
        self.write(out / "proof_report.json", '{"status":"pass"}')
        _, _, image = self.fixture()
        for missing in ("library", "image"):
            with self.subTest(missing=missing):
                if missing == "image":
                    self.write(out / build.LIBNAME, "synthetic library")
                    image.unlink()
                rc, stdout, _ = self.command(["--proof-only", "--out", str(out),
                                             "--image", str(image)])
                self.assertEqual(rc, 1)
                self.assertIn("required input missing", stdout)
                self.assertEqual(json.loads((out / "proof_report.json").read_text())["status"],
                                 "fail")

    def cache_fixture(self):
        out = self.root / "cache output"
        header = self.write(out / "src/value config.h", "#define VALUE 7\n")
        self.write(out / "src/game_protos.h", '#include "value config.h"\n')
        src = self.write(out / "src/sample.c", '#include "game_protos.h"\n'
                         '#include <stddef.h>\n#ifndef OVERRIDE\n#define OVERRIDE 0\n#endif\n'
                         'int synthetic_value(void) { return VALUE + OVERRIDE; }\n')
        runner = self.write(out / "runner.c", '#include <stdio.h>\n'
                            'int synthetic_value(void);\n'
                            'int main(void) { printf("%d\\n", synthetic_value()); }\n')
        return out, src, header, runner

    def compile_value(self, cc, out, src, runner, flags=None):
        objs, results, _ = build.compile_all(cc, [src], out,
                                             flags or ["-std=c11", "-O0", "-Wall", "-Werror"], 1)
        self.assertEqual(results[0]["rc"], 0, results[0]["stderr"])
        exe = out / "value"
        subprocess.run([self.cc, str(runner), str(objs[0]), "-o", str(exe)], check=True,
                       capture_output=True, text=True)
        got = subprocess.check_output([str(exe)], text=True).strip()
        return results[0]["cached"], int(got), objs[0]

    def wrapper(self, path, offset=0):
        self.write(path, "#!/bin/sh\ncase \"$1\" in\n"
                   f"--version) cat {shlex.quote(str(self.root / 'version'))}; exit 0;;\n"
                   f"-dumpmachine) cat {shlex.quote(str(self.root / 'target'))}; exit 0;;\n"
                   "esac\n"
                   f"exec {shlex.quote(self.cc)} -DOVERRIDE={offset} \"$@\"\n")
        path.chmod(0o755)
        return str(path)

    def test_cache_changes_with_wrapper_bytes_flags_version_and_target(self):
        out, src, _, runner = self.cache_fixture()
        self.write(self.root / "version", "synthetic compiler version 1\n")
        self.write(self.root / "target", "synthetic-target-1\n")
        wrapper = self.root / "compiler-wrapper"
        cc = self.wrapper(wrapper)
        self.assertEqual(self.compile_value(cc, out, src, runner)[:2], (False, 7))
        self.assertEqual(self.compile_value(cc, out, src, runner)[:2], (True, 7))
        self.wrapper(wrapper, 5)
        self.assertEqual(self.compile_value(cc, out, src, runner)[:2], (False, 12))
        for name in ("version", "target"):
            self.write(self.root / name, "changed probe result\n")
            self.assertFalse(self.compile_value(cc, out, src, runner)[0], name)
            self.assertTrue(self.compile_value(cc, out, src, runner)[0])
        flags = ["-std=c11", "-O1", "-Wall", "-Werror"]
        self.assertFalse(self.compile_value(cc, out, src, runner, flags)[0])

    def test_cache_changes_with_transitive_header_and_retargeted_symlink(self):
        out, src, header, runner = self.cache_fixture()
        self.assertEqual(self.compile_value(self.cc, out, src, runner)[:2], (False, 7))
        self.assertTrue(self.compile_value(self.cc, out, src, runner)[0])
        header.write_text("#define VALUE 23\n")
        self.assertEqual(self.compile_value(self.cc, out, src, runner)[:2], (False, 23))
        first = self.write(out / "first.h", "#define VALUE 31\n")
        second = self.write(out / "second.h", "#define VALUE 47\n")
        header.unlink()
        header.symlink_to(first)
        self.assertEqual(self.compile_value(self.cc, out, src, runner)[:2], (False, 31))
        self.assertTrue(self.compile_value(self.cc, out, src, runner)[0])
        header.unlink()
        header.symlink_to(second)
        self.assertEqual(self.compile_value(self.cc, out, src, runner)[:2], (False, 47))

    def test_cache_rejects_corrupt_object_and_new_shadowing_header(self):
        out, src, _, runner = self.cache_fixture()
        include = self.root / "include"
        self.write(include / "shadow.h", "#define SHADOW 3\n")
        with src.open("a") as stream:
            stream.write('#include <shadow.h>\nint shadow_value(void) { return SHADOW; }\n')
        with patch.dict(os.environ, {"CPATH": str(include)}):
            cached, _, obj = self.compile_value(self.cc, out, src, runner)
            self.assertFalse(cached)
            self.assertTrue(self.compile_value(self.cc, out, src, runner)[0])
            self.write(out / "src/shadow.h", "#define SHADOW 17\n")
            self.assertFalse(self.compile_value(self.cc, out, src, runner)[0])
            obj = self.compile_value(self.cc, out, src, runner)[2]
            obj.write_bytes(b"corrupt synthetic object")
            self.assertFalse(self.compile_value(self.cc, out, src, runner)[0])

    def test_missing_explicit_cc_is_an_error(self):
        with patch.dict(os.environ, {"CC": str(self.root / "missing-compiler")}):
            with self.assertRaisesRegex(ValueError, "unavailable"):
                build.find_cc()

    def test_compiler_temporary_outputs_cannot_follow_external_symlinks(self):
        out, src, _, _ = self.cache_fixture()
        sentinel = self.write(self.root / "sentinel", "unchanged")
        # ROOT still has the real headers, but the sentinel models a path
        # outside the permitted generated tree.
        with patch.object(build, "ROOT", self.root):
            safe = self.root / "build/cache"
            self.write(safe / "src/sample.c", src.read_text())
            source = safe / "src/sample.c"
            objdir = safe / "obj"
            objdir.mkdir()
            stem = source.stem + "." + build.json_key(str(source))[:12]
            for suffix in (".o.tmp", ".d", ".json"):
                with self.subTest(suffix=suffix):
                    link = objdir / (stem + suffix)
                    link.symlink_to(sentinel)
                    with self.assertRaisesRegex(ValueError, "ignored build/"):
                        build.compile_all(self.cc, [source], safe, ["-O0"], 1)
                    link.unlink()
                    self.assertEqual(sentinel.read_text(), "unchanged")

    def test_generated_deterministic_proof_harness_compiles_with_werror(self):
        source = self.write(self.root / "proof.c", build.gen_proof_c(build.proof_scenarios()))
        result = subprocess.run([self.cc, "-std=c11", "-Wall", "-Wextra", "-Werror",
                       "-DD2R_PROOF_OWN_TEB", "-I", str(build.ROOT / "runtime/include"),
                       "-fsyntax-only", str(source)], capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stderr)

    def proof_fixture(self):
        root = self.root / "proof-worktree"
        out = root / "build/output"
        lib = self.write(out / build.LIBNAME, "synthetic archive")
        image = self.write(root / "build/synthetic-image", "synthetic image")
        contracts = self.write(root / "metadata/contracts.json", '{"contracts": []}')
        python = self.write(root / "build/venv/bin/python", "synthetic oracle interpreter")
        for name in ("dispatch.c", "cpu.c", "address_space.c", "pe_image.c"):
            self.write(root / "runtime/src" / name, "/* synthetic fixture */\n")
        self.write(root / "runtime/include/d2r/fixture.h", "/* synthetic fixture */\n")
        return root, out, lib, image, contracts, python

    def proof_output(self):
        lines = ["DATA 00402000 00403000"]
        lines += [f"THUNK {0x402000 + i * 4:08x} {0xfff00000 + i * 16:08x} {name}"
                  for i, name in enumerate(build.DET_IMPORTS)]
        lines += [f"REGS {s['name']} {i} EAX=00000000 ECX=00000000 EDX=00000000 "
                  "EBX=00000000 EBP=00000000 ESI=00000000 EDI=00000000"
                  for s in build.proof_scenarios() for i in range(len(s["calls"]))]
        return "\n".join(lines + ["END"]) + "\n"

    def proof(self, root, out, lib, image, contracts, results):
        with patch.object(build, "ROOT", root), patch.object(build, "CONTRACTS", contracts), \
             patch.object(build, "compiler_identity", return_value={"command": self.cc}), \
             patch.object(build.subprocess, "run", side_effect=results) as run, \
             patch.object(build, "semantic_checks", return_value=["PASS check 1", "PASS check 2",
                                                                   "PASS check 3"]), \
             contextlib.redirect_stdout(io.StringIO()):
            rc = build.run_proof(self.cc, out, lib, image)
            return rc, json.loads((out / "proof_report.json").read_text()), run

    def test_missing_oracle_never_passes_or_reuses_previous_report(self):
        root, out, lib, image, contracts, python = self.proof_fixture()
        python.unlink()
        self.write(out / "proof_report.json", '{"status":"pass"}')
        rc, report, run = self.proof(root, out, lib, image, contracts, [])
        self.assertEqual(rc, 1)
        self.assertEqual(report["status"], "fail")
        self.assertIn("required input missing", report["reason"])
        run.assert_not_called()

    def test_proof_requires_successful_complete_oracle_and_native_outputs(self):
        root, out, lib, image, contracts, _ = self.proof_fixture()
        output = self.proof_output()
        for native_rc, native, oracle_rc, oracle in (
                (0, output, 9, output), (0, output, 0, "END\n"),
                (5, output, 0, output), (0, "END\n", 0, output),
                (0, output, 0, output.replace("EAX=00000000", "EAX=00000001", 1)),
                (0, output, 0, output.replace("END", "TRAP synthetic\nEND"))):
            with self.subTest(native_rc=native_rc, oracle_rc=oracle_rc, oracle=oracle[-40:]):
                results = [subprocess.CompletedProcess([], 0, "", ""),
                           subprocess.CompletedProcess([], native_rc, native, ""),
                           subprocess.CompletedProcess([], oracle_rc, oracle, "")]
                rc, report, _ = self.proof(root, out, lib, image, contracts, results)
                self.assertEqual(rc, 1)
                self.assertEqual(report["status"], "fail")
        results = [subprocess.CompletedProcess([], 0, "", ""),
                   subprocess.CompletedProcess([], 0, output, ""),
                   subprocess.CompletedProcess([], 0, output, "")]
        rc, report, run = self.proof(root, out, lib, image, contracts, results)
        self.assertEqual(rc, 0)
        self.assertEqual(report["status"], "pass")
        self.assertEqual(report["comparison"], "equal")
        self.assertIn("CRT-to-menu boot", report["excludes"])
        self.assertIn("test doubles", report["shim_mode"])
        self.assertTrue(all(call.kwargs["cwd"] == root for call in run.call_args_list))

    def test_synthesize_thunks_decodes_rel8_jumps(self):
        class StubMod:
            functions = {0x10001020: object()}
            alt_owner = {}
            @staticmethod
            def cname_of(addr):
                return f"f_{addr:08x}"

        opcode_by_va = {
            0x10001000: bytes([0xEB, 0x1E]),  # +0x1E -> 0x10001020 (known fn)
            0x10001030: bytes([0xEB, 0xDE]),  # -0x22 -> 0x10001010 (external)
            0x10001040: bytes([0xEB, 0x05]),  # +0x05 -> 0x10001047 (external)
        }
        meta = {"functions": [
            {"entry": 0x10001000, "is_thunk": True, "name": "t_fwd_known"},
            {"entry": 0x10001030, "is_thunk": True, "name": "t_back_ext"},
            {"entry": 0x10001040, "is_thunk": True, "name": "t_fwd_ext"},
        ]}
        thunks = build.synthesize_thunks(StubMod(), lambda va, n: opcode_by_va[va][:n], meta)
        self.assertIn("f_10001020(c);", thunks[0x10001000])
        self.assertIn("/* thunk t_fwd_known @ 0x10001000: jmp 0x10001020 */", thunks[0x10001000])
        self.assertIn("d2r_dispatch(c, 0x10001010u, 0x10001030u);", thunks[0x10001030])
        self.assertIn("d2r_dispatch(c, 0x10001047u, 0x10001040u);", thunks[0x10001040])

    def test_relocs_cli_verifies_and_emits(self):
        image = self.root / "rel.dll"
        image.write_bytes(build_pe(b"\xb8\x00\x20\x40\x00\xc3"))
        const = {"space": "const", "offset": 0x402000, "size": 4}
        function = {"entry": 0x401000, "name": "rel_fn", "ops": [
            {"pc": 0x401000, "next": 0x401005, "seq": 0, "op": "COPY",
             "inputs": [const], "out": [{"space": "register", "offset": 0, "size": 4}]},
            {"pc": 0x401005, "next": 0x401006, "seq": 0, "op": "RETURN",
             "inputs": [], "out": None}]}
        pcode = self.write(self.root / "rel.jsonl", json.dumps(function) + "\n")
        meta = self.write(self.root / "rel_meta.json", '{"functions": []}')
        relocs = self.write(self.root / "relocs.json", json.dumps({
            "canonical_base": 0x400000, "mapped_size": 0x3000,
            "relocs": [{"rva": 0x1001, "target_rva": 0x2000}]}))
        out = self.root / "rel-out"
        rc, _, err = self.command([
            "--pcode", str(pcode), "--meta", str(meta), "--image", str(image),
            "--relocs", str(relocs), "--no-supplement", "--image-name", "relmod",
            "--out", str(out), "--libname", "librelmod.a", "--lift-only"])
        self.assertEqual(rc, 0, err)
        text = (out / "src/relmod_000.c").read_text()
        self.assertIn("d2r_mod_base(c) + 0x2000u", text)

        bad_relocs = self.write(self.root / "bad_relocs.json", json.dumps({
            "canonical_base": 0x400000, "mapped_size": 0x3000,
            "relocs": [{"rva": 0x1001, "target_rva": 0x2999}]}))
        rc2, _, err2 = self.command([
            "--pcode", str(pcode), "--meta", str(meta), "--image", str(image),
            "--relocs", str(bad_relocs), "--no-supplement", "--image-name", "relmod",
            "--out", str(self.root / "rel-bad"), "--libname", "librelmod.a",
            "--lift-only"])
        self.assertNotEqual(rc2, 0)
        self.assertIn("in-code relocations", err2)


if __name__ == "__main__":
    unittest.main(verbosity=2)
