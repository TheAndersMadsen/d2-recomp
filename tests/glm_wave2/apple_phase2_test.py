#!/usr/bin/env python3
"""Wave44 Apple phase-2 lane: real-SDL3-header compile checks + CMake lint round 2.

Successor to tests/glm_wave2/apple_shell_test.py (kept untouched, still
green). Two verification groups over the platform/apple package, all
stdlib:

1. Real-header compile checks. Unlike the shell lane's generated stub,
   this lane requires the host SDL3 dev headers (pkg-config sdl3). Five
   Linux-compilable sources are compiled with gcc AND clang at C11
   -Wall -Wextra -Werror -fno-strict-aliasing, in two phases each
   (-fsyntax-only and full -c codegen into a unique ignored
   build/glm2-apple-phase2/ run dir): the shell pair app_main.c and
   display_check.c re-checked against REAL headers, plus the phase-2 set
   apple_controls.c, apple_input_sdl.c and apple_user32_input.c.
   display_check.c is additionally codegen'd without SDL_MAIN_NOIMPL,
   mirroring the d2r-shell-check target configuration.
   platform/shell/sdl_shell.c (read-only, outside this lane's ownership)
   is compiled with -DD2R_HAVE_SDL3=1 and EXPECTED to fail: it references
   a non-existent struct member (sh->backend_ctx_placeholder; the real
   object is the file-scope sh_backend_ctx_placeholder), a hard error
   under both compilers unrelated to SDL3. The failure is pinned: a
   future fix flips this test loudly instead of silently staying red.

2. CMake structural lint round 2. Round 1 (shell lane) proved balanced
   blocks and that concretely referenced files exist. Round 2 validates
   the target source inventories against the real tree in both
   directions -- every top-level platform/apple .c/.m is listed somewhere,
   every listed apple-dir source exists, d2rapple_controls carries
   exactly the input trio, the ${D2R_APP_TARGET} executable is a
   MACOSX_BUNDLE whose sources exist and which links only defined d2r
   libraries -- plus install()/bundle sanity: install() appears only in
   d2r_apple_package and only ever bundles the app with a COMPONENT;
   check binaries and the game library are never installed; the license
   text and the generated Metal library land in bundle Resources; the
   CPack DragNDrop block stays inside d2r_apple_package with its package
   directory bound to the build tree.

What this still cannot prove on this host (no Xcode, no Metal compiler,
no simulator, no device): MSL compilation, Objective-C, bundle/signing
behaviour, or any Apple execution. See docs/platform/apple.md.

Run: python3 tests/glm_wave2/apple_phase2_test.py   (nonzero exit on failure)
"""
from __future__ import annotations

import itertools
import os
import re
import shutil
import subprocess
import time
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
APPLE = ROOT / "platform" / "apple"
OUTBASE = ROOT / "build" / "glm2-apple-phase2"

# d2r_c11() in platform/apple/CMakeLists.txt: C11, warnings as errors.
BASE_FLAGS = ("-std=c11", "-Wall", "-Wextra", "-Werror",
              "-fno-strict-aliasing")
BASE_INCLUDES = (f"-I{APPLE}",
                 f"-I{ROOT / 'platform' / 'host'}",
                 f"-I{ROOT / 'runtime' / 'include'}")

# (source relative to ROOT, extra flags) -- mirrors the CMake target that
# builds each file on Linux (d2r-app-entry-check adds SDL_MAIN_NOIMPL and
# -UNDEBUG; the controls library adds neither).
REAL_HEADER_SOURCES = (
    ("platform/apple/app_main.c", ("-DSDL_MAIN_NOIMPL=1", "-UNDEBUG")),
    ("platform/apple/display_check.c", ("-DSDL_MAIN_NOIMPL=1", "-UNDEBUG")),
    ("platform/apple/apple_controls.c", ()),
    ("platform/apple/apple_input_sdl.c", ()),
    ("platform/apple/apple_user32_input.c", ()),
)

# platform/shell/sdl_shell.c is other-lane (read-only). Under real SDL3
# headers it fails to compile for a non-SDL reason: line 93 passes
# &sh->backend_ctx_placeholder but the struct has no such member (the
# defined object is the file-scope sh_backend_ctx_placeholder). Pinned so
# the finding cannot rot silently in either direction.
SDL_SHELL_SOURCE = "platform/shell/sdl_shell.c"
SDL_SHELL_EXPECTED = "backend_ctx_placeholder"


