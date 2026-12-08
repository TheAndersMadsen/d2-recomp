#!/usr/bin/env python3
"""Portable source-only recipe regression for the completed game_runtime_session
composition test (w41-composition-portable).

The completed lane is tests/astra_wave40/game_runtime_session_test.c exactly as
frozen by root's ignored-helper run build/w40-session-runtime-compose/run-scpflben
(real modules, SDL3, and the three link wrappers pthread_create/pthread_join/
munmap). That run's inputs.json SHA-256 manifest is embedded below as
FROZEN_SHA256 so the freeze record survives in tracked source and never depends
on the ignored build/ tree. This recipe does NOT run any ignored verify helper.

Static (default, deterministic, no compiler and no SDL3 required):
- docs/fleet/RUNTIME_SESSION_RECIPE.md must publish exactly one portable
  command block whose tokens equal the frozen closure (test + 35 sources, three
  include dirs, C11 -Wall -Wextra -Werror sanitizers, one pkg-config sdl3
  substitution, exactly three --wrap flags, -pthread -lm), run under nice 10
  into a unique build/w41-composition-portable/ directory with a 20s timeout;
- every closure input must exist in the worktree; commands must stay portable
  (no ignored verify helper, no priv/, no make, no foreign build paths);
- the doc must state the explicit dependency list, the honest DEPENDENCY_MISSING
  behaviour when SDL3 is absent, and a dated drift label (the closure contains
  winshim and video_driver inputs that concurrent wave-41 workers own);
- the live worktree is drift-checked against FROZEN_SHA256 every run and each
  differing file is reported as a DRIFT line (informational: concurrent owners
  legitimately move these files; the recipe certifies the frozen manifest, it
  never claims the worktree is at HEAD or clean).

Opt-in live lane (one compiler, bounded): D2R_RUNTIME_SESSION_RECIPE_LIVE=1
freezes the current inputs into a unique run dir under
build/w41-composition-portable/, compiles once (nice 10, ASan/UBSan exactly as
published) and runs the binary with its own 20s alarm through the tracked
tools/run_fleet_fixture.py engine (imported read-only; this lane is NOT in its
allowlist). Missing SDL3/pkg-config/compiler is reported as DEPENDENCY_MISSING
with the probe reason — never a silent skip or a fake pass.

Run:    python3 tests/astra_wave41/test_runtime_session_recipe.py
Live:   D2R_RUNTIME_SESSION_RECIPE_LIVE=1 python3 tests/astra_wave41/test_runtime_session_recipe.py
Live:   D2R_RUNTIME_SESSION_RECIPE_LIVE=1 D2R_RECIPE_CC=clang python3 tests/astra_wave41/test_runtime_session_recipe.py
"""
from __future__ import annotations

import importlib.util
import json
import os
from pathlib import Path
import re
import shlex
import shutil
import subprocess
import sys
import unittest

HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent
DOC = REPO / "docs" / "fleet" / "RUNTIME_SESSION_RECIPE.md"
RUNNER = REPO / "tools" / "run_fleet_fixture.py"
OUT_ROOT = REPO / "build" / "w41-composition-portable"

_spec = importlib.util.spec_from_file_location("run_fleet_fixture", RUNNER)
rff = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(rff)

PKG_SUBST = "$(pkg-config --cflags --libs sdl3)"
LANE = "runtime-session"

