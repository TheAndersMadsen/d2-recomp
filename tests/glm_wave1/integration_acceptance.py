#!/usr/bin/env python3
"""integration_acceptance.py — strict acceptance gate for the adapter lanes,
the GLM wave-1 fixes and the Claude wave-4 deliverables.

What it runs
------------
One bounded entry point over the *focused* acceptance surface (not the whole
unfinished suite):

  * the adapter-contract auditor in strict mode (`audit --strict-pending`),
    which must report every lane in LANES, including kernel32_boot, PASS;
  * the auditor's hermetic self-test (defective fixtures and mutated
    dispatchers that MUST be caught — a content-level negative control);
  * every wave-4 and every finished GLM wave-1 focused C test, each built from
    the source list its own header / lane doc / Makefile rule documents, in a
    normal and an ASan+UBSan(+LSan) variant;
  * the wave-4 and finished GLM wave-1 focused Python tests (hermetic modes);
  * the DT-013 shift-flags guard (`tools/recomp/test_shift_flags.py`);
  * a read-only cross-check of the frozen canonical sweep under
    `build/claude-wave4/canonical_shift_sweep/` (never re-launched);
  * `tools/repo_guard.py tree`.

A GLM test whose maker is still in flight, and any tests/glm_wave1 test this
catalogue does not know, is a PENDING check — never silently left out.

Honesty rules (enforced, see tests/glm_wave1/integration_driver_test.py)
-------------------------------------------------------------------------
  * PASS needs an observed zero exit, no sanitizer report anywhere in
    stdout/stderr, no unittest skips, and no process left in the check's
    process group. Everything else is FAIL / TIMEOUT / PENDING / SKIP.
  * Exit code (strict by default; there is no opt-out):
        0  every selected check PASS on a stable context
        1  any FAIL or TIMEOUT
        2  usage error, unknown check name, or an empty selection
        3  any PENDING or SKIP (nothing failed, nothing citable either)
        4  --negative-control: a control was misclassified
        5  any input changed during its check, or the watched tree changed
           during the run (concurrent makers) — re-run before citing
    Precedence 4 > 1 > 5 > 3 > 0 (2 exits before anything runs).
  * Every subprocess step (contract generation, pkg-config, -MM, compile,
    run) shares the check's single timeout budget and runs in its own new
    session; on timeout exactly that process group is SIGKILLed.
  * Sanitizer runs get a pinned environment: inherited *SAN_OPTIONS are
    dropped and replaced by detect_leaks=1 / halt_on_error=1. No
    suppressions. Builds are -std=c11 -Wall -Wextra -Werror with no fallback.
  * A check's binary is deleted before it is rebuilt; a dependent check only
    consumes a binary built and passed earlier in the same run, verified by
    sha256.
  * Each check hashes its real inputs (sources, the headers `cc -MM` reports,
    generators, fixtures, the catalogue, the 19 canonical sweep inputs)
    before and after it runs.

Usage
-----
    python3 tests/glm_wave1/integration_acceptance.py --list
    python3 tests/glm_wave1/integration_acceptance.py                 # full gate
    python3 tests/glm_wave1/integration_acceptance.py --tag glm
    python3 tests/glm_wave1/integration_acceptance.py --only audit_strict,repo_guard_tree
    python3 tests/glm_wave1/integration_acceptance.py --exclude shift_flags_DT013
    python3 tests/glm_wave1/integration_acceptance.py --negative-control

--only/--tag/--exclude produce a PARTIAL run: the report and the summary line
say so and list what was not run; only an unrestricted run is a full gate.

Artifacts go to --outdir (default build/integration_acceptance/, ignored).
Checks with documented external scratch say so in --list and report.json.
Python stdlib only; no game bytes are read except hashing the canonical sweep
inputs that already live under build/ and priv/.
"""
from __future__ import annotations

import argparse
import ast
import hashlib
import json
import os
import re
import shlex
import signal
import subprocess
import sys
import time
from collections import Counter
from pathlib import Path
from typing import Callable

ROOT = Path(__file__).resolve().parents[2]
SWEEP_DIR = ROOT / "build/claude-wave4/canonical_shift_sweep"
OLD_SWEEP_DIR = ROOT / "build/claude-wave4/canonical_sweep"
CC = shlex.split(os.environ.get("CC", "cc"))

OUT = ROOT / "build/integration_acceptance"
LOGS = OUT / "logs"


def configure(outdir: Path) -> None:
    """Point every artifact at `outdir` (must resolve inside build/)."""
    global OUT, LOGS
    out = Path(outdir).resolve()
    build = (ROOT / "build").resolve()
    if build not in out.parents:
        raise SystemExit(f"refusing --outdir outside build/: {outdir}")
    OUT, LOGS = out, out / "logs"


EXIT_OK, EXIT_FAIL, EXIT_USAGE, EXIT_INCOMPLETE, EXIT_CONTROL, EXIT_UNSTABLE = 0, 1, 2, 3, 4, 5

# Areas whose change during the run makes the whole run uncitable.
AREAS = ["runtime", "platform", "tools/recomp", "tools/repo_guard.py", "tests/claude_wave4",
         "tests/glm_wave1", "metadata", "Makefile"]

R = "runtime/src"
T4 = "tests/claude_wave4"
G1 = "tests/glm_wave1"
CATALOGUE = "metadata/win32-import-contracts.json"

# --------------------------------------------------------------------------- #
# C focused tests. srcs = the list each test's header comment / lane doc /
# Makefile rule documents. "arg": "sandbox" passes a private directory.
# --------------------------------------------------------------------------- #
CORE = [f"{R}/dispatch.c", f"{R}/cpu.c", f"{R}/pe_image.c", f"{R}/address_space.c"]