def unique_run_dir(label: str) -> Path:
    """Fresh per-run output dir so concurrent runs never race."""
    path = OUTBASE / f"{label}-{time.strftime('%Y%m%d-%H%M%S')}-{os.getpid()}"
    path.mkdir(parents=True, exist_ok=True)
    return path


def sdl3_cflags() -> list[str]:
    """Real SDL3 dev-header discovery; raises SkipTest when unavailable."""
    pkgconf = shutil.which("pkg-config")
    if pkgconf is None:
        raise unittest.SkipTest("pkg-config not installed; cannot locate "
                                "real SDL3 headers")
    proc = subprocess.run([pkgconf, "--cflags", "sdl3"],
                          capture_output=True, text=True, timeout=30)
    if proc.returncode != 0:
        raise unittest.SkipTest(
            "real SDL3 headers required (pkg-config sdl3 failed): "
            f"{proc.stderr.strip()}")
    return proc.stdout.split()


# ---------------------------------------------------------------------------
# CMake text helpers. These mirror tests/glm_wave2/apple_shell_test.py;
# duplicated rather than imported so this suite stays runnable from any
# working directory even if the shell lane file moves.
# ---------------------------------------------------------------------------

def _strip_cmake_comments(text: str) -> str:
    """Remove # comments while preserving quoted strings and line structure."""
    out = []
    i, n = 0, len(text)
    while i < n:
        ch = text[i]
        if ch == '#':
            while i < n and text[i] != '\n':
                i += 1
        elif ch == '"':
            out.append(ch)
            i += 1
            while i < n and text[i] != '"':
                if text[i] == '\\' and i + 1 < n:
                    out.append(text[i:i + 2])
                    i += 2
                else:
                    out.append(text[i])
                    i += 1
            if i < n:
                out.append('"')
                i += 1
        else:
            out.append(ch)
            i += 1
    return ''.join(out)


def _cmake_strings(text: str) -> list[str]:
    stripped = _strip_cmake_comments(text)
    return re.findall(r'"((?:[^"\\]|\\.)*)"', stripped)


def _cmake_call_spans(code: str, name: str) -> list[str]:
    """Argument text of every name(...) call, honouring nested parentheses."""
    spans = []
    for match in re.finditer(rf'\b{name}\s*\(', code):
        depth = 1
        i = match.end()
        while i < len(code) and depth:
            if code[i] == '(':
                depth += 1
            elif code[i] == ')':
                depth -= 1
            i += 1
        spans.append(code[match.end():i - 1])
    return spans


def _cmake_live(text: str) -> str:
    """Comment-stripped text with string contents INTACT.

    Use this for call-span discovery when a span's quoted arguments are
    inspected afterwards (spans cut from _cmake_code carry blanked ""
    placeholders instead of real tokens).
    """
    return _strip_cmake_comments(text)


def cmake_files() -> list[Path]:
    return [APPLE / "CMakeLists.txt"] + sorted((APPLE / "cmake").glob("*.cmake"))


def _apple_dir_source(token: str) -> str | None:
    """platform/apple-relative path for tokens pointed at the apple dir.

    Returns None for tokens referencing ${D2R_ROOT} (runtime / platform
    host sources), paths escaping the apple dir ("../.."), generator paths
    under ${CMAKE_CURRENT_BINARY_DIR}, or anything unresolvable.
    """
    for var in ("${D2R_APPLE_DIR}", "${CMAKE_CURRENT_SOURCE_DIR}"):
        if token.startswith(var + "/"):
            rest = token[len(var) + 1:]
            if "${" not in rest and not rest.startswith(".."):
                return rest
    return None


_RUN_SEQ = itertools.count(1)


def unique_run_dir(label: str) -> Path:
    """Fresh per-run output dir so concurrent runs never race.

    The monotonic suffix also keeps consecutive calls unique within one
    process even inside the same second.
    """
    path = OUTBASE / (f"{label}-{time.strftime('%Y%m%d-%H%M%S')}-"
                      f"{os.getpid()}-{next(_RUN_SEQ)}")
    path.mkdir(parents=True, exist_ok=False)
    return path


# ---------------------------------------------------------------------------
# Group 1: real-SDL3-header compile checks.
# ---------------------------------------------------------------------------