# The exact frozen link closure of the run-scpflben gcc-command.json, in order.
TEST = "tests/astra_wave40/game_runtime_session_test.c"
SOURCES = [
    "platform/apple/apple_session.c",
    "platform/apple/apple_audio.c",
    "platform/apple/apple_lifecycle.c",
    "platform/apple/apple_user32_input.c",
    "platform/apple/apple_controls.c",
    "platform/host/sdl_audio.c",
    "platform/host/game_session.c",
    "platform/host/user32_host_input.c",
    "platform/host/sdl_input.c",
    "runtime/src/dsound_adapters.c",
    "runtime/src/mixer.c",
    "runtime/src/winshim.c",
    "runtime/src/dispatch.c",
    "runtime/src/cpu.c",
    "runtime/src/pe_image.c",
    "runtime/src/address_space.c",
    "runtime/src/user32shim.c",
    "runtime/src/palette.c",
    "platform/host/game_runtime.c",
    "platform/host/game_runtime_session.c",
    "platform/host/game_audio_binding.c",
    "runtime/src/kernel32_memory_adapters.c",
    "runtime/src/kernel32_process_adapters.c",
    "runtime/src/kernel32_files_adapters.c",
    "runtime/src/kernel32_sync_adapters.c",
    "runtime/src/kernel32_text_adapters.c",
    "runtime/src/advapi_adapters.c",
    "runtime/src/user32_adapters.c",
    "runtime/src/gdi32_adapters.c",
    "runtime/src/misc_adapters.c",
    "runtime/src/kernel32_rsrc_adapters.c",
    "runtime/src/audio_stub_adapters.c",
    "runtime/src/import_gap_adapters.c",
    "runtime/src/kernel32_boot_adapters.c",
    "runtime/src/socket_stub_adapters.c",
    "runtime/src/winsock_adapters.c",
]
CLOSURE = [TEST, *SOURCES]

CFLAGS = ["-std=c11", "-O1", "-g", "-Wall", "-Wextra", "-Werror",
          "-fno-strict-aliasing"]
SANITIZER_CFLAGS = ["-fsanitize=address,undefined", "-fno-sanitize-recover=all",
                    "-fno-omit-frame-pointer"]
INCLUDES = ["-Iruntime/include", "-Iplatform/host", "-Iplatform/apple"]
WRAPPERS = ["-Wl,--wrap=pthread_create", "-Wl,--wrap=pthread_join",
            "-Wl,--wrap=munmap"]

# Authored spec fed to the tracked runner engine (never written anywhere).
SPEC = {
    "published": "docs/fleet/RUNTIME_SESSION_RECIPE.md",
    "test": TEST,
    "sources": SOURCES,
    "header_dirs": ["runtime/include", "platform/host", "platform/apple"],
    "header_files": [],
    "includes": INCLUDES,
    "cflags": CFLAGS,
    "sanitizer_cflags": SANITIZER_CFLAGS,
    "link": [*WRAPPERS, "-pthread", "-lm"],
    "pkg_config": "sdl3",
    "run_timeout": 20,
}

# Expected normalized tokens of the doc's single portable compile command.
EXPECTED_COMPILE_TOKENS = CFLAGS + SANITIZER_CFLAGS + INCLUDES + CLOSURE + [
    "@PKG@", *WRAPPERS, "-pthread", "-lm", "-o", "<OUT>"]

# The binary's own PASS lines (alarm(20) bounds the run).
EXPECTED_PASS_LINES = [
    "PASS mode 0: real runtime/session/group; ordered fences/media/retire/"
    "release; retained retries",
    "PASS mode 1: real runtime/session/group; ordered fences/media/retire/"
    "release; retained retries",
    "PASS mode 2: real runtime/session/group; ordered fences/media/retire/"
    "release; retained retries",
    "PASS mode 3: real runtime/session/group; ordered fences/media/retire/"
    "release; retained retries",
    "PASS runtime-session composition: natural/stop/unstarted/create-failure; "
    "owner/reentry; real child, producer and output joins",
]

# Publication-time drift of this worktree against the frozen reference, recorded
# in the doc's drift label (facts: winshim pair is owned and changed by
# w41-worker-stop-binding, the video header comment-only change by
# w41-pixel-contract-doc, and the dispatch pair moved unattributed while the
# worker-stop-binding dispatch adapter request was in flight).
PUBLICATION_DRIFT = [
    ("runtime/src/winshim.c", "w41-worker-stop-binding"),
    ("runtime/include/d2r/winshim.h", "w41-worker-stop-binding"),
    ("runtime/include/d2r/video_driver.h", "w41-pixel-contract-doc"),
    ("runtime/src/dispatch.c", "unattributed at publication"),
    ("runtime/include/d2r/dispatch.h", "unattributed at publication"),
]