C_TESTS: dict[str, dict] = {
    # ---- Claude wave-4 lanes ------------------------------------------------
    "advapi": {"srcs": [f"{T4}/advapi_test.c", f"{R}/advapi_adapters.c", f"{R}/winshim.c", *CORE],
               "ld": ["-pthread"]},
    "audio_stub": {"srcs": [f"{T4}/audio_stub_test.c", f"{R}/audio_stub_adapters.c", *CORE],
                   "ld": ["-pthread"], "note": "test provides fake TEB; winshim.c deliberately absent"},
    "gdi32_adapter": {"srcs": [f"{T4}/gdi32_adapter_test.c", f"{R}/gdi32_adapters.c",
                               f"{R}/user32shim.c", *CORE], "ld": ["-pthread"],
                      "note": "test provides fake TEB; user32shim.c per doc"},
    "gdi_host_bridge": {"srcs": [f"{T4}/gdi_host_bridge_test.c", "platform/host/gdi_host_bridge.c",
                                 f"{R}/user32shim.c", f"{R}/address_space.c", f"{R}/palette.c"],
                        "inc": ["-Iplatform/host"], "ld": ["-pthread"]},
    "kernel32_files": {"srcs": [f"{T4}/kernel32_files_test.c", f"{R}/kernel32_files_adapters.c",
                                f"{R}/winshim.c", *CORE], "ld": ["-pthread", "-lm"]},
    "kernel32_memory": {"srcs": [f"{T4}/kernel32_memory_test.c", f"{R}/kernel32_memory_adapters.c",
                                 f"{R}/winshim.c", *CORE], "ld": ["-pthread"]},
    "kernel32_process": {"srcs": [f"{T4}/kernel32_process_test.c", f"{R}/kernel32_process_adapters.c",
                                  f"{R}/winshim.c", *CORE], "ld": ["-pthread", "-lm"]},
    "kernel32_sync": {"srcs": [f"{T4}/kernel32_sync_test.c", f"{R}/kernel32_sync_adapters.c",
                               f"{R}/winshim.c", *CORE], "ld": ["-pthread"]},
    "kernel32_text": {"srcs": [f"{T4}/kernel32_text_test.c", f"{R}/kernel32_text_adapters.c",
                               f"{R}/winshim.c", *CORE], "ld": ["-pthread"]},
    "misc_adapter": {"srcs": [f"{T4}/misc_adapter_test.c", f"{R}/misc_adapters.c",
                              f"{R}/kernel32_rsrc_adapters.c", f"{R}/winshim.c",
                              f"{R}/user32shim.c", *CORE], "ld": ["-lpthread", "-lm"]},
    "socket_stub": {"srcs": [f"{T4}/socket_stub_test.c", f"{R}/socket_stub_adapters.c",
                             f"{R}/winshim.c", *CORE], "ld": ["-pthread"]},
    "user32_adapter": {"srcs": [f"{T4}/user32_adapter_test.c", f"{R}/user32_adapters.c",
                                f"{R}/user32shim.c", *CORE], "gen": "contracts", "ld": ["-lpthread"],
                       "note": "links contracts.c emitted by tools/recomp/build_game.py"},
    "user32_host_input": {"srcs": [f"{T4}/user32_host_input_test.c", "platform/host/user32_host_input.c",
                                   "platform/host/sdl_input.c", f"{R}/user32shim.c",
                                   f"{R}/address_space.c"],
                          "inc": ["-Iplatform/host"], "sdl": True, "ld": ["-pthread"]},
    "asset_io": {"srcs": [f"{T4}/asset_io_test.c", f"{R}/asset_io.c", f"{R}/mpq.c"],
                 "ld": ["-lz", "-lbz2", "-pthread"], "arg": "sandbox"},
    "fp80": {"srcs": [f"{T4}/fp80_test.c", f"{R}/fp80.c"], "ld": ["-lm"]},
    # ---- GLM wave-1 finished focused regressions ---------------------------
    # boot_import_test.c header build line (the kernel32_boot lane)
    "glm_boot_import": {"srcs": [f"{G1}/boot_import_test.c", f"{R}/kernel32_boot_adapters.c",
                                 f"{R}/dispatch.c", f"{R}/winshim.c", f"{R}/cpu.c", f"{R}/pe_image.c",
                                 f"{R}/address_space.c"], "ld": ["-pthread", "-lm"], "tag": "glm"},
    # Makefile `test-threads` rule (ExitThread / thread-return CPU cleanup)
    "glm_thread_cleanup": {"srcs": [f"{G1}/thread_cleanup_test.c", f"{R}/dispatch.c", f"{R}/cpu.c",
                                    f"{R}/address_space.c", f"{R}/pe_image.c", f"{R}/winshim.c"],
                           "cflags": ["-fno-strict-aliasing"], "ld": ["-pthread", "-lm"],
                           "tag": "glm"},
    # files_adapter_test.c header build line; argv[1] = sandbox parent
    "glm_files_adapter": {"srcs": [f"{G1}/files_adapter_test.c", f"{R}/kernel32_files_adapters.c",
                                   f"{R}/kernel32_sync_adapters.c", f"{R}/dispatch.c", f"{R}/winshim.c",
                                   f"{R}/cpu.c", f"{R}/pe_image.c", f"{R}/address_space.c"],
                          "ld": ["-pthread", "-lm"], "arg": "sandbox", "tag": "glm"},
    # docs/reversing/adapters/KERNEL32_PROCESS.md verification block
    "glm_process_adapter": {"srcs": [f"{G1}/process_adapter_test.c", f"{R}/kernel32_process_adapters.c",
                                     f"{R}/kernel32_sync_adapters.c", f"{R}/kernel32_memory_adapters.c",
                                     f"{R}/winshim.c", f"{R}/dispatch.c", f"{R}/cpu.c",
                                     f"{R}/pe_image.c", f"{R}/address_space.c"],
                            "ld": ["-pthread", "-lm"], "tag": "glm"},
    # winshim_layout_test.c header: winshim.c + address_space.c
    "glm_winshim_layout": {"srcs": [f"{G1}/winshim_layout_test.c", f"{R}/winshim.c",
                                    f"{R}/address_space.c"], "ld": ["-pthread", "-lm"], "tag": "glm"},
}

# name -> (argv, timeout, tag, depends, external scratch written by the test)
PY_TESTS: dict[str, dict] = {
    "py_boot_runner_test": {"argv": [f"{T4}/boot_runner_test.py"], "timeout": 600,
                            "scratch": ["build/claude-wave4/boot_runner_test/"]},
    "py_test_recover_boot_targets": {"argv": [f"{T4}/test_recover_boot_targets.py"], "timeout": 300},
    "py_kernel32_text_contract_check": {"argv": [f"{T4}/kernel32_text_contract_check.py", "@BIN:kernel32_text"],
                                        "timeout": 300, "depends": ["c_kernel32_text"]},
    "py_menu_native_archive_hermetic": {"argv": [f"{T4}/menu_native_archive_test.py", "--no-real",
                                                 "--out", "@LOGS/menu_view"], "timeout": 900},
    "shift_flags_DT013": {"argv": ["tools/recomp/test_shift_flags.py"], "timeout": 900, "tag": "oracle"},
    "py_glm_abi_contract_test": {"argv": [f"{G1}/abi_contract_test.py"], "timeout": 300, "tag": "glm",
                                 "data": ["build/glm-wave1/abi_contracts/verified_contracts.json"]},
    "py_glm_boot_probe_test": {"argv": [f"{G1}/boot_probe_test.py"], "timeout": 600, "tag": "glm",
                               "scratch": ["build/glm-wave1/boot_probe_fixes/test/"]},
}

# GLM wave-1 tests whose maker is still in flight: catalogued as PENDING so a
# full run can never be green without them. Move a row into C_TESTS/PY_TESTS
# once its maker is terminal and reviewed.
GLM_IN_FLIGHT: dict[str, str] = {
    f"{G1}/socket_adapter_test.c": "GLM socket-lane maker in flight (WS2_32 ordinal rework)",
    f"{G1}/fp80_oracle.py": "GLM fp80 maker in flight",
    f"{G1}/fp80_test.c": "GLM fp80 maker in flight",
    f"{G1}/boot_tail_test.py": "GLM shared-tail recovery maker in flight",
}
# tests/glm_wave1 files that are drivers, not tests
GLM_NOT_TESTS = {f"{G1}/integration_acceptance.py", f"{G1}/integration_driver_test.py"}

SAN_FLAGS = ["-O1", "-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=undefined",
             "-fno-omit-frame-pointer"]
BASE_CFLAGS = ["-std=c11", "-g", "-Wall", "-Wextra", "-Werror", "-Iruntime/include"]

# Pinned sanitizer policy. Inherited values (suppressions, detect_leaks=0,
# halt_on_error=0, ...) are dropped, never merged.
SAN_ENV = {"ASAN_OPTIONS": "detect_leaks=1:halt_on_error=1:abort_on_error=0",
           "UBSAN_OPTIONS": "halt_on_error=1:print_stacktrace=1",
           "LSAN_OPTIONS": "report_objects=0"}
SAN_DROP = re.compile(r"^(ASAN|LSAN|UBSAN|TSAN|MSAN|HWASAN)_(OPTIONS|SYMBOLIZER_PATH)$")
SAN_REPORT = re.compile(r"ERROR: (?:Address|Leak|Memory|Thread)Sanitizer"
                        r"|WARNING: ThreadSanitizer"
                        r"|SUMMARY: (?:Address|Leak|UndefinedBehavior|Memory|Thread)Sanitizer"
                        r"|runtime error: ")

# Values the gate asserts about the frozen canonical sweep (root-verified).
SWEEP_EXPECT = {
    "functions": 13226,
    "verdicts": {"pass": 13121, "pass-prefix": 87, "inconclusive": 16, "fail": 2},
    "seeds": {"pass": 26016, "pass-prefix": 368, "inconclusive": 65, "fail": 3},
    "inputs": 19,
    "lifter_path": "tools/recomp/pcodelift.py",
    "lifter_sha256": "e61e47185bfe4f1163ffc53cce90251f3d2d111b8f24fc7ff1ed4c20a89fcd42",
    "runtime_lifter_hash": "462a5c01e516",
    "dt013": 0x429440,
    "fail_entries": {0x584cd0, 0x67d050},
    "changed_vs_old": [0x429440],
}

# The strict audit must see every lane, and the boot lane's 14 adapters.
AUDIT_LANES = ["kernel32_memory", "kernel32_process", "kernel32_files", "kernel32_sync",
               "kernel32_text", "kernel32_boot", "advapi", "user32", "gdi32", "misc",
               "audio_stubs", "socket_stubs"]
AUDIT_LANE_ROWS = {"kernel32_boot": 14}


def pinned_env(base: dict[str, str] | None = None) -> dict[str, str]:
    env = {k: v for k, v in (os.environ if base is None else base).items() if not SAN_DROP.match(k)}
    env.update(SAN_ENV)
    env["PYTHONDONTWRITEBYTECODE"] = "1"
    env["D2R_ADAPTER_ACCEPTANCE_OUT"] = str(OUT / "auditor_scratch")
    return env