class RealHeaderCompileTest(unittest.TestCase):
    """gcc + clang against the host's installed SDL3 headers, no stubs."""

    @classmethod
    def setUpClass(cls):
        cls.cflags = sdl3_cflags()
        cls.compilers = []
        for name in ("gcc", "clang"):
            binary = shutil.which(name)
            if binary is not None:
                cls.compilers.append((name, binary))
        if not cls.compilers:
            raise unittest.SkipTest("neither gcc nor clang installed")

    @classmethod
    def tearDownClass(cls):
        # Run dirs stay under ignored build/ (fleet convention keeps them
        # for reproduction); no cleanup that could race a concurrent run.
        return

    def _run(self, compiler: str, source: str, extra: tuple[str, ...],
             mode: str, rundir: Path) -> subprocess.CompletedProcess:
        binary = shutil.which(compiler)
        assert binary, compiler
        cmd = [binary, *BASE_FLAGS, *extra]
        if mode == "syntax":
            cmd.append("-fsyntax-only")
        else:  # codegen: full -c compile, object under the unique run dir
            obj = rundir / f"{Path(source).stem}-{compiler}.o"
            cmd += ["-c", "-o", str(obj)]
        cmd += [*BASE_INCLUDES, *self.cflags, str(ROOT / source)]
        return subprocess.run(cmd, capture_output=True, text=True,
                              timeout=300)

    def test_sdl3_is_real_and_at_least_3_2(self):
        proc = subprocess.run(
            [shutil.which("pkg-config"), "--modversion", "sdl3"],
            capture_output=True, text=True, timeout=30)
        self.assertEqual(proc.returncode, 0, proc.stderr)
        version = tuple(int(part) for part in proc.stdout.strip().split(".")
                        if part.isdigit())
        self.assertTrue(version >= (3, 2),
                        f"SDL3 {proc.stdout.strip()} predates the CMake "
                        f"find_package(SDL3 3.2 REQUIRED) floor")

    def test_apple_sources_compile_against_real_headers(self):
        rundir = unique_run_dir("real-headers")
        for compiler, _ in self.compilers:
            for source, extra in REAL_HEADER_SOURCES:
                for mode in ("syntax", "codegen"):
                    with self.subTest(compiler=compiler, source=source,
                                      phase=mode):
                        proc = self._run(compiler, source, extra, mode,
                                         rundir)
                        self.assertEqual(
                            proc.returncode, 0,
                            f"{compiler} {mode} failed for {source}:\n"
                            f"{proc.stdout}\n{proc.stderr}")
        objects = list(rundir.glob("*.o"))
        self.assertEqual(len(objects), 10,
                         "expected 10 codegen objects (5 sources x gcc/"
                         "clang)")

    def test_display_check_plain_build_matches_d2r_shell_check(self):
        # d2r-shell-check compiles display_check.c WITHOUT SDL_MAIN_NOIMPL;
        # the shell lane only ever exercised the -DSDL_MAIN_NOIMPL=1 form.
        rundir = unique_run_dir("shell-check-plain")
        for compiler, _ in self.compilers:
            with self.subTest(compiler=compiler):
                proc = self._run(compiler, "platform/apple/display_check.c",
                                 ("-UNDEBUG",), "codegen", rundir)
                self.assertEqual(
                    proc.returncode, 0,
                    f"{compiler} codegen failed for display_check.c "
                    f"without SDL_MAIN_NOIMPL:\n{proc.stdout}\n{proc.stderr}")

    def test_sdl_shell_compiles_clean_against_real_headers(self):
        # READ-ONLY source owned by no wave-44 lane. Fixed 2026-10-08 (root):
        # line 93 now passes the file-scope &sh_backend_ctx_placeholder, so
        # the file compiles against real SDL3 headers. If this regresses,
        # restore the pin pattern: assert failure mentioning the offending
        # token and re-open the finding in docs/platform/apple.md.
        rundir = unique_run_dir("sdl-shell-clean")
        for compiler, _ in self.compilers:
            with self.subTest(compiler=compiler):
                proc = self._run(compiler, SDL_SHELL_SOURCE,
                                 ("-DD2R_HAVE_SDL3=1",), "syntax", rundir)
                self.assertEqual(
                    proc.returncode, 0,
                    f"{SDL_SHELL_SOURCE} regressed against real SDL3 "
                    f"headers:\n{proc.stdout}\n{proc.stderr}")
                self.assertNotIn(
                    "backend_ctx_placeholder", proc.stderr,
                    f"{SDL_SHELL_SOURCE} fails for the OLD pinned reason; "
                    f"a new regression may be hiding:\n"
                    f"{proc.stdout}\n{proc.stderr}")

    def test_run_dirs_unique_and_inside_ignored_build_tree(self):
        rundir = unique_run_dir("layout")
        self.assertTrue(str(rundir).startswith(str(ROOT / "build")),
                        "run dirs must stay under the ignored build/ tree")
        self.assertIn("glm2-apple-phase2", str(rundir))
        marker = rundir / "probe"
        marker.write_text("x", encoding="utf-8")
        other = unique_run_dir("layout")
        self.assertNotEqual(rundir, other, "run dirs must be unique")


