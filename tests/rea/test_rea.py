"""Failure boundaries for the local REA integration; no native analysis here."""
import importlib.util
import json
import os
import platform
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location("d2_rea", ROOT / "tools/recomp/rea.py")
rea = importlib.util.module_from_spec(spec)
spec.loader.exec_module(rea)


def elf(machine=183, elf_class=2, elf_type=3):
    header = bytearray(64)
    header[:6] = b"\x7fELF" + bytes((elf_class, 1))
    struct.pack_into("<HH", header, 16, elf_type, machine)
    return bytes(header)


class ReaBoundaries(unittest.TestCase):
    def setUp(self):
        base = ROOT / "build/rea/tests"
        base.mkdir(parents=True, exist_ok=True)
        self.temp = tempfile.TemporaryDirectory(dir=base)
        self.directory = Path(self.temp.name)

    def tearDown(self):
        self.temp.cleanup()

    def test_arm64_requires_executable_matching_elf(self):
        native = self.directory / "decompile"
        for data, executable, expected in ((elf(), True, True), (elf(62), True, False),
                                           (elf(40, 1), True, False), (elf(183, 2, 1), True, False),
                                           (b"not an ELF", True, False), (elf(), False, False)):
            native.write_bytes(data)
            native.chmod(0o700 if executable else 0o600)
            with self.subTest(expected=expected, header=data[:20]):
                self.assertEqual(rea.arm64_elf(native), expected)
        self.assertFalse(rea.arm64_elf(self.directory / "missing"))

    def test_output_escape_and_dangling_symlinks_rejected(self):
        self.assertRaises(ValueError, rea.build_path, ROOT / "docs/REA-output.json")
        link = self.directory / "escape"
        link.symlink_to(ROOT / "docs")
        self.assertRaises(ValueError, rea.build_path, link / "missing-output.json")
        dangling = self.directory / "fixture-report.json"
        dangling.symlink_to(ROOT / "docs/REA-missing-output.json")
        self.assertRaises(ValueError, rea.validate_outputs, self.directory, ("fixture-report.json",))

    def test_unrecognized_package_and_module_are_not_overwritten(self):
        package = self.directory / "package"
        module = package / rea.MODULE
        module.parent.mkdir(parents=True)
        module.write_bytes(b"changed module")
        (package / "package.json").write_text(json.dumps({"version": "4.1.1"}))
        with patch.object(rea, "PACKAGE", package):
            self.assertRaisesRegex(ValueError, "4.1.0", rea.prepare, self.directory)
            (package / "package.json").write_text(json.dumps({"version": "4.1.0"}))
            self.assertRaisesRegex(ValueError, "unsupported REA module change", rea.prepare, self.directory)
        self.assertEqual(module.read_bytes(), b"changed module")
        self.assertRaisesRegex(ValueError, "unsupported REA", rea.patched_source, b"changed source")

    @unittest.skipUnless(platform.system() == "Linux" and platform.machine() in ("aarch64", "arm64"), "requires actual Linux ARM64")
    def test_missing_arm64_native_fails_before_module_write(self):
        current = (rea.PACKAGE / rea.MODULE).read_bytes()
        with patch.dict(os.environ, {"GHIDRA_INSTALL_DIR": str(self.directory)}):
            self.assertRaisesRegex(ValueError, "nothing was patched", rea.prepare, self.directory)
        self.assertEqual((rea.PACKAGE / rea.MODULE).read_bytes(), current)

    def test_probe_rejects_dangling_report_before_client_launch(self):
        package = rea.PACKAGE
        binary = self.directory / "synthetic.exe"
        binary.write_bytes(b"authored placeholder")
        report = self.directory / "report.json"
        report.symlink_to(ROOT / "docs/REA-missing-output.json")
        config = self.directory / "config.json"
        config.write_text(json.dumps({"root": str(ROOT), "package": str(package), "binary": str(binary),
                                     "tmp": str(self.directory), "report": str(report), "stderr": str(self.directory / "stderr.log")}))
        result = subprocess.run([shutil.which("node"), str(ROOT / "tools/recomp/rea_probe.mjs"), str(config)], capture_output=True, text=True)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("probe leaf symlink rejected", result.stderr)
        self.assertFalse((ROOT / "docs/REA-missing-output.json").exists())

    def test_installed_gate_rejects_wrong_native_arch_preserves_other_hosts(self):
        native = self.directory / "Ghidra/Features/Decompiler/build/os/linux_arm_64/decompile"
        native.parent.mkdir(parents=True)
        native.write_bytes(elf())
        native.chmod(0o700)
        script = '''import {inspectGhidraInstallation} from './build/rea/runtime/node_modules/rea-agents/dist/ghidra/GhidraInstallation.js';
import {writeFileSync,unlinkSync} from 'node:fs';
const dir=process.argv[1], native=process.argv[2];
const host={readText:()=>"application.version=12.1.4",executable:()=>true,
probeJava:()=>({major:21,bits:64,runtime:'jdk',home:dir,version:'21.0.12'})};
const run=(platform,architecture)=>inspectGhidraInstallation({installDir:dir,javaHome:dir,platform,architecture},host).status;
const observed={arm64:run('linux','arm64'),linux_x64:run('linux','x64'),windows_x64:run('win32','x64'),mac_x64:run('darwin','x64'),mac_arm64:run('darwin','arm64'),linux_ia32:run('linux','ia32')};
const bad=Buffer.alloc(64);bad.set([127,69,76,70,2,1]);bad.writeUInt16LE(3,16);bad.writeUInt16LE(62,18);writeFileSync(native,bad);
observed.wrong_native=run('linux','arm64');unlinkSync(native);observed.missing_native=run('linux','arm64');
console.log(JSON.stringify(observed));'''
        observed = json.loads(subprocess.check_output([shutil.which("node"), "--input-type=module", "-e", script, str(self.directory), str(native)], cwd=ROOT, text=True))
        self.assertEqual(observed, {"arm64": "available", "linux_x64": "available", "windows_x64": "available",
                                    "mac_x64": "available", "mac_arm64": "available", "linux_ia32": "unavailable",
                                    "wrong_native": "unavailable", "missing_native": "unavailable"})


if __name__ == "__main__":
    unittest.main()
