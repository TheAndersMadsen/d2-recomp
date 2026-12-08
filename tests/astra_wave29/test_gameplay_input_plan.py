#!/usr/bin/env python3
"""Self-test for make_gameplay_input_plan.py — synthetic validation only.

The generator emits bootrunner `--input` scripts (platform/host/boot_probe.c
`input_load()` schema) for five bounded gameplay plans. This test proves the
contract without ever running the game:

  * every generated plan (both prefixes) is accepted by a faithful Python
    mirror of the existing C parser — same command table, tokenization
    widths, numeric rules, step cap and line limit;
  * generation is deterministic (byte-identical outputs);
  * metadata carries the explicit 800x600 window, phase preconditions,
    required screenshots, state expectations, provenance tags and the
    "timings are NOT success proof" statement, and the metadata sha256
    binds the emitted script bytes;
  * all pointer coordinates stay inside the window; shot names are unique
    and parser-valid;
  * negative controls are rejected exactly where the C parser rejects
    them;
  * output stays private (build/ or priv/ only) and accepted outputs are
    never silently overwritten;
  * the parser facts the mirror relies on are pinned to the real
    boot_probe.c source text.

Runs from unique per-test directories under build/privatebuild/ so
concurrent runs cannot race. Stdlib only; no game bytes are read.

Run: python3 tests/astra_wave29/test_gameplay_input_plan.py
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

HERE = Path(__file__).resolve().parent
ROOT = next(
    (p for p in [HERE, *HERE.parents]
     if (p / "tools" / "recomp" / "make_gameplay_input_plan.py").is_file()),
    None,
)
if ROOT is None:  # keep the failure local and obvious
    raise SystemExit(
        "test_gameplay_input_plan: cannot locate "
        "tools/recomp/make_gameplay_input_plan.py above %s" % HERE)
TOOL = ROOT / "tools" / "recomp" / "make_gameplay_input_plan.py"
PROBE = ROOT / "platform" / "host" / "boot_probe.c"
sys.path.insert(0, str(TOOL.parent))

import make_gameplay_input_plan as mgip  # noqa: E402


# ---- faithful mirror of input_load() in platform/host/boot_probe.c -----------

WS = " \t\n\r\f\v"


class Reject(Exception):
    """Script rejection, matching the C parser's FAIL input paths."""


def _strtoul(s: str) -> tuple[int | None, str]:
    """C strtoul(base=0) on a 64-bit host: returns (value, remainder)."""
    i = 0
    while i < len(s) and s[i] in WS:
        i += 1
    sign = 1
    if i < len(s) and s[i] in "+-":
        sign = -1 if s[i] == "-" else 1
        i += 1
    base, digits = 10, "0123456789"
    if i < len(s) and s[i] == "0":
        if i + 1 < len(s) and s[i + 1] in "xX" and i + 2 < len(s) \
                and s[i + 2] in "0123456789abcdefABCDEF":
            base, digits = 16, "0123456789abcdefABCDEF"
            i += 2
        else:
            base, digits = 8, "01234567"
    j = i
    while i < len(s) and s[i] in digits:
        i += 1
    if i == j:
        return None, s  # no digits consumed; endptr = s
    return sign * int(s[j:i].replace("0x", "", 1) if base == 16 else s[j:i],
                      base) % (1 << 64), s[i:]


def parse_u32(s: str) -> int | None:
    """Mirror of parse_u32: reject empty, trailing garbage, > 0xFFFFFFFF."""
    if not s:
        return None
    v, rest = _strtoul(s)
    if v is None or rest or v > 0xFFFFFFFF:
        return None
    return v


VK_NAMES = {"RETURN": 0x0D, "ENTER": 0x0D, "ESCAPE": 0x1B, "ESC": 0x1B,
            "TAB": 0x09, "SPACE": 0x20, "BACK": 0x08, "LEFT": 0x25,
            "UP": 0x26, "RIGHT": 0x27, "DOWN": 0x28, "SHIFT": 0x10,
            "CONTROL": 0x11, "ALT": 0x12}


def parse_vk(s: str) -> int | None:
    up = s.upper()
    if up in VK_NAMES:
        return VK_NAMES[up]
    if len(s) == 1 and ("A" <= s <= "Z" or "0" <= s <= "9"):
        return ord(s)
    v = parse_u32(s)
    if v is None or v > 0xFF:
        return None
    return v