# SHA-256 of every input frozen by root's run
# build/w40-session-runtime-compose/run-scpflben (ignored dir): the machine
# checkable copy of the closure this recipe certifies. 72 entries = the 36
# compile inputs + the 36 project headers transitively included by the closure
# at that freeze time (newer headers are not in it; drift is per frozen file).
FROZEN_SHA256 = {
    "platform/apple/apple_audio.c": "15c6f527ec25f799d27b01865c75bad569eac59a504fae36b2cad5a56a59ab98",
    "platform/apple/apple_audio.h": "f09b4c53bce8810a8a5d873f33f87fe864cab605ffb98b7ec1cfcba35f3024cb",
    "platform/apple/apple_controls.c": "8888f76e7c76c513100e7e027c9d8a1086a93ca294990b8b6d452b28812296c6",
    "platform/apple/apple_controls.h": "73b5196e61e9d63828eb107a1e0c5c579fc4fa33db8d023a698a01aed5a2b6c4",
    "platform/apple/apple_lifecycle.c": "a7cd22e282f189cc0fed82f05f8d4967cdb4476683be3ee54257b852515a0fd7",
    "platform/apple/apple_lifecycle.h": "0ce0b3f9aa38d6786d59e2579d5700910a472f17cf3e9924a6588233cc374087",
    "platform/apple/apple_session.c": "38357f1bd0bc8e80aaca86bf295f1753a1d0c5f27c2d461fa74601809ef8f968",
    "platform/apple/apple_session.h": "e3feb62de78d54333f9a44e01dd07228ed41d5a5406ed2fbabd4bacbef0de265",
    "platform/apple/apple_user32_input.c": "6aaae23cc2ab5109c17dc21ffd67833b0ee34fa041b13a621186f227245193ad",
    "platform/apple/apple_user32_input.h": "0c9a0ef2f1192cc686d12dfa1358b5597d5aaf6f5529c7d6c926cd51a9020c79",
    "platform/host/game_audio_binding.c": "a28aee9825b2b458f3426fbc88b7370ddc59e640e91b12357547d0ac1ddc35ec",
    "platform/host/game_audio_binding.h": "605ef933844aafd21078cea9700206e8adf0587771ceca2f762f69a89b36a92c",
    "platform/host/game_runtime.c": "2906a635b486083e8ba2b2704889ec3082261a2807c009ce472f455d40cac476",
    "platform/host/game_runtime.h": "cd0130e5480c3bb3c6b574c92c328c1cc4b2ec1972bce0675377169821c779cf",
    "platform/host/game_runtime_session.c": "cbe3cbfed6802ffc967649e294aa007cb23d787e2a7b1cc1072a5c52777334db",
    "platform/host/game_runtime_session.h": "835d3e9dd6cb577607101601be972d3c38aed56feb0c03c301910687d65d8238",
    "platform/host/game_session.c": "00dc7247084266d77f67b51aa33268a1833668a3f14cbe0e0852b8e681c8959b",
    "platform/host/game_session.h": "dca5d22d631cd59b6cf4ae897c84bf04c549a0a328556301dcc25bce0277be3b",
    "platform/host/host_input.h": "5675bebcfb0c45dea55436695c8fe953681a1e96a32f7d7d28154f222c1b0875",
    "platform/host/sdl_audio.c": "d01fea355fdc52c80b76443ffff1d8e81790b685899c2c3269fee0218b688a4c",
    "platform/host/sdl_audio.h": "df3bb41d8154c69c713010f8278348784d8d923072b177c3bdad2f3190a13953",
    "platform/host/sdl_input.c": "aa4490b51c847a8520d150e8b7fda33937a03df178c51a5393876fa2614a6e87",
    "platform/host/user32_host_input.c": "e4c60dce1bba659863ea31a6b101cd15aadbb8102d75d63de91666fac3bca830",
    "platform/host/user32_host_input.h": "8621ae30f2dd1e3441b959052fb02a2a6e45149df5c7290dd392abf15bb081e3",
    "runtime/include/d2r/address_space.h": "183102d8d86cc73cc12cdb71d03bcd08e764cdfdc9b265ed7fe307400a0a0f1b",
    "runtime/include/d2r/advapi_adapters.h": "361977891f720d64365ec7b10ed21e98f6de00286303e5b97f7d086359f77cb7",
    "runtime/include/d2r/audio_stub_adapters.h": "88efbdddc74894b5b18c231cf8546b013d1418cefa6eb900f22db528203c27a2",
    "runtime/include/d2r/cpu.h": "2704f63eb0287e4fb21b02a023957568be079b67690d93f961ab081568bd8e16",
    "runtime/include/d2r/dispatch.h": "f61a879e20995f4f4fcadcd46a88791f18b792f3b7a6b48f7a5de051cf0c0ec3",
    "runtime/include/d2r/dsound_adapters.h": "dccb8de5466018403559c677e16924321052000414165e121e279702022ee021",
    "runtime/include/d2r/gdi32_adapters.h": "aae2963c4c49e6ec6e69aef1dd8c0691fa86efb5fb96e06fc091a1d5bbb1e18b",
    "runtime/include/d2r/import_gap_adapters.h": "ce93917f4c7bcd2a322be656de9c4c6aaa2c491ca9e47acab9db7e8d77b66660",
    "runtime/include/d2r/kernel32_boot_adapters.h": "12a7be8fda6222623eee640cb4596a64781fba8174ad397142d7cabb5f719af2",
    "runtime/include/d2r/kernel32_files_adapters.h": "e2a9ff2a5e2d7e789c5c0d3d7cbf1634727eb10788e895053fac284a91dbaf50",
    "runtime/include/d2r/kernel32_memory_adapters.h": "d0b483459a1a384604a4cd4e5266d3b5a86018ae61c24a54a44470a0bfa93b0b",
    "runtime/include/d2r/kernel32_process_adapters.h": "c930f155f9fd697ed9c469bb6075e2312011be1f461561421d6ca9dd7696bf21",
    "runtime/include/d2r/kernel32_sync_adapters.h": "2ace4bc1e1e4f7118813f6f53337f7e56066ab61ff0d7cc9ff20230dade00a9d",
    "runtime/include/d2r/kernel32_text_adapters.h": "5b8e63037636b207fbf39866d34195048f92367f66ebef820675beea71af526a",
    "runtime/include/d2r/misc_adapters.h": "1851e0f3d7d17a12bfc7be6272cca20fe2bfdb6300987ec2b14ea3df561cb658",
    "runtime/include/d2r/mixer.h": "f3a6c34082b0c5e246c8432c43b7daf26103ec99c53238d8924fa78a7dc2b1b9",
    "runtime/include/d2r/pe_image.h": "acc841fbe5728cb663ce7c949448d895aed5766608b9381f1f49fed26e099422",
    "runtime/include/d2r/socket_stub_adapters.h": "3e5208c43c4b505b33f27fda9b22749b447264e54dfb5c6aad0ffbe03ae97394",
    "runtime/include/d2r/teb.h": "cd00b9e2e00035404a47bccb5ff7ae6a3df43eb5f1411b879f4ff65dde2429bd",
    "runtime/include/d2r/user32_adapters.h": "c97027b66a9395d8b311bcf325c83b9ed03fde8b9d2a2a447c0b25869c7ec79f",
    "runtime/include/d2r/user32shim.h": "94c1c5f252609a73196269580bc7c7bf94052ebe6c663d0c17e65654bfc0791d",
    "runtime/include/d2r/video_driver.h": "07b435dd9a714943b5aebb6d8de872b695e9e19c218214fca579070dd50bd56b",
    "runtime/include/d2r/winshim.h": "9e45eead21e281a806b25d9a4a9b98fbc88644426f365301f3a073bf93d4ead4",
    "runtime/include/d2r/winsock_adapters.h": "f05a303c2426fb4b9965b4430b4a9a695f4eaf1c875423f54e87d73ec691237f",
    "runtime/src/address_space.c": "839d0efd7b72aa5624ae922d5733f96c8a9f8168815ac5f5689b8727b06fdfb8",
    "runtime/src/advapi_adapters.c": "a87a38d7d5b6bebae97aa568c20d097e156b655e65bf51e01fa21431aa1f0591",
    "runtime/src/audio_stub_adapters.c": "7fc91e163c156da133d50519af41b209f85b10064a5fcad949a0d82a85971791",
    "runtime/src/cpu.c": "f318e00e218ef1c7adb696e3c760d79fa9253207eb6c50d846c137c1b5493f71",
    "runtime/src/dispatch.c": "d758edd4ce7bb2048bcede7b5afa0aa3b240a98d73537b51ef7a5821145c04af",
    "runtime/src/dsound_adapters.c": "362209922f1fc759f7475a983d5757804719c92d0f7fd87becaaf00927967270",
    "runtime/src/gdi32_adapters.c": "a16c78bb5a294784131670fed92b1a28bdf811beacc3811936a22366323c87c6",
    "runtime/src/import_gap_adapters.c": "96b0181365d2d01c760c7cae687dae567173907020bd462269896ef829bcefb8",
    "runtime/src/kernel32_boot_adapters.c": "502c8302302510b253eea5a02a87705f70215105dfeff2963b051aa0a77eae7d",
    "runtime/src/kernel32_files_adapters.c": "f3d72aaa9fcec168fd7497859d7c270e251ad23d5778c40f0b152fb9f50c4203",
    "runtime/src/kernel32_memory_adapters.c": "0cd74ba8414cfe3fb2ffa7c98ed9dc86321266c9886a75f6862f6d4704793b21",
    "runtime/src/kernel32_process_adapters.c": "356896f4fea8b906a4761867d17239f492a250521cf1901c3b73a3fd4e6e64ba",
    "runtime/src/kernel32_sync_adapters.c": "0ba4fdb021e7f270029d050b333975289cede83d2979b0f804dff82d51ebd45c",
    "runtime/src/kernel32_text_adapters.c": "aba7d0c8d802106338d2e04328cda0f69d0ce25b33be5b9714a2e9e408c92e02",
    "runtime/src/misc_adapters.c": "82f1153ed028a67a007d67f811c35c8069a2a5eb6b31f1314b0a7887300978fd",
    "runtime/src/mixer.c": "9ea5967551aa8080d69a3e4a9628f196fbf546524fd743ee30d180fa474b549c",
    "runtime/src/palette.c": "2c5165549ddda72882b862dfc98ee1d17809e0d0dfd4ca5dc33758139827c7db",
    "runtime/src/pe_image.c": "87e2bcf3b7e67dfb10f64ec3e4182e6ea42b4e5e2a503edd4ce53049b9397bc0",
    "runtime/src/socket_stub_adapters.c": "a8462a1483c0404109defd0a21d4d63f18e8d754c5d26f62d72ff146248fad6c",
    "runtime/src/user32_adapters.c": "41990d174a69810105b4edf3830dca13d49cc3f14689274b75dd91412fcb3365",
    "runtime/src/user32shim.c": "9488ffa1774bdb50ae53232e7bfb09e4a35b0b7c3cdbedf1ce7a908265443849",
    "runtime/src/winshim.c": "1cfe2591710e656bc0fd900cc706dd4e7df8aee833e8ab7aab9b8278e4e3f480",
    "runtime/src/winsock_adapters.c": "8c6c033a89b73d1b7854c642b512e7cc732c2c500849ada1c5bf4078010cb034",
    "tests/astra_wave40/game_runtime_session_test.c": "7af5c33ca87f8aaedd3a680f307e6cd917f26b17baa071dce76f65dcc35b36cb",
}


