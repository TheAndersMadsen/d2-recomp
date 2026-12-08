#!/usr/bin/env python3
"""Asset-free runner dependency checks; real links, no archive or guest execution.

Run with: nice -n 10 python3 -B tests/astra_wave47/boot_dependencies_test.py
All evidence is retained in a unique build/w47-boot-runner/dependencies-* directory.
"""
from __future__ import annotations

import contextlib
import io
import json
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/recomp"))
import run_boot as rb

ADDED = ("font_raster.c", "font_tbl.c", "dc6.c", "tbl.c")
# These provide only the lifted-library interface, not replacement runtime code.
LIB_SOURCE = '''#include "d2r/dispatch.h"
const d2r_target g_d2r_targets[1] = {{0}};
const uint32_t g_d2r_target_count = 0;
const d2r_import_contract g_d2r_import_contracts[1] = {{0}};
const uint32_t g_d2r_import_contract_count = 0;
'''


class BootDependenciesTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        base = ROOT / "build/w47-boot-runner"
        base.mkdir(parents=True, exist_ok=True)
        cls.scratch = Path(tempfile.mkdtemp(prefix="dependencies-", dir=base))
        print(f"EVIDENCE {cls.scratch}", flush=True)

    def test_missing_dependencies_reported_before_build(self):
        for name in ADDED:
            with self.subTest(missing=name):
                case = self.scratch / f"missing-{name}"
                runtime = case / "runtime"
                runtime.mkdir(parents=True)
                # No parser or compiler should read these placeholders.
                placeholder = case / "placeholder"
                placeholder.write_text("authored unused placeholder\n")
                for unit in rb.RUNTIME:
                    if unit != name:
                        (runtime / unit).write_text("/* unused */\n")
                out = case / "out"
                with contextlib.redirect_stdout(io.StringIO()):
                    rc = rb.main(["--no-run", "--out", str(out),
                                  "--image", str(placeholder), "--lib", str(placeholder),
                                  "--runtime-dir", str(runtime)])
                report = json.loads((out / "report.json").read_text())
                self.assertEqual(rc, 2)
                self.assertEqual(report["status"], "missing-inputs")
                self.assertEqual(report["missing"], [str(runtime / name)])
                self.assertFalse((out / "obj").exists())

    def test_real_default_and_duplicate_extra_links(self):
        for compiler in ("gcc", "clang"):
            with self.subTest(compiler=compiler):
                cc = shutil.which(compiler)
                self.assertIsNotNone(cc, f"required verification compiler: {compiler}")
                out = self.scratch / compiler
                out.mkdir()
                frozen = rb.Frozen(out / "inputs")
                inc = frozen.add_tree(ROOT / "runtime/include", "*.h", "header")
                runtime = frozen.dir_for(ROOT / "runtime/src")
                for name in rb.RUNTIME:
                    frozen.add(ROOT / "runtime/src" / name, "unit")
                for src in sorted((ROOT / "runtime/src").glob("*_adapters.c")):
                    frozen.add(src, "unit")
                for src_dir in (ROOT / "runtime/src", rb.PROBE_SRC.parent):
                    for header in sorted(src_dir.glob("*.h")):
                        frozen.add(header, "header")
                probe = frozen.add(rb.PROBE_SRC, "unit")
                for name in rb.PROBE_UNITS:
                    frozen.add(rb.PROBE_SRC.parent / name, "unit")
                lanes = rb.discover_lanes(runtime, inc)
                library_source = out / "library_interface.c"
                library_source.write_text(LIB_SOURCE)
                obj = out / "library_interface.o"
                result = subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror",
                                         f"-I{inc}", "-c", str(library_source), "-o", str(obj)],
                                        capture_output=True, text=True)
                self.assertEqual(result.returncode, 0, result.stderr)
                before = {r["live"]: {"size": r["size"], "sha256": r["sha256"]}
                          for r in frozen.by_frozen.values()}
                before.update(rb.snapshot([Path(rb.__file__), Path(__file__)]))
                for duplicate in (False, True):
                    dest = out / ("duplicate" if duplicate else "default")
                    dest.mkdir()
                    extras = []
                    if duplicate:
                        extras = [runtime / n for n in ADDED] * 2
                        # Alias to a default source; identity is not a basename.
                        alias = out / "font-alias.c"
                        alias.symlink_to(runtime / "font_raster.c")
                        extras.append(alias)
                        adapter = next(r for r in lanes if r["status"] == "linked")
                        extras += [Path(adapter["source"])] * 2
                        # Distinct same-name sources must both survive deduplication.
                        for i in range(2):
                            extra = out / f"extra{i}" / "tbl.c"
                            extra.parent.mkdir()
                            extra.write_text(f"int authored_extra_{i}(void) {{ return {i}; }}\n")
                            extras.append(frozen.add(extra, "unit"))
                    build = rb.build_probe(cc, dest, obj, lanes, runtime, [inc],
                                           extras, probe_src=probe)
                    (dest / "build.json").write_text(json.dumps(build, indent=2))
                    self.assertTrue(build["ok"], build["errors"])
                    self.assertEqual(build["warnings"], [])
                    paths = [Path(u["src"]).resolve() for u in build["units"]]
                    self.assertEqual(len(paths), len(set(paths)))
                    for name in ADDED:
                        self.assertEqual(paths.count(runtime / name), 1)
                    if duplicate:
                        self.assertEqual(sum(p.name == "tbl.c" for p in paths), 3)
                        for unit in build["units"]:
                            if Path(unit["src"]).parent == runtime:
                                expected = [] if Path(unit["src"]).name in rb.RUNTIME else rb.RENAME
                                self.assertEqual([x for x in unit["artifact_argv"] if x in rb.RENAME],
                                                 expected)
                    provenance = rb.bind_dependencies(build, frozen, dest)
                    self.assertEqual(provenance, {"unfrozen_dependencies": {},
                                                  "units_without_depfile": []})
                    if not duplicate:
                        # Negative controls prove each added object is necessary
                        # to resolve the real probe/runtime closure.
                        for name in ADDED:
                            unit = next(u for u in build["units"] if Path(u["src"]).name == name)
                            argv = unit["artifact_argv"]
                            omit = argv[argv.index("-o") + 1]
                            link = [x for x in build["link_artifact_argv"] if x != omit]
                            link[-1] = str(dest / f"without-{name}")
                            failed = subprocess.run(link, capture_output=True, text=True)
                            (dest / f"without-{name}.stderr.txt").write_text(failed.stderr)
                            self.assertNotEqual(failed.returncode, 0, name)
                            self.assertIn("undefined reference", failed.stderr)
                    print(f"PASS {compiler} {'duplicate-extra' if duplicate else 'default'} "
                          f"link: {len(paths)} units, zero warnings, frozen dependencies", flush=True)
                after = rb.snapshot(before)
                drift = rb.snapshot_changes(before, after)
                (out / "provenance.json").write_text(json.dumps(
                    {"before": before, "after": after, "drift": drift,
                     "frozen": list(frozen.by_frozen.values())}, indent=2))
                self.assertEqual(drift, [], f"live source drift: {drift}")


if __name__ == "__main__":
    unittest.main(verbosity=2)