def _sscanf_fields(p: str, widths=(15, 95, 31, 1)) -> list[str]:
    """Emulate sscanf("%15s %95s %31s %1s"): each %ws skips whitespace then
    reads at most `width` non-whitespace chars; leftover chars feed the
    next field."""
    fields, i, n = [], 0, len(p)
    for w in widths:
        while i < n and p[i] in WS:
            i += 1
        if i >= n:
            break
        j = i
        while j < n and p[j] not in WS and j - i < w:
            j += 1
        fields.append(p[i:j])
        i = j
    return fields


def model_steps(text: str) -> int:
    """Expanded parser-side step count; raises Reject exactly where the C
    parser prints `FAIL input ...`."""
    count = 0
    for lineno, raw in enumerate(text.splitlines(True), 1):
        body = raw[:-1] if raw.endswith("\n") else raw
        if len(body) > 254:
            raise Reject(f"line {lineno}: too long")
        line = body.split("#", 1)[0]
        line = line.rstrip("\r \t")
        p = line.lstrip(" \t")
        if not p:
            continue
        fields = _sscanf_fields(p)
        n = len(fields)
        cmd = fields[0] if n else ""
        a1 = fields[1] if n >= 2 else ""
        a2 = fields[2] if n >= 3 else ""
        rest = p[len(cmd):].lstrip(" \t")
        ux = parse_u32(a1) if n >= 2 else None
        uy = parse_u32(a2) if n >= 3 else None
        xy = n == 3 and ux is not None and uy is not None \
            and ux < 0x8000 and uy < 0x8000
        if cmd == "wait" and n == 3 and (u := parse_u32(a2)) is not None \
                and a1 in ("presents", "ms"):
            count += 1
        elif cmd in ("move", "ldown", "lup", "rdown", "rup") and xy:
            count += 1
        elif cmd in ("click", "rclick") and xy:
            count += 6
        elif cmd in ("key", "keydown", "keyup") and n == 2 \
                and parse_vk(a1) is not None:
            count += 3 if cmd == "key" else 1
        elif cmd == "text" and rest:
            count += len(rest)
        elif cmd == "shot" and n == 2 and len(a1) < 48 \
                and set(a1) <= mgip.SHOT_CHARS:
            count += 1
        elif cmd == "log":
            count += 1
        else:
            raise Reject(f"line {lineno}: cannot parse {p!r}")
        if count > 4096:
            raise Reject("invalid or oversized script (step cap)")
    return count


# ---- helpers -----------------------------------------------------------------

def private_tmp(name: str) -> Path:
    base = ROOT / "build" / "privatebuild"
    base.mkdir(parents=True, exist_ok=True)
    tmp = Path(tempfile.mkdtemp(prefix=f"input_plan_{name}_", dir=base))
    return tmp


def generate_all(out: Path, prefix: str = "none") -> dict[str, Path]:
    out.mkdir(parents=True, exist_ok=True)
    return {name: mgip.write_plan(name, prefix, out, force=True)
            for name in sorted(mgip.PLANS)}


def shots_in_script(text: str) -> list[str]:
    names = []
    for line in text.splitlines():
        body = line.split("#", 1)[0].rstrip()
        p = body.lstrip(" \t")
        if p.startswith("shot "):
            names.append(p.split()[1])
    return names