# --------------------------------------------------------------------------- #
# fingerprinting
# --------------------------------------------------------------------------- #
def expand(paths: list[Path]) -> list[Path]:
    files: set[Path] = set()
    walked, total = 0, 0
    for p in paths:
        p = Path(p)
        if p.is_dir():
            # Bounded authored-source envelopes, never a repository-wide walk.
            # Unexpected vendor/ignored trees require explicit provenance,
            # rather than silently skipping potential dependencies.
            for base, dirs, names in os.walk(p, followlinks=False):
                dirs[:] = [n for n in dirs if n != "__pycache__"]
                walked += len(dirs) + len(names)
                if walked > 8192:
                    raise ValueError("incomplete provenance: directory entry budget exceeded")
                for n in dirs:
                    if n in {".git", "build", "priv", "vendor", "node_modules", ".venv", "venv"} or (Path(base) / n).is_symlink():
                        raise ValueError(f"incomplete provenance: unreviewed source subtree {Path(base) / n}")
                for n in names:
                    q = Path(base) / n
                    if q.is_symlink() or not q.is_file():
                        raise ValueError(f"incomplete provenance: non-regular source {q}")
                    size = q.stat().st_size
                    total += size
                    if size > 8 * 1024 * 1024 or total > 64 * 1024 * 1024:
                        raise ValueError("incomplete provenance: source byte budget exceeded")
                    files.add(q)
        else:
            files.add(p)  # missing files are hashed as "absent"
    return sorted(files)


def fingerprint(paths: list[Path]) -> str:
    h = hashlib.sha256()
    for p in expand(paths):
        h.update(str(p).encode() + b"\0")
        if p.is_file():
            with open(p, "rb") as f:
                for block in iter(lambda: f.read(1 << 22), b""):
                    h.update(block)
        else:
            h.update(b"<absent>")
        h.update(b"\0")
    return h.hexdigest()[:16]


def sha256_file(p: Path) -> str:
    h = hashlib.sha256()
    with open(p, "rb") as f:
        for block in iter(lambda: f.read(1 << 22), b""):
            h.update(block)
    return h.hexdigest()


def area_snapshot() -> dict:
    areas = {a: fingerprint([ROOT / a]) for a in AREAS}
    # Non-recursive: never descend into tools' ignored SDK/vendor trees.
    scripts = list((ROOT / "tools").glob("*.py"))
    if len(scripts) > 256 or any(p.is_symlink() or p.stat().st_size > 2 * 1024 * 1024 for p in scripts):
        raise ValueError("incomplete Python provenance: top-level tools source budget exceeded")
    areas["tools/*.py"] = fingerprint(scripts)
    return areas


# Reviewed route, not a general optional-import exception. Any source change
# requires independent review and a new digest, even when AST behavior agrees.
SHIFT_SCRIPT = "tools/recomp/test_shift_flags.py"
SHIFT_REFERENCE_SHA256 = "d0c795de08d5bae40ab4d9b3e4d2358e5606badc959d5ce5fc258b3b425a0507"
SHIFT_REFERENCE_ARGV = (SHIFT_SCRIPT,)


def shift_reference_imports(script: Path, argv: list[str], tree: ast.AST) -> set[int]:
    """Prove the two exact import sites unreachable for the pinned invocation.

    Native execution is deliberately unsupported until same-process library
    attestation exists. A separate package inspection is not oracle evidence.
    """
    if script != ROOT / SHIFT_SCRIPT or tuple(argv) != SHIFT_REFERENCE_ARGV:
        raise ValueError("unsupported shift provenance: exact reference argv required; "
                         "--unicorn needs same-process native-library attestation")
    if sha256_file(script) != SHIFT_REFERENCE_SHA256:
        raise ValueError("shift provenance: reviewed script digest changed")
    functions = [n for n in tree.body if isinstance(n, ast.FunctionDef) and n.name == "unicorn_check"]
    if len(functions) != 1:
        raise ValueError("shift provenance: oracle function binding changed")
    imports = [n for n in ast.walk(tree) if isinstance(n, (ast.Import, ast.ImportFrom))
               and ((isinstance(n, ast.Import) and any(a.name == "unicorn" for a in n.names))
                    or (isinstance(n, ast.ImportFrom) and n.module == "unicorn"))]
    expected = [ast.parse("import unicorn").body[0],
                ast.parse("from unicorn import x86_const as x").body[0]]
    if [ast.dump(n) for n in imports] != [ast.dump(n) for n in expected] or any(
            n not in list(ast.walk(functions[0])) for n in imports):
        raise ValueError("shift provenance: conditional import sites changed")
    calls = [n for n in ast.walk(tree) if isinstance(n, ast.IfExp)
             and ast.dump(n) == ast.dump(ast.parse(
                 "unicorn_check(fixtures, cases) if args.unicorn else None", mode="eval").body)]
    refs = [n for n in ast.walk(tree) if isinstance(n, ast.Name) and n.id == "unicorn_check"]
    if len(calls) != 1 or len(refs) != 1:
        raise ValueError("shift provenance: conditional call binding changed")
    # The digest also binds argparse's store_true/default False and the sole
    # parse_args/main entry path. No other import nodes are exempted.
    return {id(n) for n in imports}


def python_dependencies(script: Path, deadline: float, argv: list[str] | None = None) -> list[Path]:
    """Conservative static closure, without importing or executing test code.

    Search only authored import roots used by this catalogue. Stdlib belongs
    to the recorded Python environment. Unresolved imports
    and dynamic execution are incomplete provenance, not a successful scan.
    This is not a proof about arbitrary Python: subprocess/generated code and
    data reads still need the catalogue's explicit source/data envelopes.
    """
    roots = [ROOT / "tools", ROOT / "tools/recomp", ROOT / T4, ROOT / G1]
    todo, seen = [script], set()
    total = 0
    while todo:
        if time.monotonic() > deadline:
            raise RuntimeError("Python provenance scan exceeded check budget")
        path = todo.pop()
        if path in seen:
            continue
        if path.is_symlink() or not path.is_file() or ROOT.resolve() not in path.resolve().parents:
            raise ValueError(f"incomplete Python provenance: missing/escaping source {path}")
        size = path.stat().st_size
        total += size
        if size > 2 * 1024 * 1024 or total > 16 * 1024 * 1024 or len(seen) >= 256:
            raise ValueError("incomplete Python provenance: source budget exceeded")
        seen.add(path)
        tree = ast.parse(path.read_text(), filename=str(path))
        excluded = (shift_reference_imports(path, argv, tree)
                    if path == script == ROOT / SHIFT_SCRIPT and argv is not None else set())
        aliases = {a.asname: a.name for n in ast.walk(tree) if isinstance(n, ast.ImportFrom)
                   for a in n.names if a.asname}
        for node in ast.walk(tree):
            if id(node) in excluded:
                continue
            if isinstance(node, ast.Call):
                name = (node.func.id if isinstance(node.func, ast.Name) else
                        node.func.attr if isinstance(node.func, ast.Attribute) else "")
                if aliases.get(name, name) in {"__import__", "import_module", "spec_from_file_location",
                            "SourceFileLoader", "run_path", "run_module", "exec", "eval"}:
                    raise ValueError(f"incomplete Python provenance: dynamic loading {path}:{node.lineno}")
            search = [path.parent, *roots]
            relative = isinstance(node, ast.ImportFrom) and node.level
            if isinstance(node, ast.Import):
                modules = [a.name for a in node.names]
            elif isinstance(node, ast.ImportFrom):
                if relative:
                    base = path.parent
                    for _ in range(node.level - 1):
                        base = base.parent
                    if ROOT not in base.parents:
                        raise ValueError(f"incomplete Python provenance: escaping relative import {path}")
                    search = [base]
                modules = [node.module] if node.module else [a.name for a in node.names]
            else:
                continue
            for module in modules:
                # Resolve local candidates before stdlib to detect shadowing.
                candidates = []
                for base in search:
                    target = base.joinpath(*module.split("."))
                    candidates += [p for p in (target.with_suffix(".py"), target / "__init__.py")
                                   if p.is_file()]
                if candidates:
                    # Hash all candidates if search order is ambiguous.
                    todo.extend(candidates)
                    for candidate in candidates:
                        # Importing a.b executes package initializers too.
                        parent = candidate.parent
                        while parent not in [*search, *roots, ROOT]:
                            init = parent / "__init__.py"
                            if init.is_file():
                                todo.append(init)
                            parent = parent.parent
                        if isinstance(node, ast.ImportFrom):
                            for alias in node.names:
                                sub = candidate.parent / (alias.name + ".py")
                                pkg = candidate.parent / alias.name / "__init__.py"
                                if candidate.name == "__init__.py":
                                    todo.extend(p for p in (sub, pkg) if p.is_file())
                elif relative or module.split(".")[0] not in sys.stdlib_module_names:
                    raise ValueError(f"incomplete Python provenance: unresolved {module!r} in {path}")
    return sorted(seen)


