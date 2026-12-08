#!/usr/bin/env python3
"""boot_runner_test.py — synthetic tests for tools/recomp/run_boot.py and
platform/host/boot_probe.c.

Everything here is independently authored: a tiny PE32 with two imports
(KERNEL32.dll!GetTickCount, NOPE.dll!Missing), hand-written "lifted"
functions in the generated-code calling convention (push return address,
d2r_call_extern through the loaded IAT slot, pop EIP on return), a matching
ABI contract table, and throwaway adapter lanes. No game bytes are read.

    python3 tests/claude_wave4/boot_runner_test.py

Scratch output: build/claude-wave4/boot_runner_test/run-*/ (ignored; unique per run,
removed afterwards unless D2R_KEEP_SCRATCH is set).
"""
from __future__ import annotations

import json
import shutil
import struct
import os
import subprocess
import tempfile
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/recomp"))
import run_boot as rb  # noqa: E402

# Unique per run: concurrent test runs (parallel make, several agents)
# must never share compiler outputs or sandboxes.
SCRATCH_BASE = ROOT / "build/claude-wave4/boot_runner_test"
SCRATCH_BASE.mkdir(parents=True, exist_ok=True)
SCRATCH = Path(tempfile.mkdtemp(prefix="run-", dir=SCRATCH_BASE))
BASE = 0x400000
IAT_TICK, IAT_MISSING = BASE + 0x2200, BASE + 0x2240


def build_pe() -> bytes:
    """PE32, .text at RVA 0x1000 (ret bytes), .idata at RVA 0x2000."""
    idata = bytearray(0x1000)

    def put(off, b):
        idata[off:off + len(b)] = b

    # (descriptor, ILT, IAT, dll name, hint/name) per DLL
    for i, (ilt, iat, name_off, hn_off, dll, fn) in enumerate((
            (0x100, 0x200, 0x300, 0x320, b"KERNEL32.dll", b"GetTickCount"),
            (0x140, 0x240, 0x340, 0x360, b"NOPE.dll", b"Missing"))):
        put(i * 20, struct.pack("<5I", 0x2000 + ilt, 0, 0, 0x2000 + name_off,
                                0x2000 + iat))
        put(ilt, struct.pack("<2I", 0x2000 + hn_off, 0))
        put(iat, struct.pack("<2I", 0x2000 + hn_off, 0))
        put(name_off, dll + b"\0")
        put(hn_off, b"\0\0" + fn + b"\0")
    text = b"\xC3" * 0x200
    hdr = bytearray(0x200)
    hdr[0:2] = b"MZ"
    struct.pack_into("<I", hdr, 0x3C, 0x40)
    hdr[0x40:0x44] = b"PE\0\0"
    struct.pack_into("<HHIIIHH", hdr, 0x44, 0x14C, 2, 0, 0, 0, 224, 0x102)
    opt = 0x58
    struct.pack_into("<HBBIIIIIIIII", hdr, opt, 0x10B, 1, 0, 0x200, 0x200, 0,
                     0x1000, 0x1000, 0x2000, BASE, 0x1000, 0x200)
    struct.pack_into("<HHHHHHI", hdr, opt + 40, 4, 0, 0, 0, 4, 0, 0)
    struct.pack_into("<IIIHH", hdr, opt + 56, 0x3000, 0x200, 0, 2, 0)
    struct.pack_into("<IIIIII", hdr, opt + 72, 0x100000, 0x1000, 0x100000,
                     0x1000, 0, 16)
    struct.pack_into("<II", hdr, opt + 96 + 8, 0x2000, 60)       # imports
    sec = opt + 224
    for i, (name, rva, raw, size, ch) in enumerate((
            (b".text", 0x1000, 0x200, 0x200, 0x60000020),
            (b".idata", 0x2000, 0x400, 0x1000, 0xC0000040))):
        struct.pack_into("<8sIIIIIIHHI", hdr, sec + 40 * i, name, size, rva,
                         size, raw, 0, 0, 0, 0, ch)
    return bytes(hdr) + text + bytes(idata)


