#!/usr/bin/env python3
"""boot_probe_test.py — focused end-to-end tests for the boot probe runner
(tools/recomp/run_boot.py + platform/host/boot_probe.c).

Covers, on authored synthetic fixtures only (no game bytes):

  * provenance: every input is frozen into <out>/inputs and the probe is
    built and run only from that copy; compiler depfiles bind every header
    actually read; live edits of a lane header, a runtime header or an
    --extra-src file DURING the run (made by the guest's own adapter, so
    the timing is deterministic) mark the measurements pending and fail
    --strict, while the frozen copy keeps the compiled bytes; a compiled
    dependency outside the frozen inputs fails --strict;
  * first report retention in the C handlers: a late signal raised while
    the first report is being written (linker --wrap of
    d2r_dispatch_get_stats) never prints a second BLOCKER and never
    changes the exit code; a fault after RESULT is a late-fault, never
    returned;
  * truthful statuses: returned only with RESULT, rc 0 and END;
    sanitizer reports (leak, UBSan) after RESULT fail the plan and
    --strict; guest-exit; usage errors never success;
  * fresh outputs: a rerun into the same --out lists only its own
    artifacts, the sandbox starts empty, a planted nested symlink is
    replaced instead of followed, and a guest-made escaping symlink fails
    confinement;
  * registrars: additional d2r_register_* functions are reported gaps
    unless explicitly requested, and an argument-taking one is refused.

    python3 tests/glm_wave1/boot_probe_test.py

Scratch output: build/glm-wave1/boot_probe_fixes/test/run-*/ (ignored; unique per
run, removed afterwards unless D2R_KEEP_SCRATCH is set).
"""
from __future__ import annotations

import hashlib
import json
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/recomp"))
sys.path.insert(0, str(ROOT / "tests/claude_wave4"))
import run_boot as rb  # noqa: E402
import boot_runner_test as fixtures  # noqa: E402  (synthetic PE/lib builders)

# Unique per run: concurrent test runs (parallel make, several agents)
# must never share compiler outputs or sandboxes.
SCRATCH_BASE = ROOT / "build/glm-wave1/boot_probe_fixes/test"
SCRATCH_BASE.mkdir(parents=True, exist_ok=True)
SCRATCH = Path(tempfile.mkdtemp(prefix="run-", dir=SCRATCH_BASE))

# A kernel32_sync lane whose GetTickCount body edits the files listed in
# $BOOT_TEST_MUTATE (';'-separated) and creates the symlink named by
# $BOOT_TEST_SYMLINK, while the probe is running.
MUT_SRC = r"""#define _POSIX_C_SOURCE 200809L
#include "d2r/dispatch.h"
#include "d2r/kernel32_sync_adapters.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static uint32_t t_mut(d2r_cpu *c, const uint32_t *a) {
    (void)c; (void)a;
    const char *m = getenv("BOOT_TEST_MUTATE");
    if (m) {
        char buf[4096];
        snprintf(buf, sizeof buf, "%s", m);
        for (char *p = strtok(buf, ";"); p; p = strtok(NULL, ";")) {
            FILE *f = fopen(p, "ab");
            if (f) { fputs("/* edited while the probe ran */\n", f); fclose(f); }
        }
    }
    const char *l = getenv("BOOT_TEST_SYMLINK");
    if (l && symlink(getenv("BOOT_TEST_SYMLINK_TARGET"), l) != 0) return 0xdeadu;
    return SYN_TICK;
}
int d2r_register_kernel32_sync(d2r_memory *mem) { (void)mem;
    return d2r_register_shim("KERNEL32.dll", "GetTickCount", t_mut, 0,
                             D2R_CONV_STDCALL); }
"""
MUT_HDR = ('#include "d2r/address_space.h"\n#define SYN_TICK 0x1234u\n'
           "int d2r_register_kernel32_sync(d2r_memory *mem);\n")

# Raises $REVIEW_LATE_SIG once, inside the first report's dump_tail().
WRAP_C = r"""#define _POSIX_C_SOURCE 200809L
#include "d2r/dispatch.h"
#include <signal.h>
#include <stdlib.h>
#include <pthread.h>
#include <stdatomic.h>
#include <time.h>
static atomic_int started;
static void *late_worker(void *unused) {
    (void)unused;
    atomic_store(&started, 1);
    raise(SIGILL);
    return NULL;
}
d2r_dispatch_stats __real_d2r_dispatch_get_stats(void);
d2r_dispatch_stats __wrap_d2r_dispatch_get_stats(void);
d2r_dispatch_stats __wrap_d2r_dispatch_get_stats(void) {
    static int once;
    const char *s = getenv("REVIEW_LATE_SIG");
    if (getenv("REVIEW_CONCURRENT") && !once) {
        once = 1;
        pthread_t t;
        if (pthread_create(&t, NULL, late_worker, NULL)) abort();
        struct timespec pause = {0, 1000000};
        for (int i = 0; i < 1000 && !atomic_load(&started); ++i)
            nanosleep(&pause, NULL);
        if (!atomic_load(&started)) abort();
        pause.tv_nsec = 100000000;
        nanosleep(&pause, NULL);
    }
    if (s && !once) { once = 1; raise(atoi(s)); }
    return __real_d2r_dispatch_get_stats();
}
"""