# --------------------------------------------------------------------------- #
# process execution
# --------------------------------------------------------------------------- #
class Result:
    def __init__(self, name: str, tag: str):
        self.name, self.tag = name, tag
        self.status = "PENDING"
        self.fingerprint = ""
        self.context = "stable"
        self.seconds = 0.0
        self.findings: list[str] = []
        self.stdout_tail = ""
        self.stderr_tail = ""
        self.inputs = 0

    def as_dict(self) -> dict:
        return {k: getattr(self, k) for k in ("name", "tag", "status", "fingerprint", "context",
                                              "inputs", "seconds", "findings", "stdout_tail",
                                              "stderr_tail")}


class Run:
    """Outcome of one subprocess step."""
    def __init__(self, status: str, rc: int | None, out: str, err: str, secs: float, note: str = ""):
        self.status, self.rc, self.out, self.err, self.secs, self.note = status, rc, out, err, secs, note


def _group_alive(pgid: int) -> bool:
    try:
        os.killpg(pgid, 0)
    except ProcessLookupError:
        return False
    except PermissionError:
        return True
    return True


def run_cmd(cmd: list[str], deadline: float, log: Path | None, *, env: dict[str, str] | None = None,
            cwd: Path = ROOT) -> Run:
    """Run `cmd` in a new session, bounded by the absolute monotonic
    `deadline`. Timeout and leftovers kill exactly this process group."""
    t0 = time.monotonic()
    budget = deadline - t0
    if budget <= 0:
        r = Run("TIMEOUT", None, "", "", 0.0, "check budget exhausted before this step started")
    else:
        p = subprocess.Popen(cmd, cwd=cwd, env=env if env is not None else pinned_env(),
                             stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                             start_new_session=True)
        note = ""
        try:
            out_b, err_b = p.communicate(timeout=budget)
            status = "PASS" if p.returncode == 0 else "FAIL"
            if _group_alive(p.pid):
                os.killpg(p.pid, signal.SIGKILL)
                status = "FAIL"
                note = "processes were left running in the check's process group (killed)"
        except subprocess.TimeoutExpired:
            os.killpg(p.pid, signal.SIGKILL)
            status, note = "TIMEOUT", f"timed out after {budget:.1f}s; process group {p.pid} killed"
            try:
                out_b, err_b = p.communicate(timeout=10)
            except subprocess.TimeoutExpired:  # a process outside the group holds our pipes
                p.kill()
                out_b, err_b = b"", b""
                note += "; output pipes held by an escaped process"
        r = Run(status, p.returncode, out_b.decode(errors="replace"), err_b.decode(errors="replace"),
                time.monotonic() - t0, note)
    if log is not None:
        log.parent.mkdir(parents=True, exist_ok=True)
        log.write_text(f"$ {shlex.join(cmd)}\nstatus={r.status} rc={r.rc} {r.note}\n"
                       f"--- stdout ---\n{r.out}\n--- stderr ---\n{r.err}\n")
    return r


def sanitizer_hits(text: str) -> list[str]:
    return [ln.strip()[:200] for ln in text.splitlines() if SAN_REPORT.search(ln)]


def _tail(s: str, n: int = 400) -> str:
    return s[-n:].strip() if s else ""


def apply_run(res: Result, r: Run, *, python_unittest: bool = False) -> None:
    """Classify a test-run step. A zero exit is necessary, never sufficient."""
    res.status = r.status
    res.seconds += r.secs
    res.stdout_tail, res.stderr_tail = _tail(r.out), _tail(r.err)
    if r.note:
        res.findings.append(r.note)
    if r.status == "FAIL" and r.rc is not None and r.rc != 0:
        res.findings.append(f"exit code {r.rc}")
    hits = sanitizer_hits(r.out + "\n" + r.err)
    if hits:
        if res.status == "PASS":
            res.status = "FAIL"
        res.findings.append(f"sanitizer report in output (rc={r.rc}): {hits[0]}")
    if python_unittest and res.status == "PASS":
        both = r.out + "\n" + r.err
        n = sum(int(m) for summary in re.findall(r"(?m)^(?:OK|FAILED) \(([^)]*)\)", both)
                for m in re.findall(r"skipped=(\d+)", summary))
        if n:
            res.status = "SKIP"
            res.findings.append(f"{n} unittest case(s) skipped; a skip is not a pass")
        if re.search(r"^Ran 0 tests", both, re.M):
            res.status = "FAIL"
            res.findings.append("unittest ran 0 tests")


# --------------------------------------------------------------------------- #
# check bodies
# --------------------------------------------------------------------------- #
STATE: dict = {"binaries": {}}   # per-run: binary name -> (path, sha256), only after PASS


def c_inputs(spec: dict, deadline: float) -> list[Path]:
    """Sources + the headers `cc -MM` actually resolves + generator/catalogue."""
    paths = [ROOT / s for s in spec["srcs"]]
    cmd = [*CC, "-MM", "-std=c11", "-Iruntime/include", *spec.get("inc", []), *spec["srcs"]]
    r = run_cmd(cmd, min(deadline, time.monotonic() + 60), None)
    if r.status == "PASS":
        for tok in r.out.replace("\\\n", " ").split():
            if not tok.endswith(":"):
                paths.append((ROOT / tok).resolve())
    else:   # unresolvable includes: hash every header area wholesale
        paths += [ROOT / "runtime/include", ROOT / "platform/host"]
    if spec.get("gen") == "contracts":
        paths += [ROOT / "tools/recomp", ROOT / CATALOGUE]
    return paths


def compile_and_run(res: Result, name: str, spec: dict, sanitize: bool, deadline: float,
                    env_base: dict[str, str] | None = None) -> None:
    binp = LOGS / (name + ("_asan" if sanitize else ""))
    blog = LOGS / (binp.name + ".build.log")
    for stale in (binp, blog):
        stale.unlink(missing_ok=True)
    STATE["binaries"].pop(binp.name, None)
    srcs = list(spec["srcs"])
    if spec.get("gen") == "contracts":
        gen = OUT / "generated" / binp.name / "contracts.c"
        gen.parent.mkdir(parents=True, exist_ok=True)
        gen.unlink(missing_ok=True)
        g = run_cmd([sys.executable, "-c", 'import sys; sys.path.insert(0, "tools/recomp"); '
                     'import build_game; sys.stdout.write(build_game.emit_contracts())'],
                    deadline, LOGS / (binp.name + ".gen.log"), env=pinned_env(env_base))
        if g.status != "PASS":
            res.status = g.status
            res.seconds += g.secs
            res.findings.append(f"contracts.c generation {g.status}: {_tail(g.err, 200)}")
            return
        gen.write_text(g.out)
        srcs.append(str(gen))
    cflags = [*BASE_CFLAGS, "-O1" if sanitize else "-O0", *spec.get("cflags", []), *spec.get("inc", [])]
    if sanitize:
        cflags += SAN_FLAGS
    ld = list(spec.get("ld", []))
    if spec.get("sdl"):
        pc = run_cmd(["pkg-config", "--cflags", "--libs", "sdl3"], deadline, None)
        if pc.status != "PASS":
            res.status = "TIMEOUT" if pc.status == "TIMEOUT" else "SKIP"
            res.findings.append("pkg-config sdl3 unavailable: test not run (not a pass)")
            return
        flags = pc.out.split()
        cflags += [f for f in flags if not f.startswith(("-l", "-L"))]
        ld += [f for f in flags if f.startswith(("-l", "-L"))]
    b = run_cmd([*spec.get("cc", CC), *cflags, "-o", str(binp), *srcs, *ld], deadline, blog,
                env=pinned_env(env_base))
    res.seconds += b.secs
    if b.status != "PASS":
        res.status = b.status
        res.stderr_tail = _tail(b.err)
        res.findings.append(f"build {b.status}" + (f": {b.note}" if b.note else "") + f" (see {blog.name})")
        return
    if not binp.is_file():
        res.status = "FAIL"
        res.findings.append("compiler exited 0 but produced no binary")
        return
    cmd = [str(binp)]
    if spec.get("arg") == "sandbox":
        sb = LOGS / (binp.name + "_sandbox")
        sb.mkdir(parents=True, exist_ok=True)
        cmd.append(str(sb))
    r = run_cmd(cmd, deadline, LOGS / (binp.name + ".run.log"), env=pinned_env(env_base))
    seconds = res.seconds
    apply_run(res, r)
    res.seconds = seconds + r.secs
    if res.status == "PASS":
        STATE["binaries"][binp.name] = (binp, sha256_file(binp))