LIB_C = r"""
#include "d2r/cpu.h"
#include "d2r/dispatch.h"
static void push(d2r_cpu *c, uint32_t v) {
    uint32_t esp = (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4) - 4u;
    d2r_reg_put(c, D2R_REG_ESP, 4, esp);
    d2r_store32(c->mem, esp, v, 0);
}
static void ret(d2r_cpu *c) {
    uint32_t esp = (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4);
    d2r_reg_put(c, D2R_REG_EIP, 4, d2r_load32(c->mem, esp, 0));
    d2r_reg_put(c, D2R_REG_ESP, 4, esp + 4u);
}
static void call_iat(d2r_cpu *c, uint32_t slot, uint32_t pc) {
    push(c, pc + 6u);
    d2r_call_extern(c, d2r_load32(c->mem, slot, pc), pc);
}
static void f_401000(d2r_cpu *c) { call_iat(c, 0x402200u, 0x401000u);
                                   call_iat(c, 0x402240u, 0x401006u); ret(c); }
static void f_401100(d2r_cpu *c) { call_iat(c, 0x402200u, 0x401100u); ret(c); }
static void f_401200(d2r_cpu *c) { for (;;) call_iat(c, 0x402200u, 0x401200u); }
static void f_401300(d2r_cpu *c) { d2r_store32(c->mem, 0x10u, 1u, 0x401300u); ret(c); }
/* Host (not guest) stack overflow: unbounded native recursion. */
static volatile uint32_t g_deep_stop;
static uint32_t deep(uint32_t n) {
    volatile char pad[512];
    pad[0] = (char)n;
    if (g_deep_stop == n + 1u) return 0;
    return deep(n + 1u) + (uint32_t)pad[0];
}
static void f_401400(d2r_cpu *c) { d2r_reg_put(c, D2R_REG_EAX, 4, deep(0)); ret(c); }
const d2r_target g_d2r_targets[] = {
    {0x401000u, f_401000}, {0x401100u, f_401100},
    {0x401200u, f_401200}, {0x401300u, f_401300}, {0x401400u, f_401400}};
const uint32_t g_d2r_target_count = 5u;
const d2r_import_contract g_d2r_import_contracts[] = {
    {"kernel32.dll", "GetTickCount", 0, D2R_CONTRACT_STDCALL, 0},
    {"nope.dll", "Missing", 0, D2R_CONTRACT_STDCALL, 0}};
const uint32_t g_d2r_import_contract_count = 2u;
"""

LANE_SRC = {
    # earlier lane: replaced by kernel32_sync below (OVERRIDE reported)
    # plus two additional registrars: never called unless requested, and
    # one that needs arguments is a reported gap, never guessed
    "kernel32_memory": ("int d2r_register_kernel32_memory(void);\n"
                        "int d2r_register_kernel32_memory_extras(void);\n"
                        "int d2r_register_kernel32_memory_ordinals(uint32_t a, uint32_t b);",
        "static uint32_t t1(d2r_cpu *c, const uint32_t *a) { (void)c; (void)a; return 0x1111u; }\n"
        "int d2r_register_kernel32_memory(void) {\n"
        "    return d2r_register_shim(\"KERNEL32.dll\", \"GetTickCount\", t1, 0, D2R_CONV_STDCALL); }\n"
        "int d2r_register_kernel32_memory_extras(void) { return 41; }\n"),
    "kernel32_sync": ("int d2r_register_kernel32_sync(d2r_memory *mem);",
        "static uint32_t t2(d2r_cpu *c, const uint32_t *a) { (void)c; (void)a; return 0x1234u; }\n"
        "int d2r_register_kernel32_sync(d2r_memory *mem) { (void)mem;\n"
        "    return d2r_register_shim(\"KERNEL32.dll\", \"GetTickCount\", t2, 0, D2R_CONV_STDCALL); }\n"),
    # wrong arity vs. the contract: the dispatcher must refuse to bind it
    "kernel32_files": ("void d2r_register_kernel32_files(void);",
        "static uint32_t m(d2r_cpu *c, const uint32_t *a) { (void)c; (void)a; return 7u; }\n"
        "void d2r_register_kernel32_files(void) {\n"
        "    d2r_register_shim(\"NOPE.dll\", \"Missing\", m, 1, D2R_CONV_STDCALL); }\n"),
    "kernel32_text": ("int d2r_register_kernel32_text(int flags);",
        "int d2r_register_kernel32_text(int flags) { return flags; }\n"),
    "misc": (None, "int d2r_misc_helper(void) { return 0; }\n"),
    "zz_extra": ("int d2r_register_zz_extras(void);",
        "int d2r_register_zz_extras(void) { return 0; }\n"),
}

TOML = """
[[stage]]
id = "st_a"
order = 0
name = "synthetic first stage"
[[stage]]
id = "st_b"
order = 1
name = "synthetic second stage"
"""
REQUIRED = ("# synthetic\nKERNEL32!GetTickCount\tst_a\tcore\n"
            "NOPE!Missing\tst_b\tcore\nKERNEL32!NotImported\tst_b\tdiag\n")