class PlanGenerationTests(unittest.TestCase):
    """Every plan, both prefixes: parser acceptance + metadata contract."""

    @classmethod
    def setUpClass(cls):
        cls.out = private_tmp("gen")
        cls.generated = {}
        for prefix in mgip.PREFIXES:
            d = cls.out / prefix
            cls.generated[prefix] = generate_all(d, prefix)

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.out, ignore_errors=True)

    def test_every_plan_parses_under_the_exact_parser_model(self):
        for prefix, paths in self.generated.items():
            for name, path in paths.items():
                with self.subTest(plan=name, prefix=prefix):
                    meta = json.loads(
                        path.with_suffix(".meta.json").read_text())
                    text = path.read_text()
                    self.assertEqual(model_steps(text),
                                     meta["steps_expanded"])
                    self.assertLessEqual(meta["steps_expanded"],
                                         mgip.PLAN_STEP_LIMIT)
                    self.assertLessEqual(meta["steps_expanded"],
                                         mgip.PARSER_STEP_CAP)

    def test_generation_is_deterministic(self):
        again = private_tmp("determinism")
        self.addCleanup(shutil.rmtree, again, ignore_errors=True)
        for prefix, paths in self.generated.items():
            twin = generate_all(again / prefix, prefix)
            for name, path in paths.items():
                for suffix in (".txt", ".meta.json"):
                    a = path.with_suffix(suffix).read_bytes()
                    b = twin[name].with_suffix(suffix).read_bytes()
                    self.assertEqual(a, b,
                                     f"{prefix}/{name}{suffix} not stable")

    def test_metadata_contract(self):
        for prefix, paths in self.generated.items():
            for name, path in paths.items():
                meta = json.loads(path.with_suffix(".meta.json").read_text())
                text = path.read_text()
                with self.subTest(plan=name, prefix=prefix):
                    self.assertEqual(meta["schema"], mgip.META_SCHEMA)
                    self.assertEqual(meta["window"]["width"], 800)
                    self.assertEqual(meta["window"]["height"], 600)
                    self.assertTrue(meta["precondition"])
                    self.assertTrue(meta["phases"])
                    self.assertIn("NOT success proof",
                                  meta["timings_are_not_success_proof"])
                    self.assertTrue(meta["screenshots_are_metadata"])
                    # sha256 binds exactly the emitted script bytes
                    self.assertEqual(
                        meta["sha256"],
                        hashlib.sha256(text.encode()).hexdigest())
                    # every phase declares an expectation and screenshots
                    for phase in meta["phases"]:
                        self.assertTrue(phase["expectation"], phase["name"])
                        self.assertTrue(phase["required_screenshots"],
                                        phase["name"])
                    # metadata screenshots are exactly the script's shots
                    self.assertEqual(sorted(meta["required_screenshots"]),
                                     sorted(shots_in_script(text)))
                    # shot names are unique per plan
                    shots = shots_in_script(text)
                    self.assertEqual(len(shots), len(set(shots)))

    def test_pointer_coordinates_stay_inside_the_window(self):
        for prefix, paths in self.generated.items():
            for name, path in paths.items():
                for line in path.read_text().splitlines():
                    body = line.split("#", 1)[0].rstrip()
                    p = body.lstrip()
                    cmd = p.split()[0] if p.split() else ""
                    if cmd in ("click", "rclick", "move", "ldown", "lup",
                               "rdown", "rup"):
                        x, y = (int(t) for t in p.split()[1:3])
                        with self.subTest(plan=name, prefix=prefix,
                                          coord=(x, y)):
                            self.assertLess(x, mgip.WINDOW_W)
                            self.assertLess(y, mgip.WINDOW_H)

    def test_provenance_honesty(self):
        """Observed steps exist where evidence exists; unverified toggles
        are tagged REVIEW, never passed off as observed."""
        observed_plans = {"town-movement", "npc-dialogue", "save-exit"}
        for prefix, paths in self.generated.items():
            for name, path in paths.items():
                meta = json.loads(path.with_suffix(".meta.json").read_text())
                tags = {t for ph in meta["phases"] for t in ph["provenance"]}
                with self.subTest(plan=name, prefix=prefix):
                    self.assertIn(mgip.OBSERVED if name in observed_plans
                                  else mgip.REVIEW, tags)
        header = self.generated["none"]["save-exit"].read_text()
        self.assertIn(f"[{mgip.OBSERVED}]", header)
        self.assertIn(f"[{mgip.REVIEW}]", header)

    def test_window_policy_is_enforced_on_coordinates(self):
        from make_gameplay_input_plan import Coord, click
        for x, y in ((800, 0), (0, 600), (-1, 300), (9999, 9999)):
            with self.subTest(coord=(x, y)):
                with self.assertRaises(ValueError):
                    click(Coord(x, y, "synthetic", "review"), "must reject")


class ParserModelNegativeTests(unittest.TestCase):
    """The mirror rejects exactly where boot_probe.c input_load() rejects."""

    def accept(self, script: str, steps: int | None = None):
        got = model_steps(script)
        if steps is not None:
            self.assertEqual(got, steps)

    def reject(self, script: str):
        with self.assertRaises(Reject):
            model_steps(script)

    def test_waits_and_comments(self):
        self.accept("# only a comment\n\n   \n", 0)
        self.accept("wait presents 300  # inline comment\n", 1)
        self.accept("wait ms 50\n", 1)
        self.reject("wait bogus 5\n")           # a1 not presents/ms
        self.reject("wait presents\n")          # n == 2
        self.reject("wait presents 10 5\n")     # n == 4 (extra field)
        self.reject("wait presents -1\n")       # parse_u32 rejects
        self.reject("wait presents 0x100000000\n")  # > 0xFFFFFFFF

    def test_pointer_commands(self):
        self.accept("move 10 20\n", 1)
        self.accept("click 400 307\n", 6)
        self.accept("rclick 300 260\n", 6)
        self.accept("ldown 1 2\nlup 1 2\n", 2)
        self.reject("click 400\n")              # n == 2
        self.reject("click 400 307 9\n")        # n == 4
        self.reject("click 0x8000 10\n")        # parser coord cap
        self.reject("click -5 10\n")            # strtoul wrap > u32

    def test_keys_and_text(self):
        self.accept("key ESCAPE\n", 3)
        self.accept("key RETURN\nkeydown I\nkeyup I\n", 5)
        self.accept("key 0x1B\n", 3)
        self.reject("key FOO\n")
        self.reject("key\n")
        self.reject("keydown I J\n")
        self.accept("text PlayHero\n", 8)
        self.accept("text hello world\n", 11)   # rest includes the space
        self.reject("text   \n")                # empty rest

    def test_shots(self):
        self.accept("shot a-b_C09\n", 1)
        self.accept("shot " + "x" * 47 + "\n", 1)
        self.reject("shot " + "x" * 48 + "\n")  # strlen < 48
        self.reject("shot bad!name\n")
        self.reject("shot two tokens\n")        # n == 3

    def test_log_line_limit_and_cap(self):
        self.accept("log phase one begins\n", 1)
        self.reject("this is not a command\n")
        self.reject("x" * 255 + "\n")           # fgets(256) too long
        self.reject("shot a\n" * 4097)          # 4096-step cap

    def test_unknown_command_reports_line(self):
        with self.assertRaisesRegex(Reject, "line 3"):
            model_steps("wait presents 5\n\nbogus 1 2\n")