def run_python(res: Result, spec: dict, deadline: float) -> None:
    argv = [sys.executable]
    if spec["argv"] and spec["argv"][0] == SHIFT_SCRIPT:
        script = ROOT / SHIFT_SCRIPT
        shift_reference_imports(script, spec["argv"], ast.parse(script.read_text()))
        argv += ["-I", "-B"]
        res.findings.append("source-bound reference-model route; Unicorn not requested, "
                            "no actual-instruction oracle evidence")
    for a in spec["argv"]:
        if a.startswith("@BIN:"):
            entry = STATE["binaries"].get(a[5:])
            if entry is None or not entry[0].is_file() or sha256_file(entry[0]) != entry[1]:
                res.status = "PENDING"
                res.findings.append(f"binary {a[5:]} was not built and passed in this run "
                                    "(stale binaries are never consumed)")
                return
            a = str(entry[0])
        argv.append(a.replace("@LOGS", str(LOGS)))
    r = run_cmd(argv, deadline, LOGS / (res.name + ".log"))
    apply_run(res, r, python_unittest=True)


# Inspection only. Linux file-backed mappings include the actual loader choice
# and its loaded dependencies; package version/ctypes search names are not proof.
# Never use this preflight as authorization to execute --unicorn in another PID.
ORACLE_IDENTITY_PROBE = r'''
import hashlib, json, os, sys
from pathlib import Path
if sys.platform != "linux":
    raise RuntimeError("unsupported native identity platform: need loaded-image attestation")
files = {}
total = 0
def record(path):
    global total
    p = Path(path).resolve(strict=True)
    if str(p) in files:
        return
    st = p.stat()
    total += st.st_size
    if not p.is_file() or st.st_size > 128 * 1024 * 1024 or total > 256 * 1024 * 1024 or len(files) >= 2048:
        raise RuntimeError("native provenance file budget exceeded")
    h = hashlib.sha256()
    with p.open("rb") as f:
        for block in iter(lambda: f.read(1024 * 1024), b""):
            h.update(block)
    after = p.stat()
    if any(getattr(after, k) != getattr(st, k) for k in
           ("st_dev", "st_ino", "st_size", "st_mtime_ns", "st_ctime_ns")):
        raise RuntimeError("native provenance changed during hashing")
    files[str(p)] = h.hexdigest()
record(sys.executable)
config = Path(sys.prefix) / "pyvenv.cfg"
if config.exists():
    record(config)
import unicorn
from unicorn import x86_const
package = Path(unicorn.__file__).resolve().parent
# Hash source and native payload, excluding unused bytecode (the probe uses -B;
# bytecode is recorded separately if present, to detect pre-existing cache drift).
entries = []
for entry in package.rglob("*"):
    entries.append(entry)
    if len(entries) > 2048:
        raise RuntimeError("native provenance package entry budget exceeded")
for p in sorted(entries):
    if p.is_symlink():
        raise RuntimeError("unsupported package symlink")
    if p.is_file():
        record(p)
for module in list(sys.modules.values()):
    path = getattr(module, "__file__", None)
    if path and Path(path).is_file():
        record(path)
mapped = set()
constraints = []
for line in Path("/proc/self/maps").read_text().splitlines():
    fields = line.split(None, 5)
    if len(fields) < 6 or not fields[5].startswith("/"):
        continue
    path = fields[5]
    if path.endswith(" (deleted)"):
        raise RuntimeError("deleted loaded image")
    st = Path(path).stat()
    major, minor = (int(x, 16) for x in fields[3].split(":"))
    if st.st_ino != int(fields[4]) or (os.major(st.st_dev), os.minor(st.st_dev)) != (major, minor):
        item = {"path": path, "mapping_device": fields[3], "mapping_inode": int(fields[4]),
                "stat_device": [os.major(st.st_dev), os.minor(st.st_dev)], "stat_inode": st.st_ino}
        if item not in constraints:
            constraints.append(item)
    mapped.add(str(Path(path).resolve()))
    record(path)
native = sorted(p for p in mapped if Path(p).name.startswith("libunicorn.so"))
if len(native) != 1:
    raise RuntimeError("absent/ambiguous loaded Unicorn native image")
print(json.dumps({"schema": 1, "scope": "inspection-only; no oracle execution",
    "executable": sys.executable, "prefix": sys.prefix, "base_prefix": sys.base_prefix,
    "python": sys.version, "sys_path": sys.path, "package": str(package),
    "native": native, "mapped": sorted(mapped), "files": files,
    "unsupported_mappings": constraints,
    "environment_sha256": hashlib.sha256(json.dumps(dict(os.environ), sort_keys=True).encode()).hexdigest()}, sort_keys=True))
if constraints:
    print("unsupported loaded-image identity: mapping device/inode differs from stat", file=sys.stderr)
    raise SystemExit(1)
'''


def inspect_oracle_identity(interpreter: Path, deadline: float, expected: dict | None = None) -> dict:
    """Bounded actual package/load inspection; raises on missing/change/unsupported.

    expected is an independently retained inspection, not a version string.
    No acceptance route consumes this result: same-process execution and lazy
    native loads are not yet attested by the owned shift script.
    """
    r = run_cmd([str(interpreter), "-I", "-B", "-c", ORACLE_IDENTITY_PROBE], deadline, None)
    if r.status != "PASS" or r.err.strip():
        raise ValueError("incomplete native provenance inspection: " + r.status + " " + _tail(r.err))
    identity = json.loads(r.out)
    if identity.get("schema") != 1 or not identity.get("native") or not identity.get("files"):
        raise ValueError("incomplete native provenance manifest")
    if expected is not None and identity != expected:
        raise ValueError("native provenance changed since retained inspection")
    return identity


def audit_strict(res: Result, deadline: float) -> None:
    outdir = OUT / "audit"
    r = run_cmd([sys.executable, "tools/recomp/test_adapter_contracts.py", "audit", "--strict-pending",
                 "--outdir", str(outdir)], deadline, LOGS / "audit_strict.log")
    apply_run(res, r)
    report = outdir / "report.json"
    if r.status == "TIMEOUT":
        return
    if not report.is_file():
        res.status = "FAIL"
        res.findings.append("auditor wrote no report.json")
        return
    rep = json.loads(report.read_text())
    lanes = rep.get("lanes", {})
    missing = [ln for ln in AUDIT_LANES if ln not in lanes]
    if missing:
        res.status = "FAIL"
        res.findings.append(f"auditor does not cover lane(s) {missing}")
    rows = Counter(x["lane"] for x in rep.get("registrations", []))
    for lane, want in AUDIT_LANE_ROWS.items():
        if rows.get(lane, 0) != want:
            res.status = "FAIL"
            res.findings.append(f"lane {lane} registered {rows.get(lane, 0)} imports, expected {want}")
    res.findings.append("lanes: " + ", ".join(f"{k}={v['status']}" for k, v in lanes.items()))
    res.findings.append(f"summary {rep.get('summary')}; registrations per lane {dict(sorted(rows.items()))}")
    warns = Counter(f["code"] for f in rep.get("findings", []) if f["severity"] == "warn")
    if warns:
        res.findings.append(f"warnings (not defects, still open): {dict(warns)}")
    inv = rep.get("inventory")
    if inv:
        res.findings.append(f"inventory: {inv.get('declared')} declared over {len(inv.get('lanes', []))} lanes")