def write_lanes(d: Path, lanes: dict) -> tuple[Path, Path]:
    src, inc = d / "src", d / "include"
    (inc / "d2r").mkdir(parents=True, exist_ok=True)
    src.mkdir(parents=True, exist_ok=True)
    for lane, (decl, body) in lanes.items():
        head = '#include "d2r/dispatch.h"\n'
        if decl:
            (inc / "d2r" / f"{lane}_adapters.h").write_text(
                f"#include \"d2r/address_space.h\"\n{decl}\n")
            head += f'#include "d2r/{lane}_adapters.h"\n'
        (src / f"{lane}_adapters.c").write_text(head + body)
    return src, inc


class BootRunnerTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        shutil.rmtree(SCRATCH, ignore_errors=True)
        SCRATCH.mkdir(parents=True)
        cls.image = SCRATCH / "synthetic.exe"
        cls.image.write_bytes(build_pe())
        (SCRATCH / "lib.c").write_text(LIB_C)
        cc = rb.find_cc(None)
        obj = SCRATCH / "lib.o"
        subprocess.run([cc, *rb.CFLAGS, f"-I{ROOT / 'runtime/include'}", "-c",
                        str(SCRATCH / "lib.c"), "-o", str(obj)], check=True)
        cls.lib = SCRATCH / "libsynthetic.a"
        subprocess.run(["ar", "rcs", str(cls.lib), str(obj)], check=True)
        cls.toml = SCRATCH / "boot.toml"
        cls.toml.write_text(TOML)
        cls.required = SCRATCH / "required.txt"
        cls.required.write_text(REQUIRED)
        cls.src, cls.inc = write_lanes(SCRATCH / "lanes", LANE_SRC)
        cls.empty_src, cls.empty_inc = write_lanes(SCRATCH / "nolanes", {})

    def run_boot(self, name, *extra, lanes=True):
        out = SCRATCH / name
        argv = ["--image", str(self.image), "--lib", str(self.lib),
                "--out", str(out), "--boot-toml", str(self.toml),
                "--required", str(self.required),
                "--adapter-src-dir", str(self.src if lanes else self.empty_src),
                "--adapter-inc-dir", str(self.inc if lanes else self.empty_inc),
                *extra]
        p = subprocess.run([sys.executable, str(ROOT / "tools/recomp/run_boot.py"),
                            *argv], capture_output=True, text=True, timeout=300)
        rep = json.loads((out / "report.json").read_text()) \
            if (out / "report.json").is_file() else None
        return p, rep

    # ---- pure helpers ------------------------------------------------------

    def test_norm_import(self):
        self.assertEqual(rb.norm_import("KERNEL32.dll!GetTickCount"),
                         "KERNEL32!GetTickCount")
        self.assertEqual(rb.norm_import("ws2_32!Ordinal_3"), "WS2_32!#3")
        self.assertEqual(rb.norm_import("WS2_32.dll!#3"), "WS2_32!#3")

    def test_lane_discovery(self):
        rows = {r["lane"]: r for r in rb.discover_lanes(self.src, self.inc)}
        self.assertEqual(rows["kernel32_memory"]["status"], "linked")
        self.assertEqual(rows["kernel32_sync"]["param"], "mem")
        self.assertEqual(rows["kernel32_files"]["ret"], "void")
        self.assertEqual(rows["kernel32_text"]["status"], "unsupported-signature")
        self.assertEqual(rows["misc"]["status"], "no-register-function")
        self.assertEqual(rows["advapi"]["status"], "absent")
        self.assertEqual(rows["zz_extra"]["function"], "d2r_register_zz_extras")
        self.assertFalse(rows["zz_extra"]["expected"])

    def test_parse_and_annotate(self):
        text = ("IMPORT KERNEL32!GetTickCount shim lane=a\n"
                "IMPORT NOPE!Missing none lane=-\n"
                "BLOCKER kind=cpu-trap pc=00401006 where=x what=import "
                "NOPE.dll!Missing (thunk 0xfff00010) has no registered shim\n"
                "LAST 0 KERNEL32!GetTickCount ret=0040100c args= ret_eax=00001234\n"
                "COUNT KERNEL32!GetTickCount 1\nEND\n")
        res = rb.parse_output(text)
        order, names, req = rb.load_stages(self.toml, self.required)
        ann = rb.annotate(res, order, names, req)
        self.assertEqual(res["blocker"]["import"], "NOPE!Missing")
        self.assertEqual(ann["blocker_stage"]["stage"], "st_b")
        self.assertEqual(ann["progress_lower_bound"]["stage"], "st_a")
        self.assertEqual(ann["first_stage_with_unbound_core"], "st_b")
        self.assertEqual(rb.classify(res, 3, False), "blocked")

    # ---- end to end ----------------------------------------------------------

    def test_returns_with_registered_lane(self):
        p, rep = self.run_boot("ret", "--plan", "custom", "--entry", "0x401100")
        self.assertEqual(p.returncode, 0, p.stdout + p.stderr)
        run = rep["runs"][0]
        self.assertEqual(run["status"], "returned", p.stdout)
        # later lane wins; earlier registration is reported as overridden,
        # with both sides' declared reasons named (HLE_AUDIT P2#3)
        self.assertEqual(run["parsed"]["result"], "returned eax=00001234")
        self.assertTrue(any("kernel32_sync replaces kernel32_memory" in o
                            and 'reason="' in o and ' <- "' in o
                            for o in run["parsed"]["overrides"]))
        self.assertEqual(run["parsed"]["counts"], {"KERNEL32!GetTickCount": 1})
        self.assertEqual(run["parsed"]["imports"]["NOPE!Missing"]["state"],
                         "rejected")      # arity disagrees with the contract
        # the REG stream is the registration trail: lane, level, reason
        regs = {r["import"]: r for r in run["parsed"]["registrations"]
                if "import" in r}
        self.assertEqual(regs["KERNEL32!GetTickCount"]["lane"],
                         "kernel32_sync")
        self.assertEqual(regs["KERNEL32!GetTickCount"]["level"], "full")
        self.assertEqual(rep["build"]["warnings"], [])
        self.assertIn("rc=- registered=0",
                      (SCRATCH / "ret/custom.stdout.txt").read_text()
                      .split("LANE advapi ")[1].splitlines()[0])

    def test_blocks_on_rejected_import(self):
        p, rep = self.run_boot("blk", "--plan", "custom", "--entry", "0x401000",
                               "--strict")
        self.assertEqual(p.returncode, 1, p.stdout)
        run = rep["runs"][0]
        self.assertEqual(run["status"], "blocked")
        self.assertEqual(run["parsed"]["blocker"]["import"], "NOPE!Missing")
        self.assertEqual(run["annotation"]["blocker_stage"]["stage"], "st_b")
        self.assertEqual(run["parsed"]["last"][-1]["import"],
                         "KERNEL32!GetTickCount")
        self.assertEqual(rep["first_blocker"]["plan"], "custom")

    def test_require_bound_is_a_policy(self):
        # HLE_AUDIT P1#2: an unbound CORE import fails the run pre-guest,
        # and --strict names the same evidence runner-side.
        p, rep = self.run_boot("reqb", "--plan", "custom",
                               "--entry", "0x401100",
                               "--require-bound", "core", "--strict")
        self.assertEqual(p.returncode, 1, p.stdout)
        run = rep["runs"][0]
        self.assertEqual(run["status"], "setup-failed", p.stdout)
        self.assertTrue(run["parsed"]["fail"].startswith("require-bound core"),
                        run["parsed"]["fail"])
        self.assertEqual(run["parsed"]["unbound_policy"],
                         ["NOPE!Missing class=core"])
        self.assertTrue(any(r.startswith("require-bound core")
                            for r in rep["strict"]["reasons"]), rep["strict"])

    def test_require_bound_core_passes_when_only_diag_unbound(self):
        req2 = SCRATCH / "required-diag.txt"
        req2.write_text("# synthetic\nKERNEL32!GetTickCount\tst_a\tcore\n"
                        "NOPE!Missing\tst_b\tdiag\n")
        p, rep = self.run_boot("reqb2", "--plan", "custom",
                               "--entry", "0x401100",
                               "--required", str(req2),
                               "--require-bound", "core")
        self.assertEqual(p.returncode, 0, p.stdout + p.stderr)
        run = rep["runs"][0]
        self.assertEqual(run["status"], "returned")
        self.assertEqual(run["parsed"]["unbound_policy"], [])

    def test_fail_on_override_makes_shadowing_fatal(self):
        # HLE_AUDIT P2#3: last-wins is default; --fail-on-override turns the
        # kernel32_sync-over-kernel32_memory takeover into a pre-guest setup
        # failure, which the runner reports and --strict makes fatal.
        p, rep = self.run_boot("ovr", "--plan", "custom",
                               "--entry", "0x401100", "--fail-on-override",
                               "--strict")
        self.assertEqual(p.returncode, 1, p.stdout)
        run = rep["runs"][0]
        self.assertEqual(run["status"], "setup-failed", p.stdout)
        self.assertTrue(run["parsed"]["fail"].startswith(
            "1 undeclared override(s)"), run["parsed"]["fail"])
        self.assertTrue(any("kernel32_sync replaces kernel32_memory" in o
                            for o in run["parsed"]["overrides"]))
        self.assertTrue(any("override(s) with --fail-on-override" in r
                            for r in rep["strict"]["reasons"]), rep["strict"])

    def test_no_lanes_never_succeeds_silently(self):
        p, rep = self.run_boot("none", "--plan", "custom", "--entry", "0x401100",
                               lanes=False)
        self.assertEqual(p.returncode, 0)
        run = rep["runs"][0]
        self.assertEqual(run["status"], "blocked")
        self.assertEqual(run["parsed"]["blocker"]["import"],
                         "KERNEL32!GetTickCount")
        self.assertIn("has no registered shim", run["parsed"]["blocker"]["line"])
        self.assertTrue(all(r["status"] == "absent" for r in rep["lanes"]))
        self.assertEqual(run["parsed"]["preflight"]["bound"], "0")

    def test_timeout_reports_progress(self):
        p, rep = self.run_boot("loop", "--plan", "custom", "--entry", "0x401200",
                               "--timeout", "1", "--trace")
        run = rep["runs"][0]
        self.assertEqual(run["status"], "blocked", p.stdout)
        self.assertEqual(run["parsed"]["blocker"]["kind"], "timeout")
        self.assertGreater(run["parsed"]["counts"]["KERNEL32!GetTickCount"], 10)
        # the alarm may land between taking a sequence number and filling
        # its ring slot; that one in-flight record is skipped, not invented
        self.assertIn(len(run["parsed"]["last"]), (63, 64))
        self.assertTrue((SCRATCH / "loop/custom.trace.txt").read_text()
                        .startswith("CALL 0 KERNEL32!GetTickCount ret=00401206"))

    def test_host_stack_overflow_reports_blocker(self):
        # the main thread's alternate signal stack lets the handler run
        p, rep = self.run_boot("deep", "--plan", "custom", "--entry", "0x401400")
        run = rep["runs"][0]
        self.assertEqual(run["status"], "blocked", p.stdout)
        self.assertEqual(run["rc"], 5)
        self.assertRegex(run["parsed"]["blocker"]["line"], r"^kind=signal sig=(11|10)$")
        self.assertTrue(run["ended"])

    def test_memory_trap(self):
        p, rep = self.run_boot("mem", "--plan", "custom", "--entry", "0x401300")
        b = rep["runs"][0]["parsed"]["blocker"]
        self.assertEqual(b["kind"], "memory-trap")
        self.assertEqual(b["pc"], "00401300")
        self.assertIn("addr=00000010", b["line"])

    def test_preflight_only(self):
        p, rep = self.run_boot("pre", "--no-run")
        self.assertEqual(p.returncode, 0, p.stdout + p.stderr)
        self.assertEqual(rep["status"], "preflight")
        self.assertEqual(rep["preflight"], {"imports": "2", "bound": "1",
                                            "unbound": "1"})

    def test_path_failure_contracts(self):
        path = SCRATCH / "paths.txt"
        path.write_text(
            "1 RegOpenKeyExA args= -> eax=00000000 err=5\n"
            "2 SHGetFolderPathA args= -> eax=00000000 err=5\n"
            "3 CreateFileA args= -> eax=00000100 err=5\n"
            "4 RegOpenKeyExA args= -> eax=00000002 err=0\n"
            "5 SHGetFolderPathA args= -> eax=80004005 err=0\n"
            "6 CreateFileA args= -> eax=ffffffff err=0\n"
            "7 GetPrivateProfileIntA args= -> eax=00000000 err=5\n"
            "8 LoadLibraryExA args= -> eax=00000000 err=126\n"
            "9 LoadLibraryExA args= -> eax=00000101 err=126\n")
        result = rb.summarize_paths(path)
        self.assertEqual(result["lines"], 9)
        self.assertEqual(result["failed_count"], 4)
        self.assertEqual([s.split()[0] for s in result["failed_first"]], ["4", "5", "6", "8"])

    def test_script_parser_bounds(self):
        p, _ = self.run_boot("script-parser", "--no-run")
        self.assertEqual(p.returncode, 0, p.stdout + p.stderr)
        probe = SCRATCH / "script-parser/boot_probe"
        script = SCRATCH / "commands.txt"
        cases = [
            ("wait presents 3\nclick 400 307\nkey RETURN\ntext Hero\nshot hero\n", 0),
            ("click 400junk 307\n", 2),
            ("click 400 307 extra\n", 2),
            ("key RETURN extra\n", 2),
            ("shot ../escape\n", 2),
            ("log " + "a" * 300 + "\n", 2),
            ("move 1 1\n" * 4097, 2),
        ]
        for content, code in cases:
            with self.subTest(content=content[:40], code=code):
                script.write_text(content)
                result = subprocess.run(
                    [str(probe), "--image", str(self.image),
                     "--preflight-only", "--input", str(script)],
                    capture_output=True, text=True, timeout=10)
                self.assertEqual(result.returncode, code, result.stdout + result.stderr)

    def test_install_cache_hash_validation(self):
        from unittest.mock import patch
        dest = SCRATCH / "install-cache"
        dest.mkdir()
        names = (*rb.INSTALL_BASE_FILES, "patch_d2.mpq")
        files = []
        for name in names:
            (dest / name).write_bytes(b"abcd")
            files.append({"name": name, **rb.file_digest(dest / name)})
        (dest / "MANIFEST.json").write_text(json.dumps({"files": files}))
        digest = rb.file_digest(dest / "patch_d2.mpq")["sha256"]
        with patch.dict(rb.PATCH_D2_114B, sha256=digest), \
                patch.object(rb, "INSTALL_BASE_SRC", SCRATCH / "absent"):
            self.assertEqual(rb.prepare_install(dest), dest)
            (dest / names[0]).write_bytes(b"wxyz")  # same size, different content
            with self.assertRaises(rb.InputError):
                rb.prepare_install(dest)
            (dest / "MANIFEST.json").write_text('{"files": []}')
            with self.assertRaises(rb.InputError):
                rb.prepare_install(dest)

    def test_install_data_stages_temp_and_keeps_file_times(self):
        # A Windows install always has a temp directory; the game writes into
        # it (Battle.net extracts its version module there). And the copies
        # keep the install's file times: the game tells Battle.net the date
        # of Game.exe at logon.
        src = SCRATCH / "install-src"
        src.mkdir()
        (src / "d2data.mpq").write_bytes(b"mpq-bytes")
        image = SCRATCH / "Game-stamped.exe"
        image.write_bytes(b"MZ-synthetic")
        stamp = 1464721344807491200      # the patcher's FILETIME for 1.14d Game.exe
        os.utime(image, ns=(stamp, stamp))
        os.utime(src / "d2data.mpq", ns=(stamp + 1000000000,) * 2)
        root = SCRATCH / "sandbox-temp"
        rec = rb.install_data(root, src, image=image)
        self.assertTrue((root / rb.TEMP_DIR).is_dir())
        self.assertIn(rb.TEMP_DIR, rec["profile_dirs"])
        for d in rb.PROFILE_DIRS:
            self.assertTrue((root / d).is_dir(), d)
        guest = root / "Diablo II"
        self.assertEqual((guest / "Game.exe").stat().st_mtime_ns, stamp)
        self.assertEqual((guest / "d2data.mpq").stat().st_mtime_ns,
                         stamp + 1000000000)
        self.assertEqual([f["mtime_ns"] for f in rec["files"] if f["name"] == "Game.exe"],
                         [stamp])

    def test_missing_inputs(self):
        p, rep = self.run_boot("miss", "--image", str(SCRATCH / "nope.exe"))
        self.assertEqual(p.returncode, 2)
        self.assertEqual(rep["status"], "missing-inputs")
        self.assertIn("MISSING INPUTS", p.stdout)

    def test_output_outside_build_refused(self):
        p = subprocess.run([sys.executable, str(ROOT / "tools/recomp/run_boot.py"),
                            "--out", "/tmp/d2r_boot_runner_escape", "--no-run"],
                           capture_output=True, text=True)
        self.assertEqual(p.returncode, 2)
        self.assertIn("not under", p.stdout)


def tearDownModule():
    if not os.environ.get("D2R_KEEP_SCRATCH"):
        shutil.rmtree(SCRATCH, ignore_errors=True)


if __name__ == "__main__":
    unittest.main(verbosity=2)