class SchemaCrossCheckTests(unittest.TestCase):
    """Pin the mirror's facts to the real parser source text."""

    @classmethod
    def setUpClass(cls):
        cls.src = PROBE.read_text()

    def test_schema_comment_and_commands_exist(self):
        self.assertIn("scripted input (--input FILE)", self.src)
        for cmd in ("wait", "move", "ldown", "lup", "rdown", "rup",
                    "click", "rclick", "key", "keydown", "keyup",
                    "text", "shot", "log"):
            self.assertIn(f'"{cmd}"', self.src, cmd)

    def test_bounds_and_key_names_exist(self):
        self.assertIn("4096u", self.src)            # step cap
        self.assertIn('"%15s %95s %31s %1s"', self.src)  # tokenization
        for name in ("RETURN", "ESCAPE", "TAB", "SPACE", "BACK",
                     "LEFT", "UP", "RIGHT", "DOWN"):
            self.assertIn(f'{{"{name}"', self.src)
        self.assertIn("0x8000u", self.src)          # pointer coord cap

    def test_mirror_matches_documented_expansions(self):
        self.assertEqual(model_steps("click 1 1\n"), 6)
        self.assertEqual(model_steps("key I\n"), 3)
        self.assertEqual(model_steps("shot a\n"), 1)


class CLIConfinementTests(unittest.TestCase):
    """Private output only; accepted outputs are never overwritten."""

    def run_cli(self, *args: str) -> subprocess.CompletedProcess:
        env = dict(os.environ, PYTHONDONTWRITEBYTECODE="1")
        return subprocess.run(
            [sys.executable, "-B", str(TOOL), *args],
            capture_output=True, text=True, env=env, cwd=str(ROOT))

    def test_list_prints_all_plan_names(self):
        r = self.run_cli("--list")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(sorted(r.stdout.split()),
                         sorted(mgip.PLANS))

    def test_out_is_required(self):
        r = self.run_cli("--plan", "town-movement")
        self.assertNotEqual(r.returncode, 0)
        self.assertIn("--out", r.stderr)

    def test_outside_private_dirs_is_refused(self):
        outside = private_tmp("outside")
        self.addCleanup(shutil.rmtree, outside, ignore_errors=True)
        # a path outside build/ and priv/ (repo-adjacent but public)
        target = ROOT / "docs" / "fleet" / "must-not-write"
        r = self.run_cli("--plan", "town-movement", "--out", str(target))
        self.assertNotEqual(r.returncode, 0)
        self.assertIn("build", r.stderr)
        self.assertFalse(target.exists())
        shutil.rmtree(outside)

    def test_overwrite_protection(self):
        d = private_tmp("overwrite")
        self.addCleanup(shutil.rmtree, d, ignore_errors=True)
        out = d / "plans"
        first = self.run_cli("--plan", "save-exit", "--out", str(out))
        self.assertEqual(first.returncode, 0, first.stderr)
        again = self.run_cli("--plan", "save-exit", "--out", str(out))
        self.assertNotEqual(again.returncode, 0)
        self.assertIn("refusing to overwrite", again.stderr)
        forced = self.run_cli("--plan", "save-exit", "--out", str(out),
                              "--force")
        self.assertEqual(forced.returncode, 0, forced.stderr)


if __name__ == "__main__":
    unittest.main(verbosity=2)