def doc_text() -> str:
    return DOC.read_text()


def fenced_blocks(text: str) -> list[list[str]]:
    """Command lines per ```sh block, with backslash continuations joined."""
    blocks = []
    for fence in re.findall(r"```sh\n(.*?)```", text, re.S):
        joined = fence.replace("\\\n", " ")
        blocks.append([line.strip() for line in joined.splitlines()
                       if line.strip()])
    return blocks


def normalize_compile(line: str) -> list[str]:
    """nice/compiler stripped; <OUT> and @PKG@ placeholders substituted."""
    tokens = shlex.split(line.replace(PKG_SUBST, " @PKG@ "))
    if tokens[:3] != ["nice", "-n", "10"]:
        raise AssertionError("compile command must run nice -n 10: %r"
                             % (tokens,))
    if tokens[3] not in ("gcc", "clang", "cc"):
        raise AssertionError("unexpected compiler token %r" % (tokens,))
    rest = tokens[4:]
    out: list[str] = []
    index = 0
    while index < len(rest):
        if rest[index] == "-o":
            out += ["-o", "<OUT>"]
            index += 2
            continue
        out.append(rest[index])
        index += 1
    return out


def probe_sdl3() -> tuple[bool, str]:
    """(ready, evidence). Never installs anything."""
    if shutil.which("pkg-config") is None:
        return False, "pkg-config not found"
    done = subprocess.run(["pkg-config", "--modversion", "sdl3"],
                          capture_output=True, text=True)
    if done.returncode != 0:
        return False, ("pkg-config sdl3 failed: %s"
                       % (done.stderr.strip() or "not found"))
    return True, "SDL3 %s" % done.stdout.strip()