def crosscheck_sweep(res: Result, deadline: float, sweep: Path | None = None, old: Path | None = None,
                     expect: dict | None = None, root: Path | None = None) -> None:
    """Read-only verification of the frozen post-DT-013 canonical sweep."""
    sweep, old = sweep or SWEEP_DIR, old or OLD_SWEEP_DIR
    expect, root = expect or SWEEP_EXPECT, root or ROOT
    res.status = "PASS"

    def fail(msg: str, status: str = "FAIL") -> None:
        res.status = status
        res.findings.append(msg)

    need = ["report.json", "inputs_start.sha256", "inputs_end.sha256", "report_sha256.txt"]
    missing = [n for n in need if not (sweep / n).is_file()]
    if missing:
        return fail(f"sweep artifacts absent: {missing} (this driver never launches the sweep)", "PENDING")
    # 1. provenance: report_sha256.txt pins report.json (and the pre-fix report)
    claims = {}
    for line in (sweep / "report_sha256.txt").read_text().splitlines():
        parts = line.split()
        if len(parts) == 2:
            claims[(root / parts[1]).resolve()] = parts[0]
    rep_path = (sweep / "report.json").resolve()
    if claims.get(rep_path) != sha256_file(rep_path):
        return fail("report.json sha256 does not match report_sha256.txt")

    # 2. frozen inputs: identical start vs end, the cited count, still current
    def parse(p: Path) -> tuple[list[str], list[tuple[str, str]]]:
        head, files = [], []
        for ln in p.read_text().splitlines():
            m = re.fullmatch(r"([0-9a-f]{64})  (\S+)", ln)
            if m:
                files.append((m[1], m[2]))
            else:
                head.append(ln)
        return head, files
    h0, f0 = parse(sweep / "inputs_start.sha256")
    h1, f1 = parse(sweep / "inputs_end.sha256")
    if f0 != f1 or len(f0) != expect["inputs"]:
        return fail(f"sweep input hashes differ start vs end or count {len(f0)}/{len(f1)} "
                    f"!= {expect['inputs']}")
    res.findings.append(f"{len(f0)} canonical inputs hash-identical start vs end; headers "
                        f"start={h0[:2]} end={h1[:2]}")
    swept = dict((path, digest) for digest, path in f0)
    if swept.get(expect["lifter_path"]) != expect["lifter_sha256"]:
        return fail(f"swept {expect['lifter_path']} sha256 {swept.get(expect['lifter_path'])} != cited "
                    f"{expect['lifter_sha256']}")
    stale = []
    for digest, rel in f0:
        if time.monotonic() > deadline:
            return fail("budget exhausted while hashing sweep inputs", "TIMEOUT")
        p = root / rel
        if not p.is_file() or sha256_file(p) != digest:
            stale.append(rel)
    if stale:
        return fail(f"the frozen sweep no longer describes this tree; changed/missing inputs {stale}: "
                    "rerun the sweep before citing it", "PENDING")
    res.findings.append(f"all {len(f0)} inputs match the current tree (lifter {expect['lifter_sha256'][:12]})")
    # 3. report content
    rep = json.loads(rep_path.read_text())
    meta, fns = rep["meta"], rep["functions"]
    if meta.get("funcs") != "all" or len(fns) != expect["functions"]:
        return fail(f"function entries {len(fns)} (funcs={meta.get('funcs')}) != {expect['functions']}")
    if meta.get("lifter_hash") != expect["runtime_lifter_hash"] or meta.get("inputs_stable") is not True:
        return fail(f"meta lifter_hash={meta.get('lifter_hash')} inputs_stable={meta.get('inputs_stable')}")
    verdicts = dict(Counter(f["verdict"] for f in fns))
    if verdicts != expect["verdicts"]:
        return fail(f"function verdicts {verdicts} != cited {expect['verdicts']}")
    seeds = dict(Counter(s["outcome"] for f in fns for s in f["seeds"].values()))
    if seeds != expect["seeds"]:
        return fail(f"seed outcomes {seeds} != cited {expect['seeds']}")
    by_entry = {f["entry"]: f for f in fns}
    dt = by_entry.get(expect["dt013"])
    if not dt or not {s["outcome"] for s in dt["seeds"].values()} <= {"pass", "pass-prefix"}:
        return fail(f"DT-013 {expect['dt013']:#x} is not pass/pass-prefix on every seed")
    fails = {f["entry"] for f in fns if f["verdict"] == "fail"}
    if fails != expect["fail_entries"]:
        return fail(f"failing functions {sorted(map(hex, fails))} != {sorted(map(hex, expect['fail_entries']))}")
    res.findings.append(f"function verdicts {verdicts}; seed outcomes {seeds}; DT-013 "
                        f"{expect['dt013']:#x} pass/prefix; fails {sorted(map(hex, fails))}")
    # 4. scope: exactly the DT-013 function differs from the pre-fix sweep
    old_rep = old / "report.json"
    if not old_rep.is_file():
        return fail(f"pre-fix sweep {old_rep} absent: the one-function scope claim is unverified", "PENDING")
    if claims.get(old_rep.resolve()) != sha256_file(old_rep):
        return fail("pre-fix report.json sha256 does not match report_sha256.txt")
    prev = {f["entry"]: f for f in json.loads(old_rep.read_text())["functions"]}
    changed = sorted(e for e, f in by_entry.items()
                     if e not in prev or json.dumps(prev[e].get("seeds"), sort_keys=True)
                     != json.dumps(f.get("seeds"), sort_keys=True))
    changed += sorted(e for e in prev if e not in by_entry)
    if changed != expect["changed_vs_old"]:
        return fail(f"entries differing from the pre-fix sweep {list(map(hex, changed))} != "
                    f"{list(map(hex, expect['changed_vs_old']))}")
    res.findings.append(f"old-vs-new: exactly {list(map(hex, changed))} changed; scope = isolated-body "
                        "seeded agreement against Unicorn, not game boot")


def pending_check(reason: str) -> Callable:
    def go(res: Result, deadline: float) -> None:
        res.status = "PENDING"
        res.findings.append(reason)
    return go


# --------------------------------------------------------------------------- #
# catalog
# --------------------------------------------------------------------------- #
def catalog() -> list[dict]:
    checks: list[dict] = []

    def add(name, tag, fn, timeout, inputs, depends=(), scratch=()):
        checks.append({"name": name, "tag": tag, "fn": fn, "timeout": timeout, "inputs": inputs,
                       "depends": list(depends), "scratch": list(scratch)})

    py_common = [ROOT / "tools/recomp", ROOT / "runtime", ROOT / "platform", ROOT / "metadata"]
    add("audit_strict", "audit", audit_strict, 1200,
        lambda d: [*py_common, ROOT / "tests/claude_wave4/adapter_acceptance_fixtures/harness"])
    add("auditor_selftest", "audit",
        lambda res, d: run_python(res, {"argv": ["tools/recomp/test_adapter_contracts.py"]}, d), 900,
        lambda d: [*py_common, ROOT / "tests/claude_wave4/adapter_acceptance_fixtures"])

    for lane, spec in C_TESTS.items():
        tag = spec.get("tag") or ("platform" if any(s.startswith("platform/") for s in spec["srcs"])
                                  else "adapters")
        for san in (False, True):
            add(f"c_{lane}" + ("_asan" if san else ""), "sanitizer" if san and tag != "glm" else tag,
                (lambda lane, spec, san: lambda res, d: compile_and_run(res, lane, spec, san, d))(lane, spec, san),
                420 if san else 300, (lambda spec: lambda d: c_inputs(spec, d))(spec),
                scratch=[])

    for name, spec in PY_TESTS.items():
        script = ROOT / spec["argv"][0]
        add(name, spec.get("tag", "python"),
            (lambda spec: lambda res, d: run_python(res, spec, d))(spec), spec["timeout"],
            (lambda script, spec: lambda d: [script.parent, *py_common,
                                            *python_dependencies(script, d, spec["argv"]),
                                            *(ROOT / p for p in spec.get("data", []))])(script, spec),
            depends=spec.get("depends", ()), scratch=spec.get("scratch", ()))

    for rel, why in GLM_IN_FLIGHT.items():
        add("pending_" + Path(rel).stem, "glm", pending_check(f"{rel}: {why}; not run, not a pass"), 1,
            lambda d, rel=rel: [ROOT / rel])
    known = {s for spec in C_TESTS.values() for s in spec["srcs"]}
    known |= {spec["argv"][0] for spec in PY_TESTS.values()} | set(GLM_IN_FLIGHT) | GLM_NOT_TESTS
    for p in sorted((ROOT / G1).glob("*")):
        rel = p.relative_to(ROOT).as_posix()
        if p.is_file() and p.suffix in (".c", ".py") and rel not in known:
            add("uncatalogued_" + p.stem, "glm",
                pending_check(f"{rel} is not in this gate's catalogue; add it (or list it in-flight)"),
                1, lambda d, p=p: [p])

    add("canonical_sweep_crosscheck", "sweep", crosscheck_sweep, 300, sweep_inputs)
    add("repo_guard_tree", "guard",
        lambda res, d: apply_run(res, run_cmd([sys.executable, "tools/repo_guard.py", "tree"], d,
                                              LOGS / "repo_guard.log")),
        120, lambda d: [ROOT / "tools/repo_guard.py"])
    return checks


def sweep_inputs(deadline: float, sweep: Path | None = None, root: Path | None = None) -> list[Path]:
    sweep, root = sweep or SWEEP_DIR, root or ROOT
    paths = [sweep / n for n in ("report.json", "report_sha256.txt", "inputs_start.sha256",
                                 "inputs_end.sha256")] + [OLD_SWEEP_DIR / "report.json"]
    start = sweep / "inputs_start.sha256"
    if start.is_file():
        paths += [root / m[1] for m in re.finditer(r"(?m)^[0-9a-f]{64}  (\S+)$", start.read_text())]
    return paths


