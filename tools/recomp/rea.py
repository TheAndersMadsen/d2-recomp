#!/usr/bin/env python3
"""Pinned, project-local REA preparation and authored native-analysis proof."""
from __future__ import annotations

import argparse
import difflib
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
PACKAGE = ROOT / "build/rea/runtime/node_modules/rea-agents"
VERSION = "4.1.0"
SOURCE_SHA = "25299fb45cfbd8cd769fd82f2d84e21f04255f88ea518fa38a5357eec366564c"
CLONE_COMMIT = "c78fe6990bcface6853ac5c11c90df6bc0df562d"
MODULE = "dist/ghidra/GhidraInstallation.js"


def sha(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def build_path(path: Path) -> Path:
    """Resolve existing symlinks as well as '..' before allowing any write."""
    resolved = path.resolve()
    build = ROOT.resolve() / "build"
    if not resolved.is_relative_to(build):
        raise ValueError("REA output/package path must stay under this project's build/")
    return resolved


def validate_outputs(out: Path, names: tuple[str, ...]) -> None:
    for name in names:
        build_path(out / name)


def arm64_elf(path: Path) -> bool:
    try:
        with path.open("rb") as stream:
            header = stream.read(64)
        return (os.access(path, os.X_OK) and len(header) == 64
                and header[:6] == b"\x7fELF\x02\x01"
                and int.from_bytes(header[16:18], "little") in (2, 3)
                and int.from_bytes(header[18:20], "little") == 183)
    except OSError:
        return False


def patched_source(source: bytes) -> bytes:
    if sha(source) != SOURCE_SHA:
        raise ValueError("unsupported REA module change; expected pinned npm 4.1.0 source")
    text = source.decode("utf-8")
    replacements = [
        ('import { accessSync, readFileSync } from "node:fs";',
         'import { accessSync, readFileSync, openSync, readSync, closeSync } from "node:fs";'),
        ('const decompilerPlatform = platform === "darwin"',
         'const decompilerPlatform = platform === "linux" && architecture === "arm64"\n'
         '        ? "linux_arm_64"\n        : platform === "darwin"'),
        ('.find((candidate) => host.executable(candidate))',
         '.find((candidate) => host.executable(candidate) &&\n'
         '            (platform !== "linux" || architecture !== "arm64" ||\n'
         '                isAarch64Decompiler(candidate)))'),
        ('architecture === "x64") ||\n            (platform === "darwin"',
         'architecture === "x64") ||\n'
         '            (platform === "linux" && architecture === "arm64" &&\n'
         '                coordinates.nativeDecompilerPath !== null) ||\n'
         '            (platform === "darwin"'),
        ('passed: platform !== "darwin" || coordinates.nativeDecompilerPath !== null,',
         'passed: (platform !== "darwin" &&\n'
         '            !(platform === "linux" && architecture === "arm64")) ||\n'
         '            coordinates.nativeDecompilerPath !== null,'),
        ('detail: platform !== "darwin"\n            ? "not required on this platform"',
         'detail: platform === "linux" && architecture === "arm64"\n'
         '            ? (coordinates.nativeDecompilerPath ?? "verified executable AArch64 ELF decompiler was not found")\n'
         '            : platform !== "darwin"\n            ? "not required on this platform"'),
        ('remediation: "Use x64 on Linux or Windows, or x64/arm64 on macOS."',
         'remediation: "Use x64 on Linux or Windows, or x64/arm64 on macOS. The experimental local Linux arm64 patch additionally requires a verified executable AArch64 ELF decompiler."'),
    ]
    for old, new in replacements:
        if text.count(old) != 1:
            raise ValueError("pinned REA patch anchor is missing or ambiguous")
        text = text.replace(old, new, 1)
    helper = '''
// EXPERIMENTAL project-local Linux ARM64 admission. Never spoof process.arch.
// A filename alone is insufficient: require an executable 64-bit AArch64 ELF.
const isAarch64Decompiler = (path) => {
    let descriptor;
    try {
        descriptor = openSync(path, "r");
        const header = Buffer.alloc(64);
        return readSync(descriptor, header, 0, 64, 0) === 64 &&
            header.subarray(0, 6).equals(Buffer.from([0x7f, 0x45, 0x4c, 0x46, 2, 1])) &&
            [2, 3].includes(header.readUInt16LE(16)) && header.readUInt16LE(18) === 183;
    } catch {
        return false;
    } finally {
        if (descriptor !== undefined) closeSync(descriptor);
    }
};
'''
    return (text + helper).encode("utf-8")


def write_json(path: Path, value: object) -> None:
    target = build_path(path)
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_text(json.dumps(value, indent=2) + "\n")


def environment(out: Path) -> dict[str, str]:
    env = dict(os.environ)
    env.pop("HOPPER_TARGET_PATH", None)
    env.pop("HOPPER_TARGET_KIND", None)
    env.update({
        "GHIDRA_INSTALL_DIR": os.environ.get("GHIDRA_INSTALL_DIR", str(Path.home() / ".local/share/ghidra-agent/ghidra_12.1.4_PUBLIC")),
        "JAVA_HOME": os.environ.get("JAVA_HOME", str(Path.home() / ".local/share/ghidra-agent/jdk")),
        "REA_ANALYSIS_PROVIDER": "ghidra",
        "REA_LOG_LEVEL": "info",
        "TMPDIR": str(out),
    })
    return env


def prepare(out: Path) -> dict:
    validate_outputs(out, ("compatibility.json", "installation.json", "linux-arm64.patch"))
    package = build_path(PACKAGE)
    module = build_path(package / MODULE)
    metadata = json.loads((package / "package.json").read_text())
    if metadata.get("version") != VERSION:
        raise ValueError("only the locally installed rea-agents@4.1.0 package is supported")
    node = shutil.which("node")
    if node is None:
        raise ValueError("Node is unavailable; no runtime is installed automatically")
    host = json.loads(subprocess.check_output([node, "-p", "JSON.stringify({platform:process.platform,arch:process.arch,version:process.versions.node})"], text=True))
    major, minor = map(int, host["version"].split(".")[:2])
    if not ((major == 22 and minor >= 19) or (major == 24 and minor >= 11) or major >= 26):
        raise ValueError("installed package requires Node ^22.19.0, ^24.11.0, or >=26")
    env = environment(out)
    native = None
    if host["platform"] == "linux" and host["arch"] == "arm64":
        base = Path(env["GHIDRA_INSTALL_DIR"]) / "Ghidra/Features/Decompiler"
        native = next((p for p in (base / "os/linux_arm_64/decompile", base / "build/os/linux_arm_64/decompile") if arm64_elf(p)), None)
        if native is None:
            raise ValueError("experimental Linux ARM64 requires an existing executable AArch64 ELF decompiler; nothing was patched")
    original = module.read_bytes()
    # A fixed verified backup also permits a later run with a different --out.
    backup = build_path(ROOT / "build/rea" / ("GhidraInstallation.js." + SOURCE_SHA + ".original"))
    if sha(original) == SOURCE_SHA:
        source = original
    elif backup.is_file() and sha(backup.read_bytes()) == SOURCE_SHA:
        source = backup.read_bytes()
    else:
        raise ValueError("unsupported REA module change and no matching original backup")
    patched = patched_source(source)
    if original not in (source, patched):
        raise ValueError("unsupported REA module change; refusing to overwrite it")
    backup.parent.mkdir(parents=True, exist_ok=True)
    if backup.exists() and backup.read_bytes() != source:
        raise ValueError("existing REA original backup has changed")
    backup.write_bytes(source)
    patch = "".join(difflib.unified_diff(source.decode().splitlines(True), patched.decode().splitlines(True), fromfile=MODULE + ".original", tofile=MODULE)).encode()
    patch_path = build_path(out / "linux-arm64.patch")
    patch_path.write_bytes(patch)
    if original != patched:
        temporary = build_path(module.with_suffix(".js.d2-recomp-tmp"))
        temporary.write_bytes(patched)
        temporary.replace(module)
    manifest = {"package": "rea-agents", "version": VERSION, "reference_clone_commit": CLONE_COMMIT,
                "module": MODULE, "original_sha256": sha(source), "patched_sha256": sha(patched),
                "patch_sha256": sha(patch), "original_backup": str(backup), "host": host,
                "experimental_linux_arm64": host["platform"] == "linux" and host["arch"] == "arm64",
                "native_decompiler": None if native is None else {"path": str(native), "sha256": sha(native.read_bytes())}}
    write_json(out / "compatibility.json", manifest)
    # This is a read-only installation inspection: it does not import a binary.
    inspector = '''import {inspectGhidraInstallation} from './build/rea/runtime/node_modules/rea-agents/dist/ghidra/GhidraInstallation.js';
console.log(JSON.stringify(inspectGhidraInstallation({installDir:process.env.GHIDRA_INSTALL_DIR,javaHome:process.env.JAVA_HOME})));'''
    observation = json.loads(subprocess.check_output([node, "--input-type=module", "-e", inspector], cwd=ROOT, env=env, text=True))
    write_json(out / "installation.json", observation)
    if observation["status"] != "available":
        raise ValueError("REA installation inspection failed; see installation.json")
    return manifest


def verify(out: Path, carrier: bool = False) -> dict:
    if sys.platform != "linux" or not Path("/proc/self/stat").is_file():
        raise ValueError("native proof cleanup verification currently requires Linux /proc")
    validate_outputs(out, ("probe-launch.log", "fixture-report.json", "fixture-stderr.log", "fixture-config.json", "authored-pe32.exe", "d2-shr-carrier.exe", "carrier-provenance.json"))
    manifest = prepare(out)
    # Authored bytes: mov eax,42; add eax,1; ret. No game data is read.
    from make_fib_pe import build_pe
    code = b"\xb8\x2a\x00\x00\x00\x83\xc0\x01\xc3"
    expected = {"address": "0x401005", "mnemonic": "ADD", "bytes": code[5:8].hex(), "length": 3, "body_bytes": len(code)}
    provenance = None
    if carrier:
        from pe import PEImage
        original_path = ROOT / "priv/game/1.14b/PC/Game.exe"
        original = original_path.read_bytes()
        original_sha = "0680e266b1fbbc8e7815b0a7c4f67267de38fd9063fceeae2da0306389a52178"
        if sha(original) != original_sha:
            raise ValueError("Game.exe identity mismatch; no carrier was generated")
        pe = PEImage(original)
        va = 0x42951D
        rva = va - pe.image_base
        offset = pe.rva_to_offset(rva)
        sections = [s for s in pe.sections if s.vaddr <= rva and rva + 2 <= s.vaddr + s.rawsize]
        if pe.machine != 0x14C or pe.image_base != 0x400000 or len(sections) != 1 or offset is None or offset + 2 > len(original):
            raise ValueError("Game.exe instruction mapping is ambiguous or unsupported")
        instruction = original[offset:offset + 2]
        # Authored register setup/result wrapper; only the mapped 2-byte
        # instruction is copied from the user's private game file.
        code = b"\xbb\x1e\x00\x20\xf1\xb1\x01" + instruction + b"\x89\xd8\xc3"
        expected = {"address": "0x401007", "mnemonic": "SHR", "bytes": instruction.hex(), "length": 2, "body_bytes": len(code)}
        section = sections[0]
        provenance = {"original": str(original_path), "original_sha256": original_sha, "original_byte_length": len(original),
                      "original_va": hex(va), "original_rva": hex(rva), "original_file_offset": hex(offset), "copied_byte_length": 2,
                      "section": {"name": section.name, "rva": hex(section.vaddr), "raw_offset": hex(section.rawptr), "raw_size": section.rawsize},
                      "carrier_instruction_va": expected["address"], "carrier_instruction_file_offset": hex(0x400 + 7),
                      "scope": "Two original instruction bytes in an authored wrapper; no original function or game execution."}
    image = build_pe(code)
    fixture = build_path(out / ("d2-shr-carrier.exe" if carrier else "authored-pe32.exe"))
    fixture.write_bytes(image)
    if provenance is not None:
        provenance["carrier_sha256"] = sha(image)
        write_json(out / "carrier-provenance.json", provenance)
    tmp = Path(tempfile.mkdtemp(prefix="probe-", dir=out))
    config = {"root": str(ROOT), "package": str(PACKAGE), "binary": str(fixture), "tmp": str(tmp),
              "report": str(out / "fixture-report.json"), "stderr": str(out / "fixture-stderr.log"),
              "fixture_sha256": sha(image), "patch_sha256": manifest["patch_sha256"], "expected": expected,
              "launcher_sha256": sha(Path(__file__).read_bytes()), "probe_sha256": sha((ROOT / "tools/recomp/rea_probe.mjs").read_bytes())}
    config_path = out / "fixture-config.json"
    write_json(config_path, config)
    write_json(out / "fixture-report.json", {"passed": False, "status": "pending", "fixture_sha256": sha(image)})
    env = environment(tmp)
    with build_path(out / "probe-launch.log").open("w") as log:
        process = subprocess.Popen([shutil.which("node"), str(ROOT / "tools/recomp/rea_probe.mjs"), str(config_path)], cwd=ROOT, env=env, stdout=log, stderr=log)
        try:
            status = process.wait(timeout=450)
        except subprocess.TimeoutExpired:
            process.terminate()  # Only this probe's client; its handler closes REA.
            try:
                process.wait(timeout=40)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait()
            raise ValueError("REA fixture timed out; inspect fixture report and owned runtime before retrying")
    report = json.loads(build_path(out / "fixture-report.json").read_text())
    if status != 0 or not report.get("passed"):
        raise ValueError("REA fixture failed; see ignored fixture-report.json and fixture-stderr.log")
    return {"status": "passed", "fixture_sha256": sha(image), "instruction": expected["mnemonic"] + " at " + expected["address"],
            "function": "0x401000", "cleanup": report["cleanup"], "report": str(out / "fixture-report.json")}


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("command", choices=("prepare", "verify", "carrier"))
    parser.add_argument("--out", type=Path)
    args = parser.parse_args()
    try:
        out = build_path(args.out or ROOT / ("build/rea/d2-shr-proof" if args.command == "carrier" else "build/rea"))
        out.mkdir(parents=True, exist_ok=True)
        result = prepare(out) if args.command == "prepare" else verify(out, args.command == "carrier")
        if args.command == "prepare":
            result = {"status": "available", "version": result["version"], "host": result["host"], "patched_sha256": result["patched_sha256"]}
        print(json.dumps(result, indent=2))
        return 0
    except (OSError, ValueError, subprocess.SubprocessError) as error:
        print("rea: " + str(error), file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