# ---------------------------------------------------------------------------
# Group 2: CMake lint round 2 -- target inventories vs the real tree.
# ---------------------------------------------------------------------------

class CMakeInventoryTest(unittest.TestCase):
    """Every apple source listed, every listed apple source real."""

    @classmethod
    def setUpClass(cls):
        cls.files = cmake_files()
        cls.texts = {p: p.read_text(encoding="utf-8") for p in cls.files}
        cls.lives = {p: _cmake_live(t) for p, t in cls.texts.items()}

    def _add_library_span(self, target: str) -> str:
        for live in self.lives.values():
            for span in _cmake_call_spans(live, "add_library"):
                if span.strip().startswith(target + " "):
                    return span
        self.fail(f"add_library({target} ...) not found in the apple CMake")

    def test_every_apple_platform_source_is_listed(self):
        actual = sorted(p.name for pattern in ("*.c", "*.m")
                        for p in APPLE.glob(pattern))
        self.assertGreaterEqual(len(actual), 11, "apple tree inventory shrank")
        listed = set()
        for text in self.texts.values():
            for token in _cmake_strings(text):
                rel = _apple_dir_source(token)
                if rel is not None:
                    listed.add(Path(rel).name)
        unlisted = [name for name in actual if name not in listed]
        self.assertEqual(
            unlisted, [],
            "top-level platform/apple sources missing from the CMake "
            "inventory (explicit lists only, never glob)")

    def test_listed_apple_dir_sources_exist(self):
        checked = 0
        for path, text in self.texts.items():
            for token in _cmake_strings(text):
                rel = _apple_dir_source(token)
                if rel is None:
                    continue
                with self.subTest(file=path.name, source=rel):
                    self.assertTrue((APPLE / rel).is_file(),
                                    f"listed apple source missing on disk: "
                                    f"{rel}")
                checked += 1
        self.assertGreaterEqual(checked, 15, "inventory resolution collapsed")

    def test_controls_target_lists_exactly_the_input_trio(self):
        span = self._add_library_span("d2rapple_controls")
        sources = sorted(Path(_apple_dir_source(token)).name
                         for token in _cmake_strings(span)
                         if _apple_dir_source(token)
                         and token.endswith(".c"))
        self.assertEqual(
            sources,
            ["apple_controls.c", "apple_input_sdl.c",
             "apple_user32_input.c"],
            "d2rapple_controls inventory drifted from the input trio")

    def test_app_executable_is_bundle_with_existing_sources(self):
        bundles = [span for live in self.lives.values()
                   for span in _cmake_call_spans(live, "add_executable")
                   if "MACOSX_BUNDLE" in span]
        self.assertEqual(len(bundles), 1,
                         "exactly one MACOSX_BUNDLE executable expected")
        self.assertIn("${D2R_APP_TARGET}", bundles[0])
        self.assertIn("app_main.c", bundles[0])
        self.assertTrue((APPLE / "app_main.c").is_file())
        target_sources = [
            token for live in self.lives.values()
            for span in _cmake_call_spans(live, "target_sources")
            if span.strip().startswith("${D2R_APP_TARGET}")
            for token in _cmake_strings(span)]
        self.assertIn("${D2R_APPLE_DIR}/apple_platform.m", target_sources,
                      "the Objective-C platform layer must stay on the app "
                      "target")

    def test_app_links_only_defined_d2r_libraries(self):
        defined = set()
        for live in self.lives.values():
            for span in _cmake_call_spans(live, "add_library"):
                name = span.strip().split(None, 1)[0]
                if name.startswith("d2r"):
                    defined.add(name)
        link_spans = [span for live in self.lives.values()
                      for span in _cmake_call_spans(live,
                                                    "target_link_libraries")
                      if span.strip().startswith("${D2R_APP_TARGET}")]
        self.assertTrue(link_spans,
                        "app target_link_libraries calls not found")
        linked = set()
        for span in link_spans:
            linked.update(
                word for word in re.findall(r"[A-Za-z0-9_:.-]+", span)
                if word.startswith("d2r") and "$" not in word
                and not word.endswith("_"))
        undefined = linked - defined
        self.assertEqual(undefined, set(),
                         "app links d2r libraries that are never defined")
        self.assertTrue(
            {"d2rshell", "d2rapple_session"} <= linked,
            "app must link the SDL shell and the session coordinator")