# --------------------------------------------------------------------------- #
# negative controls (exercise the real runner paths; each must be classified)
# --------------------------------------------------------------------------- #
def _write(rel: str, text: str) -> Path:
    p = OUT / "negctl" / rel
    p.parent.mkdir(parents=True, exist_ok=True)
    p.write_text(text)
    return p


def _pid_gone(pid: int, grace: float = 2.0) -> bool:
    """Bounded wait (no polling loop beyond `grace`) for a killed pid to exit."""
    end = time.monotonic() + grace
    while _pid_alive(pid):
        if time.monotonic() > end:
            return False
        time.sleep(0.02)
    return True


def _pid_alive(pid: int) -> bool:
    try:
        os.kill(pid, 0)
    except ProcessLookupError:
        return False
    try:   # a zombie still answers kill(0); it no longer runs
        return Path(f"/proc/{pid}/stat").read_text().split(")")[-1].split()[0] != "Z"
    except OSError:
        return True


def _control(res: Result, ok: bool, why: str) -> None:
    res.status = "CONTROL-OK" if ok else "CONTROL-VIOLATION"
    res.findings.append(why)


def _sub(name: str) -> Result:
    return Result(name, "negative-control")


def neg_exit_fail(res: Result, d: float) -> None:
    sub = _sub("x")
    apply_run(sub, run_cmd([sys.executable, "-c", "import sys; sys.exit(3)"], d, LOGS / "neg_exit.log"))
    _control(res, sub.status == "FAIL", f"exit-3 command -> {sub.status} (want FAIL)")


def neg_timeout_kills_group(res: Result, d: float) -> None:
    pidf = _write("grandchild.pid", "")
    script = f"import subprocess,time; p=subprocess.Popen(['sleep','60']); open({str(pidf)!r},'w').write(str(p.pid)); time.sleep(60)"
    r = run_cmd([sys.executable, "-c", script], time.monotonic() + 2.0, LOGS / "neg_timeout.log")
    gpid = int(pidf.read_text() or 0)
    alive = gpid and not _pid_gone(gpid)
    _control(res, r.status == "TIMEOUT" and gpid > 0 and not alive,
             f"sleeping child+grandchild -> {r.status} (want TIMEOUT); grandchild {gpid} alive={bool(alive)}")


def neg_leftover_process(res: Result, d: float) -> None:
    pidf = _write("leftover.pid", "")
    script = (f"import subprocess; p=subprocess.Popen(['sleep','60'], stdout=subprocess.DEVNULL, "
              f"stderr=subprocess.DEVNULL); open({str(pidf)!r},'w').write(str(p.pid))")
    sub = _sub("x")
    apply_run(sub, run_cmd([sys.executable, "-c", script], d, LOGS / "neg_leftover.log"))
    gpid = int(pidf.read_text() or 0)
    alive = gpid and not _pid_gone(gpid)
    _control(res, sub.status == "FAIL" and gpid > 0 and not alive,
             f"exit 0 leaving a background process -> {sub.status} (want FAIL); leftover alive={bool(alive)}")


HOSTILE_ENV = {**os.environ, "ASAN_OPTIONS": "detect_leaks=0:halt_on_error=0",
               "LSAN_OPTIONS": "suppressions=/dev/null:detect_leaks=0",
               "UBSAN_OPTIONS": "halt_on_error=0:silence_unsigned_overflow=1"}


def _neg_c(res: Result, d: float, name: str, src: str, want: str, sanitize: bool, *,
           env_base: dict | None = None, cc: list[str] | None = None, deadline: float | None = None,
           pre_binary: bool = False, need: str = "") -> None:
    path = _write(name + ".c", src)
    spec = {"srcs": [str(path)], "ld": []}
    if cc:
        spec["cc"] = cc
    binp = LOGS / (f"neg_{name}" + ("_asan" if sanitize else ""))
    if pre_binary:
        LOGS.mkdir(parents=True, exist_ok=True)
        binp.write_text("#!/bin/sh\nexit 0\n")
        binp.chmod(0o755)
    sub = _sub(name)
    compile_and_run(sub, f"neg_{name}", spec, sanitize, deadline or d, env_base)
    ok = sub.status == want and (not need or any(need in f for f in sub.findings))
    if pre_binary:
        ok = ok and not binp.exists()
    _control(res, ok, f"{name} -> {sub.status} (want {want}{', finding ~' + need if need else ''}"
                      f"{', stale binary removed' if pre_binary else ''}); {sub.findings[:2]}")


def neg_asan_leak(res: Result, d: float) -> None:
    _neg_c(res, d, "leak", "#include <stdlib.h>\nvoid *volatile keep;\n"
           "int main(void) { keep = malloc(77); keep = 0; return 0; }\n", "FAIL", True,
           env_base=HOSTILE_ENV, need="sanitizer report")


def neg_ubsan(res: Result, d: float) -> None:
    _neg_c(res, d, "ubsan", "#include <limits.h>\n#include <stdio.h>\n"
           "int main(int argc, char **argv) { (void)argv; int x = INT_MAX - 1 + argc;\n"
           "  x += argc; printf(\"%d\\n\", x); return 0; }\n", "FAIL", True,
           env_base=HOSTILE_ENV, need="sanitizer report")


def neg_report_exit0(res: Result, d: float) -> None:
    sub = _sub("x")
    apply_run(sub, run_cmd([sys.executable, "-c", "import sys; sys.stderr.write("
                            "'==1==ERROR: LeakSanitizer: detected memory leaks\\n'); sys.exit(0)"],
                           d, LOGS / "neg_report_exit0.log"))
    _control(res, sub.status == "FAIL", f"exit 0 with a sanitizer report on stderr -> {sub.status} (want FAIL)")


def neg_stale_binary(res: Result, d: float) -> None:
    _neg_c(res, d, "stale", "int main(void) { return 0 }\n", "FAIL", False, pre_binary=True,
           need="build FAIL")


def neg_warning_is_error(res: Result, d: float) -> None:
    _neg_c(res, d, "unused", "static int unused_helper(void) { return 1; }\n"
           "int main(void) { return 0; }\n", "FAIL", False, need="build FAIL")


def neg_compile_timeout(res: Result, d: float) -> None:
    t0 = time.monotonic()
    _neg_c(res, d, "slowcc", "int main(void) { return 0; }\n", "TIMEOUT", False,
           cc=[sys.executable, "-c", "import time; time.sleep(30)"], deadline=t0 + 1.5)
    if time.monotonic() - t0 > 10:
        _control(res, False, "compile step overran the check budget")


def neg_skipped_unittest(res: Result, d: float) -> None:
    p = _write("skip_test.py", "import unittest\nclass T(unittest.TestCase):\n"
               "    @unittest.skip('artifact absent')\n    def test_x(self): pass\n"
               "    def test_y(self): pass\nunittest.main()\n")
    sub = _sub("x")
    run_python(sub, {"argv": [str(p)]}, d)
    _control(res, sub.status == "SKIP", f"unittest with a skipped case -> {sub.status} (want SKIP)")


def neg_stale_dependency(res: Result, d: float) -> None:
    LOGS.mkdir(parents=True, exist_ok=True)
    fake = LOGS / "neg_dep_bin"
    fake.write_text("#!/bin/sh\nexit 0\n")
    fake.chmod(0o755)
    STATE["binaries"].pop("neg_dep_bin", None)
    sub = _sub("x")
    run_python(sub, {"argv": ["-c", "pass", "@BIN:neg_dep_bin"]}, d)
    _control(res, sub.status == "PENDING",
             f"dependent check with an on-disk binary not built in this run -> {sub.status} (want PENDING)")


def neg_unstable_and_exit_codes(res: Result, d: float) -> None:
    target = _write("unstable_input.txt", "before\n")

    def mutate(r: Result, dl: float) -> None:
        target.write_text("after\n")
        r.status = "PASS"
    checks = [{"name": "mutating", "tag": "x", "fn": mutate, "timeout": 5,
               "inputs": lambda dl: [target], "depends": [], "scratch": []}]
    results, _ = execute(checks, quiet=True)
    got = (results[0].status, results[0].context, exit_code(results, True))
    want_table = {
        "empty": (exit_code([], True), EXIT_USAGE),
        "all pass": (exit_code([_r("PASS")], True), EXIT_OK),
        "pending": (exit_code([_r("PASS"), _r("PENDING")], True), EXIT_INCOMPLETE),
        "skip": (exit_code([_r("SKIP")], True), EXIT_INCOMPLETE),
        "unstable check": (exit_code([_r("PASS", "unstable")], True), EXIT_UNSTABLE),
        "unstable run": (exit_code([_r("PASS")], False), EXIT_UNSTABLE),
        "fail beats unstable": (exit_code([_r("FAIL"), _r("PASS", "unstable")], False), EXIT_FAIL),
        "timeout": (exit_code([_r("TIMEOUT"), _r("PENDING")], True), EXIT_FAIL),
        "violation": (exit_code([_r("CONTROL-VIOLATION"), _r("FAIL")], True), EXIT_CONTROL),
    }
    bad = {k: v for k, v in want_table.items() if v[0] != v[1]}
    _control(res, got == ("PASS", "unstable", EXIT_UNSTABLE) and not bad,
             f"input mutated during check -> {got} (want PASS/unstable/exit 5); exit-rule mismatches {bad}")