class RecipeDocConsistencyTests(unittest.TestCase):
    """The published doc matches the frozen closure; inputs exist."""

    def setUp(self):
        self.text = doc_text()
        self.blocks = fenced_blocks(self.text)

    def lane_section(self, start: str, stop: str) -> str:
        begin = self.text.index(start)
        return self.text[begin:self.text.index(stop, begin)]

    def test_lane_block_is_the_exact_frozen_closure(self):
        section = self.lane_section("## Portable command", "## Drift label")
        blocks = fenced_blocks(section)
        self.assertEqual(len(blocks), 1,
                         "exactly one command fence in the portable section")
        compiles = [line for line in blocks[0]
                    if line.startswith("nice -n 10 ")
                    and shlex.split(line)[3] in ("gcc", "clang", "cc")]
        self.assertEqual(len(compiles), 1, "one compile command")
        self.assertEqual(normalize_compile(compiles[0]),
                         EXPECTED_COMPILE_TOKENS)

    def test_lane_block_runs_bounded_in_a_unique_dir(self):
        section = self.lane_section("## Portable command", "## Drift label")
        block = fenced_blocks(section)[0]
        mktemp = [line for line in block
                  if line.startswith("out=$(mktemp -d")
                  and "build/w41-composition-portable/" in line]
        self.assertEqual(len(mktemp), 1,
                         "unique per-run dir under build/w41-composition-portable/")
        self.assertEqual(mktemp[0].count("X"), 8,
                         "mktemp template must be randomised")
        runs = [line for line in block if line.startswith("timeout 20s ")]
        self.assertEqual(len(runs), 1,
                         "the binary run is bounded by timeout 20s")

    def test_every_closure_input_exists_in_the_worktree(self):
        self.assertEqual(rff.missing_sources(REPO, SPEC), [],
                         "all frozen closure inputs must be present")

    def test_spec_matches_the_published_frozen_closure(self):
        self.assertEqual(SPEC["test"], TEST)
        self.assertEqual([SPEC["test"], *SPEC["sources"]], CLOSURE)
        self.assertEqual(SPEC["includes"], INCLUDES)
        self.assertEqual(SPEC["cflags"], CFLAGS)
        self.assertEqual(SPEC["sanitizer_cflags"], SANITIZER_CFLAGS)
        self.assertEqual(SPEC["link"][:3], WRAPPERS)
        self.assertEqual(SPEC["link"][3:], ["-pthread", "-lm"])
        self.assertEqual(SPEC["pkg_config"], "sdl3")
        self.assertEqual(SPEC["run_timeout"], 20)
        self.assertEqual(len(WRAPPERS), 3,
                         "exactly the three frozen link wrappers")
        # One compile command must compile exactly the closure, nothing else.
        tokens = EXPECTED_COMPILE_TOKENS
        compiled = [t for t in tokens if t.endswith(".c")]
        self.assertEqual(compiled, CLOSURE)

    def test_lane_is_not_a_shared_runner_fixture(self):
        """Registration is root's call; this recipe adds no Makefile/runner edit."""
        self.assertNotIn(LANE, rff.fixture_names())
        self.assertNotIn("game-runtime-session", rff.fixture_names())

    def test_commands_stay_portable(self):
        """No ignored helper, private bytes, make or foreign build paths."""
        for block in self.blocks:
            for line in block:
                self.assertNotIn("verify.py", line,
                                 "no ignored verify helper in commands")
                self.assertNotIn("priv/", line, "no private game bytes")
                for token in shlex.split(line):
                    self.assertFalse(token == "make" or token.startswith("make"),
                                     "no make target: %s" % line)
                    stray = (token.startswith("build/")
                             and not token.startswith(
                                 "build/w41-composition-portable"))
                    self.assertFalse(stray,
                                     "no foreign build path: %s" % line)
                    self.assertFalse(token.endswith(".exe"),
                                     "no game binary: %s" % line)

    def test_sdl3_is_the_single_explicit_external_dependency(self):
        self.assertEqual(self.text.count(PKG_SUBST), 1,
                         "exactly one pkg-config sdl3 substitution")
        lowered = self.text.lower()
        for other in ("ffmpeg", "libavformat", "libavcodec", "sdl2"):
            self.assertNotIn(other, lowered,
                             "no dependency beyond sdl3 may be named")
        section = self.lane_section("## Explicit dependencies",
                                    "## Source-only runner")
        self.assertIn("pkg-config", section)
        self.assertIn("sdl3", section)
        self.assertIn("timeout", section)
        self.assertIn("nice -n 10", section)
        self.assertIn("python3", section)

    def test_missing_sdl_behaviour_is_truthful(self):
        section = self.lane_section("## Explicit dependencies",
                                    "## Source-only runner")
        self.assertIn("pkg-config --exists sdl3", section)
        self.assertIn("SDL3-MISSING", section)
        self.assertIn("DEPENDENCY_MISSING", section)
        self.assertIn("do not install", section)

    def test_drift_label_is_present_and_honest(self):
        section = self.lane_section("## Drift label", "## Explicit dependencies")
        for name, owner in PUBLICATION_DRIFT:
            self.assertIn(name, section,
                          "publication-time drift must be labelled: %s" % name)
            self.assertIn(owner, section,
                          "drift owner must be named: %s" % owner)
        self.assertIn("w41-worker-stop-binding", section)
        self.assertIn("run-scpflben", self.text,
                      "frozen reference provenance is named")
        self.assertIn("tests/astra_wave41/test_runtime_session_recipe.py",
                      section, "the re-check command is published")
        for claim in ("at HEAD", "clean tree", "against HEAD",
                      "HEAD is frozen"):
            self.assertNotIn(claim, self.text,
                             "the recipe must never claim HEAD")

    def test_frozen_manifest_covers_the_closure(self):
        self.assertEqual(len(FROZEN_SHA256), 72,
                         "36 compile inputs + 36 frozen headers")
        for name in CLOSURE:
            self.assertIn(name, FROZEN_SHA256, "frozen: %s" % name)
        self.assertIn("runtime/src/winshim.c", FROZEN_SHA256)
        self.assertIn("runtime/include/d2r/winshim.h", FROZEN_SHA256)
        missing = [name for name in FROZEN_SHA256
                   if not (REPO / name).is_file()]
        self.assertEqual(missing, [], "frozen inputs vanished from the tree")

    def test_live_drift_against_the_frozen_manifest_is_reported(self):
        """Every run labels drift; the recipe certifies the freeze, not HEAD."""
        drift = rff.input_drift(REPO, FROZEN_SHA256)
        print("\nDRIFT vs run-scpflben frozen manifest (%d file(s)):"
              % len(drift), file=sys.stderr)
        for name in drift:
            print("DRIFT " + name, file=sys.stderr)
        if not drift:
            print("DRIFT none — worktree matches the frozen closure",
                  file=sys.stderr)
        # The frozen closure always stays linkable: every file exists.
        self.assertTrue(all((REPO / n).is_file() for n in FROZEN_SHA256))

    def test_recipe_regression_and_live_runner_are_published(self):
        self.assertIn("python3 tests/astra_wave41/"
                      "test_runtime_session_recipe.py", self.text)
        self.assertIn("D2R_RUNTIME_SESSION_RECIPE_LIVE=1 python3 "
                      "tests/astra_wave41/test_runtime_session_recipe.py",
                      self.text)
        section = self.lane_section("## Source-only runner",
                                    "## Recipe regression")
        self.assertIn("one compiler", section)
        self.assertIn("tools/run_fleet_fixture.py", section)

    def test_no_duplicate_c_test_added_in_wave41_by_this_recipe(self):
        dupes = [path.name for path in HERE.iterdir()
                 if path.name.startswith("game_runtime_session")
                 and path.suffix == ".c"]
        self.assertEqual(dupes, [],
                         "the completed w40 C test is reused, not copied")
        self.assertIn("test_runtime_session_recipe.py",
                      [path.name for path in HERE.iterdir()])