# ---------------------------------------------------------------------------
# Group 2b: install()/bundle sanity rules.
# ---------------------------------------------------------------------------

class CMakeInstallBundleTest(unittest.TestCase):
    """install() only bundles the app; packaging stays in its function."""

    @classmethod
    def setUpClass(cls):
        cls.files = cmake_files()
        cls.texts = {p: p.read_text(encoding="utf-8") for p in cls.files}
        cls.lives = {p: _cmake_live(t) for p, t in cls.texts.items()}

    def test_install_only_in_package_function_and_bundle_only(self):
        install_spans = []
        for path, live in self.lives.items():
            spans = _cmake_call_spans(live, "install")
            if spans and path.name != "AbyssBuild.cmake":
                self.fail(f"install() outside cmake/AbyssBuild.cmake in "
                          f"{path.name}")
            install_spans += spans
        self.assertGreaterEqual(len(install_spans), 1,
                                "the app bundle install rule disappeared")
        for span in install_spans:
            for needle in ("TARGETS", "BUNDLE", "DESTINATION", "COMPONENT"):
                with self.subTest(span=span.strip(), need=needle):
                    self.assertIn(needle, span)
            for banned in ("d2r-", "d2rcore", "game114b", "d2rshell",
                           "d2rapple_"):
                self.assertNotIn(
                    banned, span,
                    f"install() must never package build checks or "
                    f"component libraries: {banned}")

    def test_package_function_guards_non_darwin_and_cpack_scope(self):
        live = self.lives[APPLE / "cmake" / "AbyssBuild.cmake"]
        package = live[live.index("function(d2r_apple_package"):]
        self.assertIn('if(NOT CMAKE_SYSTEM_NAME STREQUAL "Darwin")',
                      package, "packaging must stay Darwin-only")
        self.assertIn("CPACK_GENERATOR DragNDrop", package)
        self.assertIn("include(CPack)", package)
        self.assertIn("CPACK_PACKAGE_DIRECTORY", package)
        self.assertIn("${CMAKE_CURRENT_BINARY_DIR}", package,
                      "CPack output must stay under the build tree")
        for path, other in self.lives.items():
            if path.name == "AbyssBuild.cmake":
                continue
            self.assertNotIn("CPACK_", other,
                             f"CPack config leaked into {path.name}")

    def test_bundle_plist_identifier_and_resources_are_wired(self):
        lists = self.texts[APPLE / "CMakeLists.txt"]
        self.assertIn('MACOSX_BUNDLE_INFO_PLIST "${D2R_CONFIGURED_PLIST}"',
                      lists, "bundle must use the @ONLY-configured plist")
        self.assertIn(
            'MACOSX_BUNDLE_GUI_IDENTIFIER "${D2R_BUNDLE_IDENTIFIER}"',
            lists, "bundle identifier not wired to the CMake variable")
        properties = dict(
            (span.split(None, 1)[0].strip('"'), span)
            for live in self.lives.values()
            for span in _cmake_call_spans(live,
                                          "set_source_files_properties"))
        license_span = properties.get(
            "${D2R_APPLE_DIR}/licenses/AbyssEngine-MIT.txt", "")
        self.assertIn("MACOSX_PACKAGE_LOCATION Resources", license_span,
                      "license text must be packaged into Resources")
        metal_span = properties.get("${D2R_METAL_LIBRARY}", "")
        self.assertIn("MACOSX_PACKAGE_LOCATION Resources", metal_span,
                      "the compiled Metal library must be packaged into "
                      "Resources")
        self.assertIn("GENERATED TRUE", metal_span,
                      "the metallib is a generated artifact")


if __name__ == "__main__":
    result = unittest.main(exit=False, verbosity=2).result
    failures = len(result.failures) + len(result.errors)
    print(f"\napple_phase2_test: run={result.testsRun} failures={failures} "
          f"skipped={len(result.skipped)}")
    raise SystemExit(0 if result.wasSuccessful() else 1)