def _r(status: str, context: str = "stable") -> Result:
    r = Result("t", "t")
    r.status, r.context = status, context
    return r


NEG_CONTROLS = [neg_exit_fail, neg_timeout_kills_group, neg_leftover_process, neg_asan_leak, neg_ubsan,
                neg_report_exit0, neg_stale_binary, neg_warning_is_error, neg_compile_timeout,
                neg_skipped_unittest, neg_stale_dependency, neg_unstable_and_exit_codes]


def negative_control_checks() -> list[dict]:
    return [{"name": f.__name__, "tag": "negative-control", "fn": f, "timeout": 120,
             "inputs": lambda d: [], "depends": [], "scratch": []} for f in NEG_CONTROLS]


# --------------------------------------------------------------------------- #
# execution + exit rule
# --------------------------------------------------------------------------- #
def exit_code(results: list[Result], whole_run_stable: bool) -> int:
    st = {r.status for r in results}
    if not results:
        return EXIT_USAGE
    if "CONTROL-VIOLATION" in st:
        return EXIT_CONTROL
    if st & {"FAIL", "TIMEOUT"}:
        return EXIT_FAIL
    if not whole_run_stable or any(r.context != "stable" for r in results):
        return EXIT_UNSTABLE
    if st - {"PASS", "CONTROL-OK"}:
        return EXIT_INCOMPLETE
    return EXIT_OK


EXIT_MEANING = {EXIT_OK: "every selected check PASS on a stable context",
                EXIT_FAIL: "at least one FAIL/TIMEOUT",
                EXIT_USAGE: "usage error or empty selection",
                EXIT_INCOMPLETE: "PENDING/SKIP present: not citable",
                EXIT_CONTROL: "negative control misclassified",
                EXIT_UNSTABLE: "inputs changed during the run: not citable, re-run"}


def execute(checks: list[dict], quiet: bool = False) -> tuple[list[Result], dict]:
    results: list[Result] = []
    by_name: dict[str, Result] = {}
    for c in checks:
        res = Result(c["name"], c["tag"])
        t0 = time.monotonic()
        deadline = t0 + c["timeout"]
        try:
            inputs = c["inputs"](deadline)
            res.inputs = len(expand(inputs))
            res.fingerprint = fingerprint(inputs)
            unmet = [dep for dep in c["depends"] if by_name.get(dep) is None or by_name[dep].status != "PASS"]
            if unmet:
                res.status = "PENDING"
                res.findings.append(f"dependency {unmet} did not PASS in this run; not run")
            else:
                c["fn"](res, deadline)
            after = fingerprint(inputs)
            if after != res.fingerprint:
                res.context = "unstable"
                res.findings.append(f"inputs changed during the check ({res.fingerprint} -> {after}); "
                                    "re-run before citing")
        except Exception as e:  # never let a driver bug hide as a pass
            res.status = "FAIL"
            res.findings.append(f"driver exception: {type(e).__name__}: {e}")
        res.seconds = round(max(res.seconds, time.monotonic() - t0), 2)
        if c["scratch"]:
            res.findings.append(f"external scratch written: {c['scratch']}")
        results.append(res)
        by_name[res.name] = res
        if not quiet:
            print(f"[{res.status:17s}] {res.name:38s} ({res.seconds:6.1f}s, ctx={res.context})", flush=True)
            for f in res.findings:
                print(f"    - {f}", flush=True)
    return results, by_name


def select(checks: list[dict], only: str | None, tag: str | None, exclude: str | None
           ) -> tuple[list[dict] | None, list[str], str]:
    names = {c["name"] for c in checks}
    want = {s.strip() for s in (only or "").split(",") if s.strip()}
    drop = {s.strip() for s in (exclude or "").split(",") if s.strip()}
    unknown = (want | drop) - names
    if unknown:
        return None, [], f"unknown check(s): {sorted(unknown)}"
    sel = [c for c in checks if (not want or c["name"] in want) and (not tag or c["tag"] == tag)
           and c["name"] not in drop]
    added = []
    chosen = {c["name"] for c in sel}
    for c in list(sel):   # dependencies run in the same run, before their users
        for dep in c["depends"]:
            if dep not in chosen:
                chosen.add(dep)
                added.append(dep)
    sel = [c for c in checks if c["name"] in chosen]
    return sel, added, ""


def main(argv: list[str], checks: list[dict] | None = None) -> int:
    ap = argparse.ArgumentParser(description="strict integration acceptance gate")
    ap.add_argument("--list", action="store_true", help="list checks and exit")
    ap.add_argument("--only", help="comma-separated check names (partial run)")
    ap.add_argument("--tag", help="run only checks with this tag (partial run)")
    ap.add_argument("--exclude", help="comma-separated check names not to run (partial run)")
    ap.add_argument("--negative-control", action="store_true",
                    help="run only the runner's negative controls; exit 4 on any misclassification")
    ap.add_argument("--outdir", default=None, help="artifact directory inside build/")
    args = ap.parse_args(argv)
    if args.outdir:
        configure(Path(args.outdir))
    full = checks if checks is not None else (negative_control_checks() if args.negative_control
                                             else catalog())
    if args.list:
        for c in full:
            print(f"{c['name']:38s} tag={c['tag']:16s} timeout={c['timeout']}s"
                  + (f" depends={c['depends']}" if c["depends"] else "")
                  + (f" scratch={c['scratch']}" if c["scratch"] else ""))
        return EXIT_OK
    sel, added, err = select(full, args.only, args.tag, args.exclude)
    if sel is None:
        print(err, file=sys.stderr)
        return EXIT_USAGE
    if not sel:
        print("empty selection: nothing would run, which is never a pass", file=sys.stderr)
        return EXIT_USAGE
    if added:
        print(f"added same-run dependencies: {added}")
    OUT.mkdir(parents=True, exist_ok=True)
    LOGS.mkdir(parents=True, exist_ok=True)
    STATE["binaries"].clear()
    t0 = time.monotonic()
    before = area_snapshot()
    results, _ = execute(sel)
    after = area_snapshot()
    stable = before == after
    code = exit_code(results, stable)
    if args.negative_control and not all(r.status == "CONTROL-OK" for r in results):
        code = EXIT_CONTROL
    counts = dict(Counter(r.status for r in results))
    unselected = [c["name"] for c in full if c["name"] not in {r.name for r in results}]
    report = {
        "driver": "tests/glm_wave1/integration_acceptance.py",
        "driver_sha256": sha256_file(Path(__file__)),
        "argv": argv, "python": sys.version.split()[0], "cc": shlex.join(CC),
        "full_selection": not unselected, "unselected": unselected,
        "wall_secs": round(time.monotonic() - t0, 1),
        "whole_run_context_stable": stable,
        "changed_areas": sorted(a for a in before if before[a] != after.get(a)),
        "area_snapshot_before": before, "area_snapshot_after": after,
        "counts": counts, "exit_code": code,
        "exit_meaning": ("negative controls only, stable" if args.negative_control and code == EXIT_OK
                         else EXIT_MEANING.get(code, "")),
        "sanitizer_env": SAN_ENV,
        "results": [r.as_dict() for r in results],
    }
    (OUT / "report.json").write_text(json.dumps(report, indent=1))
    print(f"\n{json.dumps(counts)}  wall {report['wall_secs']:.0f}s  whole-run context "
          f"{'STABLE' if stable else 'UNSTABLE: ' + ', '.join(report['changed_areas'])}")
    if unselected and not args.negative_control:
        print(f"PARTIAL RUN — {len(unselected)} catalogued check(s) not run: {unselected}")
    meaning = ("every negative control classified correctly" if args.negative_control and code == EXIT_OK
               else EXIT_MEANING.get(code, ""))
    print(f"exit {code}: {meaning}\nreport: {OUT / 'report.json'}")
    return code


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