class Sdl3ProbeTests(unittest.TestCase):
    """Honest dependency reporting, independent of the machine state."""

    def test_sdl3_probe_is_reported_honestly(self):
        ready, evidence = probe_sdl3()
        state = "SDL3-READY" if ready else "SDL3-MISSING"
        print("\n%s (%s)" % (state, evidence), file=sys.stderr)
        self.assertTrue(state in ("SDL3-READY", "SDL3-MISSING"))
        self.assertTrue(evidence)


class LiveLaneTests(unittest.TestCase):
    """Opt-in: one compiler, frozen inputs, bounded compile and run."""

    def setUp(self):
        if os.environ.get("D2R_RUNTIME_SESSION_RECIPE_LIVE") != "1":
            self.skipTest("opt-in live freeze/run lane "
                          "(D2R_RUNTIME_SESSION_RECIPE_LIVE=1)")
        self.cc = os.environ.get("D2R_RECIPE_CC", "gcc")
        gap = rff.dependency_problem(SPEC, self.cc)
        if gap:
            self.skipTest("DEPENDENCY_MISSING: %s" % gap)
        absent = rff.missing_sources(REPO, SPEC)
        if absent:
            self.skipTest("MISSING_SOURCES: %s" % ", ".join(absent))

    def test_published_recipe_passes_one_frozen_bounded_compiler(self):
        failed, skipped, run_dir = rff.run_lanes(
            names=[LANE], compilers=[self.cc], sanitize="asan-ubsan",
            out_parent=OUT_ROOT, specs={LANE: SPEC})
        self.assertTrue(run_dir.is_relative_to(OUT_ROOT),
                        "unique run dir under build/w41-composition-portable/")
        self.assertEqual(skipped, 0, "dependency gaps must not be hidden")
        rows = json.loads(
            (run_dir / "results.json").read_text())["results"]
        self.assertEqual(len(rows), 1)
        row = rows[0]
        print("\nLIVE %s %s %s -> %s (drift %d file(s))"
              % (row["fixture"], row["cc"], row["sanitize"], row["status"],
                 len(row.get("drift", []))), file=sys.stderr)
        if row["status"] != rff.PASS:
            self.fail("live lane %s: %s (%s)" % (
                row["status"], row.get("stage", row.get("reason", "")),
                row.get("log", "")))
        log = Path(row["log"]).read_text(errors="replace")
        for expected in EXPECTED_PASS_LINES:
            self.assertIn(expected, log, "missing published PASS line")
        drift = rff.input_drift(REPO, FROZEN_SHA256)
        print("LIVE DRIFT vs frozen manifest: %d file(s)" % len(drift),
              file=sys.stderr)
        for name in drift:
            print("DRIFT " + name, file=sys.stderr)


if __name__ == "__main__":
    unittest.main(verbosity=2)