LEAK_BODY = (
    "#include <stdlib.h>\n"
    "static void *volatile g_sink;\n"
    "static uint32_t t_leak(d2r_cpu *c, const uint32_t *a) { (void)c; (void)a;\n"
    "    g_sink = malloc(64); g_sink = 0; return 0x1234u; }\n"
    "int d2r_register_kernel32_sync(d2r_memory *mem) { (void)mem;\n"
    "    return d2r_register_shim(\"KERNEL32.dll\", \"GetTickCount\",\n"
    "                             t_leak, 0, D2R_CONV_STDCALL); }\n")
# UB in an atexit handler: runs after RESULT and END were printed.
UB_BODY = (
    "#include <limits.h>\n#include <stdlib.h>\n"
    "static volatile int g_big = INT_MAX;\n"
    "static volatile int g_out;\n"
    "static void ub_after(void) { g_out = g_big + 1; }\n"
    "static uint32_t t_ok(d2r_cpu *c, const uint32_t *a) { (void)c; (void)a;\n"
    "    return 0x1234u; }\n"
    "int d2r_register_kernel32_sync(d2r_memory *mem) { (void)mem;\n"
    "    atexit(ub_after);\n"
    "    return d2r_register_shim(\"KERNEL32.dll\", \"GetTickCount\",\n"
    "                             t_ok, 0, D2R_CONV_STDCALL); }\n")
SYNC_DECL = "int d2r_register_kernel32_sync(d2r_memory *mem);"


def sha(p: Path) -> str:
    return hashlib.sha256(p.read_bytes()).hexdigest()


def sanitizers_available(cc: str) -> bool:
    d = Path(tempfile.mkdtemp(dir=SCRATCH))
    (d / "t.c").write_text("int main(void) { return 0; }\n")
    try:
        p = subprocess.run([cc, "-fsanitize=address,undefined", str(d / "t.c"),
                            "-o", str(d / "t")], capture_output=True)
        return p.returncode == 0 and subprocess.run([str(d / "t")]).returncode == 0
    finally:
        shutil.rmtree(d, ignore_errors=True)


class BootProbeFixesTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        shutil.rmtree(SCRATCH, ignore_errors=True)
        SCRATCH.mkdir(parents=True)
        cls.cc = rb.find_cc(None)
        cls.image = SCRATCH / "synthetic.exe"
        cls.image.write_bytes(fixtures.build_pe())
        (SCRATCH / "lib.c").write_text(fixtures.LIB_C)
        obj = SCRATCH / "lib.o"
        subprocess.run([cls.cc, *rb.CFLAGS, f"-I{ROOT / 'runtime/include'}", "-c",
                        str(SCRATCH / "lib.c"), "-o", str(obj)], check=True)
        cls.lib = SCRATCH / "libsynthetic.a"
        subprocess.run(["ar", "rcs", str(cls.lib), str(obj)], check=True)
        cls.toml = SCRATCH / "boot.toml"
        cls.toml.write_text(fixtures.TOML)
        cls.required = SCRATCH / "required.txt"
        cls.required.write_text(fixtures.REQUIRED)
        cls.src, cls.inc = fixtures.write_lanes(SCRATCH / "lanes",
                                                fixtures.LANE_SRC)
        # one lane whose registered body calls exit(7): the probe must
        # report guest-exit (EXIT process-exit, rc=7), not blocked/returned
        exit_body = (
            "#include <stdlib.h>\n"
            "static uint32_t t_exit7(d2r_cpu *c, const uint32_t *a) {\n"
            "    (void)c; (void)a; exit(7);\n"
            "}\n"
            "int d2r_register_kernel32_sync(d2r_memory *mem) { (void)mem;\n"
            "    return d2r_register_shim(\"KERNEL32.dll\", \"GetTickCount\",\n"
            "                             t_exit7, 0, D2R_CONV_STDCALL); }\n")
        cls.exit_src, cls.exit_inc = fixtures.write_lanes(
            SCRATCH / "exitlane", {"kernel32_sync": (SYNC_DECL, exit_body)})

    def run_boot(self, name, *extra, src=None, inc=None, env=None, clear=True):
        out = SCRATCH / name
        if clear:
            shutil.rmtree(out, ignore_errors=True)
        argv = ["--image", str(self.image), "--lib", str(self.lib),
                "--out", str(out), "--boot-toml", str(self.toml),
                "--required", str(self.required),
                "--adapter-src-dir", str(src or self.src),
                "--adapter-inc-dir", str(inc or self.inc), *extra]
        p = subprocess.run([sys.executable, str(ROOT / "tools/recomp/run_boot.py"),
                            *argv], capture_output=True, text=True, timeout=600,
                           env=dict(os.environ, **(env or {})))
        rep = json.loads((out / "report.json").read_text()) \
            if (out / "report.json").is_file() else None
        return p, rep

    def mut_lane(self, name):
        """A private lane dir with the mutating kernel32_sync lane."""
        d = SCRATCH / name
        (d / "include/d2r").mkdir(parents=True, exist_ok=True)
        (d / "src").mkdir(parents=True, exist_ok=True)
        (d / "include/d2r/kernel32_sync_adapters.h").write_text(MUT_HDR)
        (d / "src/kernel32_sync_adapters.c").write_text(MUT_SRC)
        return d / "src", d / "include"

    # ---- provenance ---------------------------------------------------------

    def test_file_digest_and_snapshot_change(self):
        f = SCRATCH / "probe_input.txt"
        f.write_text("version 1\n")
        d1 = rb.file_digest(f)
        self.assertEqual(d1["size"], 10)
        self.assertEqual(len(d1["sha256"]), 64)
        before = rb.snapshot([f])
        f.write_text("version 2 — another agent edited me\n")
        after = rb.snapshot([f])
        self.assertEqual(rb.snapshot_changes(before, after), [str(f)])
        self.assertEqual(rb.snapshot_changes(before, before), [])
        self.assertEqual(rb.snapshot_changes(after, before), [str(f)])

    def test_snapshot_missing_file(self):
        p = SCRATCH / "definitely_not_here.bin"
        if p.exists():
            p.unlink()
        self.assertEqual(rb.file_digest(p), "missing")
        snap = rb.snapshot([p])
        # a file that appears between snapshots counts as a change
        p.write_bytes(b"appeared")
        self.assertEqual(rb.snapshot_changes(snap, rb.snapshot([p])), [str(p)])

    def test_parse_depfile(self):
        text = ("obj/00_x.o: /a/x.c /a/inc/d2r/cpu.h \\\n"
                " /a/with\\ space/h.h \\\n  /a/inc/d2r/dispatch.h\n")
        self.assertEqual(rb.parse_depfile(text),
                         ["/a/x.c", "/a/inc/d2r/cpu.h", "/a/with space/h.h",
                          "/a/inc/d2r/dispatch.h"])

    def test_frozen_inputs_bind_compiled_headers(self):
        p, rep = self.run_boot("ret", "--plan", "custom", "--entry", "0x401100",
                               "--strict")
        self.assertEqual(p.returncode, 0, p.stdout + p.stderr)
        prov = rep["provenance"]
        self.assertTrue(prov["stable"], prov["changed"])
        self.assertTrue(prov["complete"])
        self.assertTrue(rep["tree_stable"])
        self.assertTrue(rep["strict"]["pass"], rep["strict"])
        self.assertIn("final", rep["measurements"])
        files = {Path(f["live"]): f for f in prov["files"]}
        # every runtime header the build reads is bound (the old manifest
        # missed these), plus lanes, probe, runtime, lib, image, metadata
        for h in ("address_space.h", "cpu.h", "dispatch.h", "pe_image.h",
                  "teb.h", "user32shim.h", "winshim.h"):
            f = files[ROOT / "runtime/include/d2r" / h]
            self.assertTrue(f["compiled"], h)
        self.assertTrue(files[self.inc / "d2r/kernel32_memory_adapters.h"]["compiled"])
        self.assertTrue(files[rb.PROBE_SRC]["compiled"])
        for n in rb.RUNTIME:
            self.assertTrue(files[ROOT / "runtime/src" / n]["compiled"], n)
        for live, role in ((self.image, "image"), (self.lib, "lib"),
                           (self.toml, "metadata"), (self.required, "metadata")):
            self.assertEqual(files[live]["role"], role)
        # frozen bytes are the hashed bytes, read-only, and what was compiled
        out = SCRATCH / "ret"
        for live, f in files.items():
            frozen = out / f["frozen"]
            self.assertEqual(sha(frozen), f["sha256"], live)
            self.assertFalse(os.access(frozen, os.W_OK) and os.geteuid() != 0)
        units = rep["build"]["units"]
        self.assertTrue(all(u["src"].startswith(str(out / "inputs"))
                            for u in units if not u["src"].endswith("boot_lanes.c")))
        self.assertTrue(all(str(out / "inputs") in d or d.endswith("boot_lanes.c")
                            for u in units for d in u["deps"]))
        self.assertEqual(rep["dependency_binding"],
                         {"unfrozen_dependencies": {}, "units_without_depfile": []})
        self.assertIn("version", rep["compiler"])
        self.assertRegex(rep["compiler"]["driver"]["sha256"], "^[0-9a-f]{64}$")
        self.assertEqual(rep["runs"][0]["cmd"][2],
                         str(out / "inputs/image/synthetic.exe"))

    def test_live_edits_during_run_are_pending_and_fail_strict(self):
        msrc, minc = self.mut_lane("mutlane")
        rt = SCRATCH / "rt"
        shutil.rmtree(rt, ignore_errors=True)
        shutil.copytree(ROOT / "runtime/include", rt / "include")
        (rt / "src").mkdir(parents=True)
        for n in rb.RUNTIME:
            shutil.copyfile(ROOT / "runtime/src" / n, rt / "src" / n)
        extra = SCRATCH / "extra" / "helper.c"
        extra.parent.mkdir(exist_ok=True)
        extra.write_text("int d2r_boot_test_helper(void);\n"
                         "int d2r_boot_test_helper(void) { return 1; }\n")
        common = ["--plan", "custom", "--entry", "0x401100", "--strict",
                  "--runtime-dir", str(rt / "src"),
                  "--runtime-inc-dir", str(rt / "include"),
                  "--extra-src", str(extra)]
        # control: same inputs, no edits -> final, strict passes
        p, rep = self.run_boot("mut_ctl", *common, src=msrc, inc=minc)
        self.assertEqual(p.returncode, 0, p.stdout + p.stderr)
        self.assertTrue(rep["tree_stable"])
        self.assertEqual(rep["runs"][0]["parsed"]["result"], "returned eax=00001234")
        targets = [minc / "d2r/kernel32_sync_adapters.h",
                   rt / "include/d2r/dispatch.h", extra]
        originals = {t: sha(t) for t in targets}
        p, rep = self.run_boot("mut", *common, src=msrc, inc=minc,
                               env={"BOOT_TEST_MUTATE": ";".join(map(str, targets))})
        self.assertEqual(p.returncode, 1, p.stdout)          # --strict
        self.assertEqual(rep["status"], "returned")          # the plan itself
        self.assertFalse(rep["tree_stable"])
        self.assertTrue(rep["measurements"].startswith("PENDING"))
        self.assertEqual(sorted(rep["provenance"]["changed"]),
                         sorted(map(str, targets)))
        self.assertFalse(rep["strict"]["pass"])
        files = {f["live"]: f for f in rep["provenance"]["files"]}
        for t in targets:
            f = files[str(t)]
            self.assertTrue(f["compiled"], t)
            # the build used the frozen bytes, not the edited live file
            self.assertEqual(f["sha256"], originals[t])
            self.assertEqual(sha(SCRATCH / "mut" / f["frozen"]), originals[t])
            self.assertNotEqual(sha(t), originals[t])

    def test_unfrozen_dependency_fails_strict(self):
        outside = SCRATCH / "outside_hdr" / "outside.h"
        outside.parent.mkdir(exist_ok=True)
        outside.write_text("#define OUTSIDE_VALUE 3\n")
        extra = SCRATCH / "extra_abs" / "abs_include.c"
        extra.parent.mkdir(exist_ok=True)
        extra.write_text(f'#include "{outside}"\n'
                         "int d2r_boot_test_abs(void);\n"
                         "int d2r_boot_test_abs(void) { return OUTSIDE_VALUE; }\n")
        p, rep = self.run_boot("unfrozen", "--plan", "custom", "--entry",
                               "0x401100", "--strict", "--extra-src", str(extra))
        self.assertEqual(p.returncode, 1, p.stdout)
        self.assertEqual(rep["status"], "returned")
        self.assertFalse(rep["provenance"]["complete"])
        self.assertIn(str(outside.resolve()),
                      rep["dependency_binding"]["unfrozen_dependencies"])
        self.assertTrue(rep["measurements"].startswith("PENDING"))

    # ---- first report is authoritative ----------------------------------------

    def test_parse_output_keeps_first_blocker(self):
        text = ("BLOCKER kind=cpu-trap pc=00401006 where=x what=import "
                "NOPE.dll!Missing (thunk 0xfff00010) has no registered shim\n"
                "LAST 0 KERNEL32!GetTickCount ret=0040100c args= ret_eax=00001234\n"
                "BLOCKER kind=timeout seconds=1\n"   # a stale secondary line
                "LATE kind=signal sig=11\n"
                "END\n")
        res = rb.parse_output(text)
        self.assertEqual(res["blocker"]["kind"], "cpu-trap")
        self.assertEqual(res["blocker"]["import"], "NOPE!Missing")
        self.assertEqual(res["late"], ["kind=signal sig=11"])
        self.assertTrue(res["end"])

    def test_single_blocker_unchanged(self):
        res = rb.parse_output("BLOCKER kind=timeout seconds=5\nEND\n")
        self.assertEqual(res["blocker"]["kind"], "timeout")
        self.assertIsNone(res["blocker"]["import"])

    @unittest.skipUnless(sys.platform.startswith("linux"),
                         "needs GNU ld --wrap to inject a late signal")
    def test_late_signal_during_first_report(self):
        out = SCRATCH / "wrapbuild"
        shutil.rmtree(out, ignore_errors=True)
        out.mkdir(parents=True)
        wrap = out / "wrap.c"
        wrap.write_text(WRAP_C)
        lanes = rb.discover_lanes(self.src, self.inc)
        b = rb.build_probe(self.cc, out, self.lib, lanes, ROOT / "runtime/src",
                           [self.inc, ROOT / "runtime/include"], extra_src=[wrap],
                           extra_libs=["-Wl,--wrap=d2r_dispatch_get_stats"])
        self.assertTrue(b["ok"], b["errors"])
        import signal as sg
        cases = (
            # first report, entry, late signal, probe timeout, rc, END, LATE
            ("cpu-trap", "0x401000", sg.SIGALRM, 30, 3, True, False),
            ("cpu-trap", "0x401000", sg.SIGSEGV, 30, 3, False, True),
            ("memory-trap", "0x401300", sg.SIGALRM, 30, 3, True, False),
            ("timeout", "0x401200", sg.SIGSEGV, 1, 4, False, True),
            ("timeout", "0x401200", sg.SIGBUS, 1, 4, False, True),
        )
        for kind, entry, sig, to, want_rc, want_end, want_late in cases:
            with self.subTest(kind=kind, sig=int(sig)):
                p = subprocess.run(
                    [b["exe"], "--image", str(self.image), "--entry", entry,
                     "--timeout", str(to)], capture_output=True, text=True,
                    timeout=60, env=dict(os.environ, REVIEW_LATE_SIG=str(int(sig))))
                lines = p.stdout.splitlines()
                blk = [ln for ln in lines if ln.startswith("BLOCKER")]
                late = [ln for ln in lines if ln.startswith("LATE")]
                self.assertEqual(p.returncode, want_rc, p.stdout[-800:])
                self.assertEqual(len(blk), 1, blk)
                self.assertIn(f"kind={kind}", blk[0])
                self.assertEqual("END" in lines, want_end)
                self.assertEqual(bool(late), want_late, late)
                res = rb.parse_output(p.stdout)
                self.assertEqual(rb.classify(res, p.returncode, False), "blocked")
        # a fault while RESULT is being reported: never "returned"
        p = subprocess.run([b["exe"], "--image", str(self.image), "--entry",
                            "0x401100"], capture_output=True, text=True,
                           timeout=60, env=dict(os.environ,
                                                REVIEW_LATE_SIG=str(int(sg.SIGSEGV))))
        res = rb.parse_output(p.stdout)
        self.assertEqual(p.returncode, 5, p.stdout)
        self.assertTrue(res["result"])
        self.assertEqual(res["late"], ["kind=signal sig=11"])
        self.assertEqual(rb.classify(res, p.returncode, False), "late-fault (rc=5)")

        for i in range(10):
            p = subprocess.run([b["exe"], "--image", str(self.image), "--entry",
                                "0x401000"], capture_output=True, text=True,
                               timeout=10, env=dict(os.environ, REVIEW_CONCURRENT="1"))
            res = rb.parse_output(p.stdout)
            self.assertEqual(p.returncode, 3, p.stdout)
            self.assertEqual(p.stdout.count("BLOCKER "), 1)
            self.assertEqual(res["blocker"]["kind"], "cpu-trap")
            self.assertEqual(res["late"], ["kind=signal sig=4"])
            self.assertTrue(res["end"], p.stdout)

    # ---- truthful status distinction -----------------------------------------

    def test_classify_statuses(self):
        P = rb.parse_output
        self.assertEqual(rb.classify(P("RESULT returned eax=00000000\nEND\n"), 0,
                                     False), "returned")
        # a RESULT line alone is not success: rc and END must agree
        self.assertEqual(rb.classify(P("RESULT returned eax=00000000\nEND\n"), 3,
                                     False),
                         "rc-mismatch (RESULT with rc=3, end=True)")
        self.assertTrue(rb.classify(P("RESULT returned eax=0\n"), 0, False)
                        .startswith("rc-mismatch"))
        self.assertEqual(rb.classify(P("RESULT returned eax=0\nEND\n"), 23, False,
                                     {"lsan": 1}), "sanitizer-error")
        self.assertEqual(rb.classify(P("BLOCKER kind=cpu-trap pc=00401000\n"), 3,
                                     False), "blocked")
        self.assertTrue(rb.classify(P("BLOCKER kind=cpu-trap pc=00401000\n"), 0,
                                    False).startswith("rc-mismatch"))
        self.assertEqual(rb.classify(P("BLOCKER kind=timeout seconds=1\n"), 4,
                                     False), "blocked")
        self.assertEqual(rb.classify(P("EXIT process-exit in=- args=\nEND\n"), 0,
                                     False), "guest-exit")
        self.assertEqual(rb.classify(P("EXIT process-exit in=- args=\n"), 7, False),
                         "incomplete (rc=7)")
        self.assertEqual(rb.classify(P("FAIL load: bad\n"), 1, False),
                         "setup-failed")
        self.assertEqual(rb.classify(P("IMAGE base=00400000\n"), None, True),
                         "runner-timeout")
        self.assertEqual(rb.classify(P("BLOCKER kind=signal sig=11\n"), None, True),
                         "runner-timeout")
        self.assertEqual(rb.classify(P("IMAGE base=00400000\n"), 9, False),
                         "incomplete (rc=9)")

    def test_guest_exit_end_to_end(self):
        p, rep = self.run_boot("gexit", "--plan", "custom", "--entry", "0x401100",
                               src=self.exit_src, inc=self.exit_inc)
        self.assertEqual(p.returncode, 0, p.stdout + p.stderr)
        run = rep["runs"][0]
        self.assertEqual(run["status"], "guest-exit", p.stdout)
        self.assertEqual(run["rc"], 7)          # the adapter's exit(7) code
        self.assertTrue(run["ended"])
        self.assertFalse(run["timed_out"])
        self.assertEqual(run["timeout_s"], 30)
        # the import call in flight on the exiting thread
        self.assertEqual(run["parsed"]["exit"]["in"], "KERNEL32!GetTickCount")
        self.assertFalse(run["parsed"]["blocker"])
        self.assertEqual(rep["status"], "guest-exit")
        self.assertEqual(rep["first_blocker"]["status"], "guest-exit")

    def test_arg_overflow_is_usage_error_never_success(self):
        argv = ["--plan", "custom", "--entry", "0x401100"]
        for _ in range(17):                     # D2R_SHIM_MAX_ARGS is 16
            argv += ["--arg", "0x1"]
        p, rep = self.run_boot("argovf", *argv, "--strict")
        run = rep["runs"][0]
        self.assertEqual(run["rc"], 2)
        self.assertEqual(run["status"], "incomplete (rc=2)")
        self.assertFalse(run["ended"])
        self.assertFalse(run["parsed"]["result"])
        self.assertFalse(run["parsed"]["exit"])
        self.assertFalse(run["parsed"]["blocker"])
        self.assertTrue(rep["status"].startswith("incomplete"))
        self.assertEqual(p.returncode, 1)       # --strict: not returned
        self.assertIn("usage", (SCRATCH / "argovf/custom.stderr.txt").read_text())

    def _sanitized(self, name, body):
        if not sanitizers_available(self.cc):
            self.skipTest("ASan/UBSan runtime not available for this compiler")
        src, inc = fixtures.write_lanes(SCRATCH / f"{name}lane",
                                        {"kernel32_sync": (SYNC_DECL, body)})
        return self.run_boot(name, "--plan", "custom", "--entry", "0x401100",
                             "--sanitize", "--strict", src=src, inc=inc,
                             env={"ASAN_OPTIONS": "detect_leaks=0",
                                  "LSAN_OPTIONS": "suppressions=/nonexistent",
                                  "UBSAN_OPTIONS": "halt_on_error=0"})

    def test_sanitizer_leak_after_result_fails(self):
        # inherited *SAN_OPTIONS that would hide the leak are dropped
        p, rep = self._sanitized("san_leak", LEAK_BODY)
        run = rep["runs"][0]
        self.assertEqual(run["parsed"]["result"], "returned eax=00001234")
        self.assertTrue(run["ended"])
        self.assertEqual(run["status"], "sanitizer-error", run["stderr_tail"])
        self.assertIn("lsan", run["sanitizer"]["findings"])
        self.assertNotEqual(run["rc"], 0)
        self.assertEqual(rep["status"], "sanitizer-error")
        self.assertEqual(p.returncode, 1)
        self.assertIn("-fno-sanitize-recover=all", rep["build"]["flags"])

    def test_ubsan_after_result_fails(self):
        p, rep = self._sanitized("san_ub", UB_BODY)
        run = rep["runs"][0]
        self.assertEqual(run["parsed"]["result"], "returned eax=00001234")
        self.assertTrue(run["ended"])                 # UB came after END
        self.assertEqual(run["status"], "sanitizer-error", run["stderr_tail"])
        self.assertIn("ubsan", run["sanitizer"]["findings"])
        self.assertNotEqual(run["rc"], 0)
        self.assertEqual(p.returncode, 1)

    def test_nonfollowing_artifact_objects(self):
        out = SCRATCH / "safe_objects"
        out.mkdir()
        target = SCRATCH / "authored_sentinel.txt"
        target.write_text("authored sentinel\n")
        for kind in ("symlink", "hardlink", "fifo"):
            leaf = out / kind
            if kind == "symlink":
                leaf.symlink_to(target)
            elif kind == "hardlink":
                os.link(target, leaf)
            else:
                os.mkfifo(leaf)
            with self.subTest(kind=kind), self.assertRaises(rb.InputError):
                rb.write_confined(out, leaf, "must not be written")
            self.assertEqual(target.read_text(), "authored sentinel\n")
        (out / "parent_link").symlink_to(target.parent, target_is_directory=True)
        with self.assertRaises(rb.InputError):
            rb.write_confined(out, out / "parent_link" / target.name, "bad")
        with self.assertRaises(rb.InputError):
            rb.under_build(out / "parent_link")
        leaf = out / "verified.txt"
        rb.write_confined(out, leaf, "verified")
        self.assertEqual(leaf.read_text(), "verified")
        # A compiler-style output uses the already opened inode even if a
        # benign fixture replaces its pathname before the child starts.
        with self.assertRaises(rb.InputError), \
                rb.artifact_fd(out, out / "compiler.o", exclusive=True) as fd:
            (out / "compiler.o").unlink()
            (out / "compiler.o").symlink_to(target)
            subprocess.run([sys.executable, "-c",
                            "import sys; open(sys.argv[1], 'w').write('object')",
                            rb.fd_path(fd)], pass_fds=(fd,), check=True)
        self.assertEqual(target.read_text(), "authored sentinel\n")

    def test_report_cleanup_and_late_leaf_rejection(self):
        out = SCRATCH / "report_links"
        out.mkdir()
        sentinel = SCRATCH / "report_sentinel.txt"
        sentinel.write_text("keep\n")
        (out / "report.json").symlink_to(sentinel)
        removed = rb.clear_owned_outputs(out)
        self.assertIn("report.json", removed)
        rb.write_confined(out, out / "report.json", "{}")
        self.assertEqual(sentinel.read_text(), "keep\n")
        # A link introduced after cleanup must be rejected, not overwritten.
        (out / "report.json").unlink()
        (out / "report.json").symlink_to(sentinel)
        with self.assertRaises(rb.InputError):
            rb.write_confined(out, out / "report.json", "bad")
        self.assertEqual(sentinel.read_text(), "keep\n")
        frozen = rb.Frozen(out / "inputs")
        dest = out / "inputs" / "fixture.c"
        dest.parent.mkdir()
        dest.symlink_to(sentinel)
        with self.assertRaises(rb.InputError):
            frozen.add(sentinel, "unit", dest)
        self.assertEqual(sentinel.read_text(), "keep\n")

    def test_unspecified_registrar_arity_rejected(self):
        self.assertIsNone(rb.classify_params(""))
        self.assertEqual(rb.classify_params("void"), "void")
        self.assertEqual(rb.classify_params("d2r_memory *mem"), "mem")
        for params in ("int", "void *", "const d2r_memory *", "d2r_memory **",
                       "d2r_memory *mem, int x", "..."):
            self.assertIsNone(rb.classify_params(params), params)
        src, inc = fixtures.write_lanes(SCRATCH / "oldstyle", {
            "kernel32_sync": ("int d2r_register_kernel32_sync();\n"
                              "int d2r_register_extra();\n",
                              "int d2r_register_kernel32_sync(void) { return 0; }\n")})
        lanes = rb.discover_lanes(src, inc)
        row = next(r for r in lanes if r["lane"] == "kernel32_sync")
        self.assertEqual(row["status"], "unsupported-signature")
        self.assertEqual(row["other_register_signatures"]["d2r_register_extra"],
                         "int d2r_register_extra()")
        with self.assertRaises(rb.InputError):
            rb.registrar_calls(lanes, ["d2r_register_extra"])
        self.assertNotIn("int d2r_register_kernel32_sync(void)", rb.gen_lanes_c(lanes))

    def test_claim_publication_and_busy_ring(self):
        out = SCRATCH / "report_state"
        out.mkdir()
        # Include the authored probe to reach private state; section GC drops
        # unrelated loader/guest code. Inject a fatal signal immediately after
        # the successful CAS, before claim() returns to its caller.
        source = r"""#define _GNU_SOURCE
#include <stdatomic.h>
static int injected_cas(atomic_int *, int *, int);
#undef atomic_compare_exchange_strong
#define atomic_compare_exchange_strong(p,e,v) injected_cas(p,e,v)
#define main unused_probe_main
#include "PROBE_PATH"
#undef main
static int inject;
static int injected_cas(atomic_int *p, int *e, int v) {
    int won = atomic_compare_exchange_strong_explicit(p,e,v,
                      memory_order_seq_cst,memory_order_seq_cst);
    if (won && inject) on_signal(SIGILL);
    return won;
}
d2r_dispatch_stats d2r_dispatch_get_stats(void) {
    d2r_dispatch_stats st = {0}; return st;
}
int main(int argc, char **argv) {
    (void)argv;
    if (argc > 2) {
        FILE *f = trace_open(argv[2], -1);
        if (!f) return 2;
        fputs("trace\n", f); fclose(f); return 0;
    }
    if (argc > 1) { inject = 1; claim(3); return 99; }
    g_slot_count = 1;
    strcpy(g_slots[0].dll, "AUTHORED");
    strcpy(g_slots[0].name, "BusyRing");
    atomic_store(&g_slots[0].calls, 1);
    atomic_store(&g_seq, 1);
    pthread_mutex_lock(&g_ring_lock);
    dump_tail(0);
    pthread_mutex_unlock(&g_ring_lock);
    return 0;
}
""".replace("PROBE_PATH", str(ROOT / "platform/host/boot_probe.c"))
        c = out / "state.c"
        c.write_text(source)
        exe = out / "state"
        cmd = [self.cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-O1",
               "-ffunction-sections", "-fdata-sections", "-Wl,--gc-sections",
               f"-I{ROOT / 'runtime/include'}", str(c), "-pthread", "-o", str(exe)]
        p = subprocess.run(cmd, capture_output=True, text=True)
        self.assertEqual(p.returncode, 0, p.stderr)
        p = subprocess.run([str(exe)], capture_output=True, text=True, timeout=10)
        self.assertEqual(p.returncode, 0, p.stderr)
        self.assertNotIn("LAST ", p.stdout)
        self.assertIn("WARN ring details omitted", p.stdout)
        self.assertIn("COUNT AUTHORED!BusyRing 1", p.stdout)
        p = subprocess.run([str(exe), "inject"], capture_output=True, text=True, timeout=10)
        self.assertEqual(p.returncode, 3, p.stdout + p.stderr)
        self.assertIn("LATE kind=signal", p.stdout)
        self.assertIn("first report interrupted before publication", p.stdout)
        self.assertNotIn("END", p.stdout)

        sentinel = out / "trace_sentinel"
        sentinel.write_text("keep")
        link = out / "trace_link"
        link.symlink_to(sentinel)
        parent_link = out / "parent_link"
        parent_link.symlink_to(out, target_is_directory=True)
        for path in (link, parent_link / "trace_sentinel", sentinel):
            p = subprocess.run([str(exe), "trace", str(path)],
                               capture_output=True, text=True, timeout=10)
            self.assertEqual(p.returncode, 2, p.stdout + p.stderr)
            self.assertEqual(sentinel.read_text(), "keep")
        p = subprocess.run([str(exe), "trace", str(out / "new_trace")],
                           capture_output=True, text=True, timeout=10)
        self.assertEqual(p.returncode, 0, p.stderr)
        self.assertEqual((out / "new_trace").read_text(), "trace\n")

    # ---- fresh outputs and confinement -------------------------------------------

    def test_confinement_records_artifacts_under_out(self):
        p, rep = self.run_boot("conf", "--plan", "custom", "--entry", "0x401100")
        conf = rep["confinement"]
        self.assertTrue(conf["under_build"])
        self.assertTrue(conf["ok"])
        self.assertTrue(conf["out"].startswith(str((ROOT / "build").resolve())))
        paths = [a["path"] for a in conf["artifacts"]]
        self.assertIn("boot_lanes.c", paths)
        self.assertIn("custom.stdout.txt", paths)
        self.assertGreater(conf["frozen_inputs"]["files"], 10)
        for a in conf["artifacts"]:
            rel = Path(a["path"])
            self.assertFalse(rel.is_absolute())
            self.assertFalse(".." in rel.parts)
            self.assertTrue((Path(conf["out"]) / rel).is_file())

    def test_rerun_is_fresh_and_nested_symlink_not_followed(self):
        out = SCRATCH / "stale"
        p, rep = self.run_boot("stale", "--plan", "custom", "--entry", "0x401100",
                               "--trace")
        self.assertTrue((out / "custom.trace.txt").is_file())
        (out / "sandbox/custom/left_by_previous_guest.txt").write_text("stale\n")
        (out / "nested_user_dir").mkdir(exist_ok=True)
        (out / "nested_user_dir/keep.txt").write_text("not runner-owned\n")
        outside = Path(tempfile.mkdtemp(prefix="d2r_boot_escape_", dir=SCRATCH))
        try:
            shutil.rmtree(out / "obj")
            (out / "obj").symlink_to(outside, target_is_directory=True)
            p, rep = self.run_boot("stale", "--plan", "custom", "--entry",
                                   "0x401100", "--strict", clear=False)
            self.assertEqual(p.returncode, 0, p.stdout + p.stderr)
            self.assertEqual(list(outside.iterdir()), [])      # nothing escaped
        finally:
            shutil.rmtree(outside, ignore_errors=True)
        self.assertFalse((out / "obj").is_symlink())
        self.assertIn("obj", rep["cleared_previous_outputs"])
        arts = [a["path"] for a in rep["confinement"]["artifacts"]]
        self.assertNotIn("custom.trace.txt", arts)
        self.assertFalse((out / "custom.trace.txt").exists())
        self.assertEqual(list((out / "sandbox/custom").iterdir()), [])
        self.assertNotIn("nested_user_dir/keep.txt", arts)
        self.assertTrue((out / "nested_user_dir/keep.txt").is_file())
        self.assertGreaterEqual(rep["confinement"]["preexisting_untouched"], 1)

    def test_guest_symlink_escape_fails_confinement(self):
        msrc, minc = self.mut_lane("linklane")
        link = SCRATCH / "esc" / "sandbox" / "custom" / "escape"
        p, rep = self.run_boot("esc", "--plan", "custom", "--entry", "0x401100",
                               "--strict", src=msrc, inc=minc,
                               env={"BOOT_TEST_SYMLINK": str(link),
                                    "BOOT_TEST_SYMLINK_TARGET": str(self.src)})
        self.assertEqual(rep["runs"][0]["status"], "returned")
        self.assertFalse(rep["confinement"]["ok"])
        self.assertEqual([e["target"] for e in rep["confinement"]["escapes"]], [str(self.src)])
        self.assertEqual(p.returncode, 1, p.stdout)

    def test_explicit_root_must_be_fresh(self):
        root = SCRATCH / "used_root"
        root.mkdir(exist_ok=True)
        (root / "old.txt").write_text("x\n")
        p, rep = self.run_boot("rootcheck", "--plan", "custom", "--entry",
                               "0x401100", "--root", str(root))
        self.assertEqual(p.returncode, 2)
        self.assertIn("absent or an empty", p.stdout)

    # ---- lanes and registrars -------------------------------------------------------

    def test_lane_issues_and_registrar_gaps(self):
        p, rep = self.run_boot("issues", "--no-run")
        self.assertEqual(p.returncode, 0, p.stdout + p.stderr)
        self.assertEqual(rep["lane_issues"], {
            "kernel32_process": "absent", "advapi": "absent",
            "user32": "absent", "gdi32": "absent",
            "kernel32_text": "unsupported-signature",
            "misc": "no-register-function"})
        gaps = {g["function"]: g for g in rep["registrar_gaps"]}
        self.assertEqual(set(gaps), {"d2r_register_kernel32_memory_extras",
                                     "d2r_register_kernel32_memory_ordinals"})
        self.assertIn("never guessed",
                      gaps["d2r_register_kernel32_memory_ordinals"]["reason"])
        self.assertIn("registrar gap:", p.stdout)

    def test_requested_registrar_called_and_argument_one_refused(self):
        p, rep = self.run_boot("callreg", "--plan", "custom", "--entry", "0x401100",
                               "--call-registrar",
                               "d2r_register_kernel32_memory_extras")
        self.assertEqual(p.returncode, 0, p.stdout + p.stderr)
        lanes = {x["lane"]: x for x in rep["runs"][0]["parsed"]["lanes"]}
        row = lanes["kernel32_memory:d2r_register_kernel32_memory_extras"]
        self.assertEqual((row["status"], row["rc"]), ("requested", "41"))
        self.assertEqual([g["function"] for g in rep["registrar_gaps"]],
                         ["d2r_register_kernel32_memory_ordinals"])
        p, rep = self.run_boot("callreg_bad", "--plan", "custom", "--entry",
                               "0x401100", "--call-registrar",
                               "d2r_register_kernel32_memory_ordinals")
        self.assertEqual(p.returncode, 2)
        self.assertIn("never guessed", p.stdout)


def tearDownModule():
    if not os.environ.get("D2R_KEEP_SCRATCH"):
        shutil.rmtree(SCRATCH, ignore_errors=True)
        shutil.rmtree(fixtures.SCRATCH, ignore_errors=True)  # its import made one


if __name__ == "__main__":
    unittest.main(verbosity=2)
